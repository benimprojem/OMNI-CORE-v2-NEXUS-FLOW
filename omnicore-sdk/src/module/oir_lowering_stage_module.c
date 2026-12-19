#include "occ_module_api.h"
#include "oir_lowering.h"
#include "oir_semantic_ast_artifact.h"
#include "oir_ast_node_table.h"
#include "oir_source_map.h"
#include "oir_conversion_map.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static const OccStageModuleV1 g_oir_lowering_module;
#define OIR_LOWERING_STAGE_MAX_AST_NODES 65536u

static OirStatus find_payload(
    const OirArtifactView* artifact, uint16_t type, OirSectionView* out
) {
    uint32_t i;
    int found = 0;
    if (!artifact || !out) return OIR_STATUS_INVALID_ARGUMENT;
    for (i = 0u; i < artifact->section_count; ++i) {
        OirSectionView section;
        OirStatus status = oir_artifact_get_section(artifact, i, &section);
        if (status != OIR_STATUS_OK) return status;
        if (section.type == type) {
            if (found) return OIR_STATUS_DUPLICATE_PAYLOAD;
            *out = section;
            found = 1;
        }
    }
    return found ? OIR_STATUS_OK : OIR_STATUS_MISSING_PAYLOAD;
}

static int add_array_bytes(size_t* total, size_t count, size_t element_size) {
    if (!total || (count != 0u && element_size > SIZE_MAX / count)) return 0;
    if (count * element_size > SIZE_MAX - *total) return 0;
    *total += count * element_size;
    return 1;
}

static uint32_t read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static OirStatus ast_node_source_id(
    const OirAstNodeTableView* ast, uint32_t node_id, uint32_t* out_source_id
) {
    OirAstTlvField field;
    OirStatus status;
    if (!ast || !out_source_id || node_id == 0u || node_id > ast->node_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    status = oir_ast_node_table_get_field(ast, node_id - 1u, 0xFFF4u, &field);
    if (status != OIR_STATUS_OK || field.value_type != OIR_AST_VALUE_U32 ||
        field.value_length != 4u) return OIR_STATUS_INVALID_SECTION;
    *out_source_id = read_u32_le(field.value);
    return OIR_STATUS_OK;
}

static int source_map_has_span(
    const OirSourceMapView* view, uint32_t source_id, uint32_t node_id
) {
    uint32_t lo = 0u, hi = view->span_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        OirSourceMapSpan span;
        if (oir_source_map_get_span(view, mid, &span) != OIR_STATUS_OK) return 0;
        if (span.source_id < source_id ||
            (span.source_id == source_id && span.ast_node_id < node_id))
            lo = mid + 1u;
        else
            hi = mid;
    }
    if (lo >= view->span_count) return 0;
    {
        OirSourceMapSpan span;
        return oir_source_map_get_span(view, lo, &span) == OIR_STATUS_OK &&
            span.source_id == source_id && span.ast_node_id == node_id;
    }
}

static int report_lowering_error(
    const OccModuleInvocationV1* invocation,
    OccModuleResultV1* result,
    uint32_t code,
    const char* message
) {
    OccModuleDiagnosticV1 diagnostic;
    if (!invocation || !result || !message) return 0;
    result->failure_code = code;
    if (!invocation->diagnostic_sink.report) return 1;

    memset(&diagnostic, 0, sizeof(diagnostic));
    diagnostic.struct_size = (uint32_t)sizeof(diagnostic);
    diagnostic.code = code;
    diagnostic.message_id = code;
    diagnostic.severity = OCC_DIAG_ERROR;
    diagnostic.message = message;
    diagnostic.message_length = strlen(message);
    if (!invocation->diagnostic_sink.report(
        invocation->diagnostic_sink.user_context, &diagnostic)) return 0;
    result->diagnostics_count = 1u;
    return 1;
}

static uint32_t OCC_MODULE_CALL oir_lowering_process(
    const OccModuleInvocationV1* invocation,
    OccModuleResultV1* result
) {
    OirArtifactView envelope;
    OirSectionView ast_section;
    OirAstNodeTableView ast_table;
    OirSemanticAstArtifactView semantic_artifact;
    OirLoweringWorkspace workspace;
    OirArtifactHeader output_header;
    OirSectionInput output_sections[3];
    OirSourceMapSource* source_records = NULL;
    OirSourceMapSpan* span_records = NULL;
    OirSourceMapEntity* entity_records = NULL;
    uint8_t* source_map_bytes = NULL;
    uint8_t* conversion_map_bytes = NULL;
    uint32_t* instruction_origins = NULL;
    size_t source_map_capacity = 0u, source_map_written = 0u;
    size_t conversion_map_capacity = 0u, conversion_map_written = 0u;
    OirModuleView module_view;
    uint32_t *incoming = NULL, *owner_scope = NULL;
    uint8_t *visited = NULL, *module_bytes = NULL;
    OirAstGraphStackEntry *graph_stack = NULL;
    size_t node_count, values_capacity, instruction_capacity;
    size_t block_capacity, operand_capacity, string_capacity, runtime_check_count = 0u;
    size_t cfg_record_capacity = 0u;
    size_t module_capacity = OIR_MODULE_HEADER_SIZE;
    size_t artifact_required, module_written = 0u, artifact_written = 0u;
    OirStatus status;
    uint32_t module_status = OCC_MODULE_STATUS_FAILED;

    memset(&workspace, 0, sizeof(workspace));
    memset(&semantic_artifact, 0, sizeof(semantic_artifact));
    result->bytes_written = 0u;
    result->required_output_capacity = 0u;
    result->output_validity = OIR_VALIDITY_NONE;
    result->failure_code = 0u;
    result->diagnostics_count = 0u;

    if (occ_module_validate_invocation_v1(
            &g_oir_lowering_module.descriptor, invocation, result) !=
            OCC_MODULE_STATUS_OK ||
        invocation->input_count != 1u ||
        !invocation->inputs || !invocation->inputs[0].bytes ||
        invocation->inputs[0].length > (uint64_t)SIZE_MAX ||
        invocation->output_capacity > (uint64_t)SIZE_MAX) {
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    }

    status = oir_artifact_open(
        invocation->inputs[0].bytes,
        (size_t)invocation->inputs[0].length,
        &envelope);
    if (status != OIR_STATUS_OK ||
        envelope.header.artifact_kind != OIR_KIND_SEMANTIC_AST ||
        envelope.header.payload_schema_major != OIR_SEMANTIC_AST_SCHEMA_MAJOR ||
        envelope.header.payload_schema_minor != OIR_SEMANTIC_AST_SCHEMA_MINOR ||
        envelope.header.producer_stage_id != OCC_STAGE_SEMANTIC ||
        envelope.header.validity != OIR_VALIDITY_VALID ||
        envelope.header.job_id != invocation->job_id ||
        find_payload(&envelope, OIR_SECTION_PAYLOAD, &ast_section) != OIR_STATUS_OK ||
        ast_section.length > (uint64_t)SIZE_MAX ||
        oir_ast_node_table_open(
            ast_section.data, (size_t)ast_section.length, &ast_table) != OIR_STATUS_OK ||
        ast_table.node_count == 0u ||
        ast_table.node_count > OIR_AST_NODE_COUNT_MAX) {
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    }

    node_count = (size_t)ast_table.node_count;
    if (node_count > OIR_LOWERING_STAGE_MAX_AST_NODES) {
        (void)report_lowering_error(invocation, result, 8403u,
            "The semantic AST exceeds the current OIR lowering stage node limit.");
        return OCC_MODULE_STATUS_FAILED;
    }

    incoming = (uint32_t*)calloc(node_count, sizeof(*incoming));
    visited = (uint8_t*)calloc(node_count, sizeof(*visited));
    graph_stack = (OirAstGraphStackEntry*)calloc(node_count, sizeof(*graph_stack));
    owner_scope = (uint32_t*)calloc(node_count + 1u, sizeof(*owner_scope));
    if (!incoming || !visited || !graph_stack || !owner_scope) goto allocation_failure;

    status = oir_semantic_ast_artifact_open(
        invocation->inputs[0].bytes,
        (size_t)invocation->inputs[0].length,
        &semantic_artifact,
        incoming, node_count,
        visited, node_count,
        graph_stack, node_count,
        owner_scope, node_count + 1u);
    if (status != OIR_STATUS_OK || !semantic_artifact.has_source_map) {
        module_status = OCC_MODULE_STATUS_INVALID_INVOCATION;
        goto cleanup;
    }
    runtime_check_count = semantic_artifact.has_runtime_checks
        ? semantic_artifact.runtime_checks.record_count : 0u;
    if (runtime_check_count != 0u) {
        uint32_t check_index;
        for (check_index = 0u; check_index < runtime_check_count; ++check_index) {
            OirSemanticRuntimeCheck runtime_check;
            if (oir_semantic_runtime_checks_get(&semantic_artifact.runtime_checks,
                    check_index, &runtime_check) != OIR_STATUS_OK ||
                runtime_check.kind != OIR_SEMANTIC_RUNTIME_CHECK_SCALAR_TARGET_RANGE) {
                module_status = OCC_MODULE_STATUS_FAILED;
                (void)report_lowering_error(invocation, result, 8407u,
                    "This OIR lowering slice supports scalar target-range guards only.");
                goto cleanup;
            }
        }
        if (!semantic_artifact.has_conversions ||
            runtime_check_count > semantic_artifact.conversions.record_count) {
            module_status = OCC_MODULE_STATUS_FAILED;
            (void)report_lowering_error(invocation, result, 8407u,
                "A Semantic runtime guard has no corresponding conversion record.");
            goto cleanup;
        }
    }

    if (runtime_check_count > (SIZE_MAX - node_count) / 2u ||
        runtime_check_count > (SIZE_MAX - node_count - 1u) / 3u ||
        runtime_check_count > (SIZE_MAX - node_count * 2u - 1u) / 9u) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "Runtime-check lowering workspace size overflow.");
        goto cleanup;
    }
    block_capacity = node_count + runtime_check_count * 2u;
    if (node_count != 0u && node_count > SIZE_MAX / node_count) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "SSA join workspace size overflow.");
        goto cleanup;
    }
    cfg_record_capacity = node_count * node_count;
    if (cfg_record_capacity > OIR_MODULE_TABLE_COUNT_MAX)
        cfg_record_capacity = OIR_MODULE_TABLE_COUNT_MAX;
    if (cfg_record_capacity == 0u) cfg_record_capacity = 1u;
    if (node_count > SIZE_MAX - runtime_check_count ||
        node_count + runtime_check_count > SIZE_MAX - cfg_record_capacity ||
        node_count > (SIZE_MAX - 1u) / 4u ||
        runtime_check_count >
            (SIZE_MAX - node_count * 4u - 1u) / 9u ||
        node_count > (SIZE_MAX - 1u) / 3u ||
        runtime_check_count >
            (SIZE_MAX - node_count * 3u - 1u) / 3u) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "SSA control-flow workspace size overflow.");
        goto cleanup;
    }
    values_capacity = node_count + runtime_check_count + cfg_record_capacity;
    if (values_capacity > OIR_MODULE_TABLE_COUNT_MAX)
        values_capacity = OIR_MODULE_TABLE_COUNT_MAX;
    instruction_capacity = node_count * 3u + 1u + runtime_check_count * 3u;
    operand_capacity = node_count * 4u + 1u + runtime_check_count * 9u;
    if (block_capacity > OIR_MODULE_TABLE_COUNT_MAX ||
        values_capacity > OIR_MODULE_TABLE_COUNT_MAX ||
        instruction_capacity > OIR_MODULE_TABLE_COUNT_MAX ||
        operand_capacity > OIR_MODULE_TABLE_COUNT_MAX) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8403u,
            "Runtime-check lowering exceeds the bounded OIR module table limits.");
        goto cleanup;
    }
    string_capacity = ast_table.string_table_length;
    if (string_capacity == 0u) string_capacity = 1u;

    {
        size_t reserved_type_slots = runtime_check_count != 0u ? 2u : 1u;
        if ((size_t)semantic_artifact.types.record_count >
            (size_t)OIR_MODULE_TABLE_COUNT_MAX - reserved_type_slots) {
            (void)report_lowering_error(invocation,result,8406u,
                "Semantic and synthesized OIR types exceed the bounded module type limit.");
            goto cleanup;
        }
        workspace.type_capacity =
            semantic_artifact.types.record_count + (uint32_t)reserved_type_slots;
    }
    workspace.semantic_type_map_capacity = semantic_artifact.types.record_count + 1u;
    workspace.conversion_map_capacity = semantic_artifact.has_conversions ?
        semantic_artifact.conversions.record_count : 0u;
    workspace.runtime_check_obligation_capacity = (uint32_t)runtime_check_count;
    workspace.block_parameter_capacity = (uint32_t)cfg_record_capacity;
    workspace.parameter_type_capacity = (uint32_t)cfg_record_capacity;
    workspace.edge_argument_capacity = (uint32_t)cfg_record_capacity;
    workspace.function_capacity = 1u;
    workspace.block_capacity = (uint32_t)block_capacity;
    workspace.value_capacity = (uint32_t)values_capacity;
    workspace.instruction_capacity = (uint32_t)instruction_capacity;
    workspace.instruction_origin_capacity = (uint32_t)instruction_capacity;
    workspace.operand_capacity = (uint32_t)operand_capacity;
    workspace.string_capacity = (uint32_t)string_capacity;
    workspace.local_capacity = (uint32_t)node_count;

    workspace.types = (OirModuleType*)calloc(workspace.type_capacity, sizeof(*workspace.types));
    workspace.semantic_type_to_module_type_ids = (uint32_t*)calloc(
        workspace.semantic_type_map_capacity,sizeof(*workspace.semantic_type_to_module_type_ids));
    workspace.conversion_map_records = workspace.conversion_map_capacity ?
        (OirConversionMapRecord*)calloc(workspace.conversion_map_capacity,
            sizeof(*workspace.conversion_map_records)) : NULL;
    workspace.runtime_check_obligations = workspace.runtime_check_obligation_capacity ?
        (OirModuleRuntimeCheckObligation*)calloc(
            workspace.runtime_check_obligation_capacity,
            sizeof(*workspace.runtime_check_obligations)) : NULL;
    workspace.functions = (OirModuleFunction*)calloc(workspace.function_capacity, sizeof(*workspace.functions));
    workspace.blocks = (OirModuleBlock*)calloc(workspace.block_capacity, sizeof(*workspace.blocks));
    workspace.values = (OirModuleValue*)calloc(workspace.value_capacity, sizeof(*workspace.values));
    workspace.instructions = (OirModuleInstruction*)calloc(workspace.instruction_capacity, sizeof(*workspace.instructions));
    workspace.instruction_ast_node_ids = (uint32_t*)calloc(workspace.instruction_origin_capacity, sizeof(*workspace.instruction_ast_node_ids));
    workspace.operands = (OirModuleOperand*)calloc(workspace.operand_capacity, sizeof(*workspace.operands));
    workspace.strings = (uint8_t*)malloc(string_capacity);
    workspace.locals = (OirLoweringLocal*)calloc(workspace.local_capacity, sizeof(*workspace.locals));
    workspace.block_parameters = (OirModuleBlockParameter*)calloc(
        workspace.block_parameter_capacity, sizeof(*workspace.block_parameters));
    workspace.parameter_type_ids = (uint32_t*)calloc(
        workspace.parameter_type_capacity, sizeof(*workspace.parameter_type_ids));
    workspace.edge_arguments = (OirModuleEdgeArgument*)calloc(
        workspace.edge_argument_capacity, sizeof(*workspace.edge_arguments));
    if (!workspace.types || !workspace.semantic_type_to_module_type_ids ||
        (workspace.conversion_map_capacity && !workspace.conversion_map_records) ||
        (workspace.runtime_check_obligation_capacity &&
            !workspace.runtime_check_obligations) ||
        !workspace.functions || !workspace.blocks ||
        !workspace.values || !workspace.instructions || !workspace.instruction_ast_node_ids || !workspace.operands ||
        !workspace.strings || !workspace.locals || !workspace.block_parameters ||
        !workspace.parameter_type_ids || !workspace.edge_arguments)
        goto allocation_failure;

    if (!add_array_bytes(&module_capacity, workspace.type_capacity, 12u) ||
        !add_array_bytes(&module_capacity, 1u, 24u) ||
        !add_array_bytes(&module_capacity, 1u, 12u) ||
        !add_array_bytes(&module_capacity, workspace.function_capacity, 20u) ||
        !add_array_bytes(&module_capacity, workspace.block_capacity, 16u) ||
        !add_array_bytes(&module_capacity, workspace.value_capacity, 16u) ||
        !add_array_bytes(&module_capacity, workspace.instruction_capacity, 24u) ||
        !add_array_bytes(&module_capacity, workspace.operand_capacity, 16u) ||
        !add_array_bytes(&module_capacity,
            workspace.runtime_check_obligation_capacity, 52u) ||
        !add_array_bytes(&module_capacity, string_capacity, 1u)) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "OIR lowering workspace size overflow.");
        goto cleanup;
    }
    module_bytes = (uint8_t*)malloc(module_capacity);
    if (!module_bytes) goto allocation_failure;

    status = oir_lower_semantic_ast_return(
        &semantic_artifact, &workspace, module_bytes, module_capacity, &module_written);
    if (status != OIR_STATUS_OK || module_written == 0u) {
        module_status = OCC_MODULE_STATUS_FAILED;
        if (status == OIR_STATUS_BUFFER_TOO_SMALL) {
            (void)report_lowering_error(invocation, result, 8403u,
                "The current scalar lowering workspace limit was exceeded.");
        } else if (status == OIR_STATUS_OUT_OF_MEMORY) {
            (void)report_lowering_error(invocation, result, 8404u,
                "Memory allocation failed while lowering the semantic artifact.");
        } else {
            char detail[192];
            (void)snprintf(detail,sizeof(detail),
                "Semantic-to-OIR lowering rejected the construct (status=%u); the current scalar lowering subset cannot represent it.",
                (unsigned)status);
            (void)report_lowering_error(invocation,result,8402u,detail);
        }
        goto cleanup;
    }

    status = oir_module_open(module_bytes, module_written, &module_view);
    if (status != OIR_STATUS_OK) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8406u,
            "The generated OIR_MODULE payload failed validation.");
        goto cleanup;
    }

    if (module_view.instruction_count == 0u ||
        module_view.instruction_count > workspace.instruction_origin_capacity ||
        semantic_artifact.source_map.source_count == 0u) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8408u,
            "The lowerer could not establish complete instruction source provenance.");
        goto cleanup;
    }
    if (semantic_artifact.source_map.source_count >
            SIZE_MAX / sizeof(*source_records) ||
        semantic_artifact.source_map.span_count >
            SIZE_MAX / sizeof(*span_records) ||
        module_view.instruction_count > SIZE_MAX / sizeof(*entity_records) ||
        OIR_SOURCE_MAP_HEADER_SIZE >
            SIZE_MAX - (size_t)semantic_artifact.source_map.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE ||
        (size_t)semantic_artifact.source_map.span_count >
            (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE -
             (size_t)semantic_artifact.source_map.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE) /
                OIR_SOURCE_MAP_SPAN_RECORD_SIZE) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "SOURCE_MAP workspace size overflow.");
        goto cleanup;
    }
    source_map_capacity = OIR_SOURCE_MAP_HEADER_SIZE +
        (size_t)semantic_artifact.source_map.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        (size_t)semantic_artifact.source_map.span_count * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    if ((size_t)module_view.instruction_count >
        (SIZE_MAX - source_map_capacity) / OIR_SOURCE_MAP_ENTITY_RECORD_SIZE) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "SOURCE_MAP entity table size overflow.");
        goto cleanup;
    }
    source_map_capacity +=
        (size_t)module_view.instruction_count * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    source_records = (OirSourceMapSource*)calloc(
        semantic_artifact.source_map.source_count, sizeof(*source_records));
    span_records = semantic_artifact.source_map.span_count
        ? (OirSourceMapSpan*)calloc(semantic_artifact.source_map.span_count, sizeof(*span_records))
        : NULL;
    entity_records = (OirSourceMapEntity*)calloc(
        module_view.instruction_count, sizeof(*entity_records));
    source_map_bytes = (uint8_t*)malloc(source_map_capacity);
    if (!source_records || (semantic_artifact.source_map.span_count && !span_records) ||
        !entity_records || !source_map_bytes) goto allocation_failure;

    {
        uint32_t i;
        for (i = 0u; i < semantic_artifact.source_map.source_count; ++i) {
            if (oir_source_map_get_source(&semantic_artifact.source_map, i,
                    &source_records[i]) != OIR_STATUS_OK) goto invalid_provenance;
        }
        for (i = 0u; i < semantic_artifact.source_map.span_count; ++i) {
            if (oir_source_map_get_span(&semantic_artifact.source_map, i,
                    &span_records[i]) != OIR_STATUS_OK) goto invalid_provenance;
        }
        for (i = 0u; i < module_view.instruction_count; ++i) {
            uint32_t node_id = workspace.instruction_ast_node_ids[i];
            uint32_t source_id = 0u;
            if (node_id == 0u ||
                ast_node_source_id(&semantic_artifact.ast, node_id, &source_id) != OIR_STATUS_OK ||
                !source_map_has_span(&semantic_artifact.source_map, source_id, node_id)) {
                goto invalid_provenance;
            }
            entity_records[i].entity_kind = OIR_SOURCE_MAP_ENTITY_INSTRUCTION;
            entity_records[i].flags = 0u;
            entity_records[i].entity_id = i + 1u;
            entity_records[i].source_id = source_id;
            entity_records[i].ast_node_id = node_id;
        }
    }
    status = oir_source_map_write(source_map_bytes, source_map_capacity,
        source_records, semantic_artifact.source_map.source_count,
        span_records, semantic_artifact.source_map.span_count,
        entity_records, module_view.instruction_count, &source_map_written);
    if (status != OIR_STATUS_OK) goto invalid_provenance;

    if (module_written > SIZE_MAX - OIR_HEADER_SIZE -
            2u * OIR_SECTION_HEADER_SIZE ||
        source_map_written > SIZE_MAX - OIR_HEADER_SIZE -
            2u * OIR_SECTION_HEADER_SIZE - module_written) {
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8405u,
            "OIR_MODULE artifact size overflow.");
        goto cleanup;
    }
    if (workspace.conversion_map_count != 0u) {
        if (workspace.conversion_map_count >
            (SIZE_MAX - OIR_CONVERSION_MAP_HEADER_SIZE) /
                OIR_CONVERSION_MAP_RECORD_SIZE) {
            module_status=OCC_MODULE_STATUS_FAILED;
            (void)report_lowering_error(invocation,result,8408u,
                "CONVERSION_MAP size exceeds the bounded artifact limit.");
            goto cleanup;
        }
        conversion_map_capacity=OIR_CONVERSION_MAP_HEADER_SIZE+
            (size_t)workspace.conversion_map_count*OIR_CONVERSION_MAP_RECORD_SIZE;
        conversion_map_bytes=(uint8_t*)malloc(conversion_map_capacity);
        if(!conversion_map_bytes) goto allocation_failure;
        status=oir_conversion_map_write(conversion_map_bytes,conversion_map_capacity,
            workspace.conversion_map_records,workspace.conversion_map_count,
            semantic_artifact.has_conversions?
                semantic_artifact.conversions.record_count:0u,
            &conversion_map_written);
        if(status!=OIR_STATUS_OK||conversion_map_written!=conversion_map_capacity) {
            module_status=OCC_MODULE_STATUS_FAILED;
            (void)report_lowering_error(invocation,result,8409u,
                "CONVERSION_MAP encoding failed.");
            goto cleanup;
        }
    }
    artifact_required = OIR_HEADER_SIZE +
        (2u + (workspace.conversion_map_count ? 1u : 0u)) * OIR_SECTION_HEADER_SIZE +
        module_written + source_map_written + conversion_map_written;
    result->required_output_capacity = (uint64_t)artifact_required;
    if (invocation->output_capacity < (uint64_t)artifact_required) {
        module_status = OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER;
        goto cleanup;
    }

    memset(&output_header, 0, sizeof(output_header));
    output_header.container_major = OIR_CONTAINER_MAJOR;
    output_header.container_minor = OIR_CONTAINER_MINOR;
    output_header.artifact_kind = OIR_KIND_MODULE;
    output_header.payload_schema_major = OIR_MODULE_SCHEMA_MAJOR;
    /* The current lowering slice does not yet emit function signatures. */
    output_header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR;
    output_header.producer_stage_id = OCC_STAGE_OIR_LOWERING;
    output_header.validity = OIR_VALIDITY_VALID;
    output_header.job_id = invocation->job_id;

    memset(output_sections, 0, sizeof(output_sections));
    output_sections[0].type = OIR_SECTION_PAYLOAD;
    output_sections[0].version = 1u;
    output_sections[0].flags = OIR_SECTION_FLAG_REQUIRED;
    output_sections[0].data = module_bytes;
    output_sections[0].length = (uint64_t)module_written;
    output_sections[1].type = OIR_SECTION_SOURCE_MAP;
    output_sections[1].version = OIR_SOURCE_MAP_VERSION;
    output_sections[1].flags = OIR_SECTION_FLAG_REQUIRED;
    output_sections[1].data = source_map_bytes;
    output_sections[1].length = (uint64_t)source_map_written;
    if(workspace.conversion_map_count) {
        output_sections[2].type=OIR_SECTION_CONVERSION_MAP;
        output_sections[2].version=OIR_CONVERSION_MAP_VERSION;
        output_sections[2].flags=OIR_SECTION_FLAG_REQUIRED;
        output_sections[2].data=conversion_map_bytes;
        output_sections[2].length=(uint64_t)conversion_map_written;
    }
    status = oir_artifact_write(
        invocation->output_buffer,
        (size_t)invocation->output_capacity,
        &output_header, output_sections,
        2u + (workspace.conversion_map_count ? 1u : 0u), &artifact_written);
    if (status != OIR_STATUS_OK || artifact_written != artifact_required) {
        result->required_output_capacity = 0u;
        module_status = OCC_MODULE_STATUS_FAILED;
        (void)report_lowering_error(invocation, result, 8406u,
            "OIR_MODULE artifact serialization failed.");
        goto cleanup;
    }

    result->bytes_written = (uint64_t)artifact_written;
    result->required_output_capacity = 0u;
    result->output_validity = OIR_VALIDITY_VALID;
    result->failure_code = 0u;
    module_status = OCC_MODULE_STATUS_OK;
    goto cleanup;

invalid_provenance:
    module_status = OCC_MODULE_STATUS_FAILED;
    (void)report_lowering_error(invocation, result, 8408u,
        "SOURCE_MAP does not cover every lowered instruction with a valid AST origin.");
    goto cleanup;

allocation_failure:
    module_status = OCC_MODULE_STATUS_FAILED;
    (void)report_lowering_error(invocation, result, 8404u,
        "Memory allocation failed in the OIR lowering stage.");

cleanup:
    free(incoming);
    free(visited);
    free(graph_stack);
    free(owner_scope);
    free(workspace.types);
    free(workspace.semantic_type_to_module_type_ids);
    free(workspace.conversion_map_records);
    free(workspace.runtime_check_obligations);
    free(workspace.functions);
    free(workspace.blocks);
    free(workspace.values);
    free(workspace.instructions);
    free(workspace.instruction_ast_node_ids);
    free(workspace.operands);
    free(workspace.strings);
    free(workspace.locals);
    free(workspace.block_parameters);
    free(workspace.parameter_type_ids);
    free(workspace.edge_arguments);
    free(module_bytes);
    free(source_records);
    free(span_records);
    free(entity_records);
    free(source_map_bytes);
    free(conversion_map_bytes);
    return module_status;
}

static const OccStageModuleV1 g_oir_lowering_module = {
    (uint32_t)sizeof(OccStageModuleV1), 0u,
    {
        (uint32_t)sizeof(OccStageDescriptorV1),
        OCC_MODULE_ABI_MAJOR, OCC_MODULE_ABI_MINOR,
        0x00010004u, OCC_STAGE_OIR_LOWERING,
        1u, 0u, 0u, 0u,
        OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_SEMANTIC_AST),
        OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_SEMANTIC_AST),
        OIR_KIND_MODULE, 1u, 1u, 0u,
        (uint64_t)OCC_MODULE_CAP_REENTRANT |
            (uint64_t)OCC_MODULE_CAP_DETERMINISTIC |
            (uint64_t)OCC_MODULE_CAP_STATELESS |
            (uint64_t)OCC_MODULE_CAP_DIAGNOSTIC_REPORTING,
        "occ-oir-lowering"
    },
    oir_lowering_process
};

OCC_MODULE_EXPORT const OccStageModuleV1* OCC_MODULE_CALL
occ_get_stage_module_v1(void) {
    return &g_oir_lowering_module;
}
