#ifdef NDEBUG
#undef NDEBUG
#endif
#include "oir_lowering.h"
#include "occ_module_loader.h"
#include "oir_ast_tlv.h"
#include "parser.h"
#include "ast.h"
#include "semantic.h"
#include "oir_ast_frontend_writer.h"
#include "oir_ast_frontend_index.h"
#include "oir_semantic_ast_artifact.h"
#include "oir_ast_artifact.h"
#include "oir_source_map.h"
#include "oir_conversion_map.h"
#include "oir_runtime_check_registry.h"
#include "oir_ast_graph.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put16(uint8_t* p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t* p, uint32_t v) {
    p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); p[2]=(uint8_t)(v>>16); p[3]=(uint8_t)(v>>24);
}
static void put64(uint8_t* p, uint64_t v) {
    put32(p,(uint32_t)v); put32(p+4,(uint32_t)(v>>32));
}
static int checked_size_add(size_t a, size_t b, size_t* out) {
    if (!out || a > SIZE_MAX - b) return 0;
    *out = a + b;
    return 1;
}
static int checked_size_multiply(size_t a, size_t b, size_t* out) {
    if (!out || (a != 0u && b > SIZE_MAX / a)) return 0;
    *out = a * b;
    return 1;
}
static void write_field(OirAstTlvWriter* w, uint16_t id, uint8_t type,
    const uint8_t* bytes, uint32_t length) {
    assert(oir_ast_tlv_write(w,id,type,0u,bytes,length)==OIR_STATUS_OK);
}

static int conversion_mutation8_tested = 0;

typedef struct TestResolver {
    const OirAstPointerIndexEntry* entries;
    size_t capacity;
} TestResolver;

static uint32_t test_resolve_node_id(void* user_context, const ASTNode* node) {
    const TestResolver* resolver = (const TestResolver*)user_context;
    return oir_ast_frontend_index_lookup(resolver->entries, resolver->capacity, node);
}


static int test_rejects_conversion_provenance_variant(
    const OccLoadedStageModule* verifier_loaded,
    const uint8_t* module_artifact_bytes, size_t module_artifact_length,
    const uint8_t* semantic_bytes, size_t semantic_length,
    int mutation
) {
    OirArtifactView envelope;
    OirSectionView section;
    OirModuleView module;
    OirConversionMapView map_view;
    OirSectionInput sections[8];
    OirConversionMapRecord* records = NULL;
    uint8_t* map_bytes = NULL;
    uint8_t* bad_artifact = NULL;
    uint8_t* rejected_output = NULL;
    size_t map_capacity = 0u, map_length = 0u;
    size_t artifact_capacity = OIR_HEADER_SIZE, artifact_length = 0u;
    size_t rejected_output_length = 0u;
    uint32_t i, selected = UINT32_MAX;
    int replaced = 0, saw_provenance_error = 0, ok = 0;
    int diagnostics_initialized = 0;
    OccModuleArtifactInputV1 verify_inputs[2];
    OccDiagnosticCollector diagnostics;
    uint32_t verify_status;

    memset(&diagnostics, 0, sizeof(diagnostics));
    if (!verifier_loaded || !module_artifact_bytes || !semantic_bytes ||
        oir_artifact_open(module_artifact_bytes, module_artifact_length,
            &envelope) != OIR_STATUS_OK || envelope.section_count > 8u)
        return 0;

    memset(sections, 0, sizeof(sections));
    memset(&map_view, 0, sizeof(map_view));
    memset(&module, 0, sizeof(module));
    {
        int found_payload = 0, found_map = 0;
        for (i = 0u; i < envelope.section_count; ++i) {
            if (oir_artifact_get_section(&envelope, i, &section) != OIR_STATUS_OK)
                goto cleanup;
            sections[i].type = section.type;
            sections[i].version = section.version;
            sections[i].flags = section.flags;
            sections[i].data = section.data;
            sections[i].length = section.length;
            if (section.type == OIR_SECTION_PAYLOAD) {
                if (found_payload ||
                    oir_module_open(section.data, (size_t)section.length,
                        &module) != OIR_STATUS_OK)
                    goto cleanup;
                found_payload = 1;
            } else if (section.type == OIR_SECTION_CONVERSION_MAP) {
                if (found_map ||
                    oir_conversion_map_open(section.data,
                        (size_t)section.length, &map_view) != OIR_STATUS_OK)
                    goto cleanup;
                found_map = 1;
            }
            {
                size_t section_bytes;
                if (!checked_size_add((size_t)section.length,
                        OIR_SECTION_HEADER_SIZE, &section_bytes) ||
                    !checked_size_add(artifact_capacity, section_bytes,
                        &artifact_capacity))
                    goto cleanup;
            }
        }
        if (!found_payload || !found_map || map_view.record_count == 0u)
            goto cleanup;
    }

    {
        size_t records_bytes, map_records_bytes;
        if (!checked_size_multiply((size_t)map_view.record_count,
                sizeof(*records), &records_bytes) ||
            !checked_size_multiply((size_t)map_view.record_count,
                OIR_CONVERSION_MAP_RECORD_SIZE, &map_records_bytes) ||
            !checked_size_add(OIR_CONVERSION_MAP_HEADER_SIZE,
                map_records_bytes, &map_capacity))
            goto cleanup;
        records = (OirConversionMapRecord*)calloc(1u, records_bytes);
    }
    map_bytes = (uint8_t*)malloc(map_capacity);
    if (!records || !map_bytes) goto cleanup;

    for (i = 0u; i < map_view.record_count; ++i) {
        if (oir_conversion_map_get(&map_view, i, &records[i]) != OIR_STATUS_OK)
            goto cleanup;
        if (selected == UINT32_MAX &&
            records[i].conversion_kind != 1u &&
            records[i].cast_instruction_id != 0u)
            selected = i;
    }
    if (selected == UINT32_MAX) goto cleanup;

    switch (mutation) {
        case 1: /* Dangling Semantic type reference. */
            records[selected].source_semantic_type_id = UINT32_MAX;
            break;
        case 2: /* Dangling OIR destination type reference. */
            records[selected].destination_module_type_id = module.type_count + 1u;
            break;
        case 3: /* Dangling result SSA value reference. */
            records[selected].result_value_id = module.value_count + 1u;
            break;
        case 4: { /* The sidecar points at a non-CAST instruction. */
            uint32_t candidate;
            int found_non_cast = 0;
            for (candidate = 1u; candidate <= module.instruction_count;
                    ++candidate) {
                OirModuleInstruction instruction;
                if (oir_module_get_instruction(&module, candidate - 1u,
                        &instruction) != OIR_STATUS_OK)
                    goto cleanup;
                if (candidate != records[selected].cast_instruction_id &&
                    instruction.opcode_id != OIR_OP_CAST) {
                    records[selected].cast_instruction_id = candidate;
                    found_non_cast = 1;
                    break;
                }
            }
            if (!found_non_cast) goto cleanup;
            break;
        }
        case 5: /* Conversion kind differs from the originating Semantic record. */
            records[selected].conversion_kind =
                records[selected].conversion_kind == 2u ? 5u : 2u;
            break;
        case 6: /* Explicit/implicit classification differs from Semantic. */
            if (records[selected].flags == OIR_CONVERSION_MAP_FLAG_IMPLICIT) {
                records[selected].flags = OIR_CONVERSION_MAP_FLAG_EXPLICIT;
            } else {
                records[selected].flags = OIR_CONVERSION_MAP_FLAG_IMPLICIT;
                if (records[selected].conversion_kind == 3u)
                    records[selected].conversion_kind = 2u;
            }
            break;
        case 7: { /* Wrong CAST destination, but still a valid module type ID. */
            uint32_t candidate;
            int found_alternative = 0;
            for (candidate = 1u; candidate <= module.type_count; ++candidate) {
                if (candidate != records[selected].destination_module_type_id) {
                    records[selected].destination_module_type_id = candidate;
                    found_alternative = 1;
                    break;
                }
            }
            if (!found_alternative) goto cleanup;
            break;
        }
        case 8: { /* Use another valid SSA identity as the wrong CAST result. */
            uint32_t candidate;
            uint32_t fallback = 0u;
            int found_type_mismatch = 0;
            OirModuleValue value;
            for (candidate = 1u; candidate <= module.value_count; ++candidate) {
                if (candidate == records[selected].source_value_id ||
                    candidate == records[selected].result_value_id)
                    continue;
                if (oir_module_get_value(&module, candidate - 1u,
                        &value) != OIR_STATUS_OK)
                    goto cleanup;
                if (fallback == 0u)
                    fallback = candidate;
                if (value.type_id != records[selected].destination_module_type_id) {
                    records[selected].result_value_id = candidate;
                    found_type_mismatch = 1;
                    break;
                }
            }
            if (!found_type_mismatch) {
                if (fallback == 0u) goto cleanup;
                records[selected].result_value_id = fallback;
            }
            break;
        }
        case 9: /* Wrong AST origin using a different nonzero node ID. */
            records[selected].node_id =
                records[selected].node_id == 1u ? 2u : 1u;
            break;
        default:
            goto cleanup;
    }

    if (oir_conversion_map_write(map_bytes, map_capacity, records,
            map_view.record_count, map_view.semantic_conversion_count,
            &map_length) != OIR_STATUS_OK)
        goto cleanup;

    for (i = 0u; i < envelope.section_count; ++i) {
        if (sections[i].type == OIR_SECTION_CONVERSION_MAP) {
            sections[i].data = map_bytes;
            sections[i].length = map_length;
            replaced = 1;
            break;
        }
    }
    if (!replaced) goto cleanup;
    bad_artifact = (uint8_t*)malloc(artifact_capacity);
    if (!bad_artifact) goto cleanup;
    if (oir_artifact_write(bad_artifact, artifact_capacity,
            &envelope.header, sections, envelope.section_count,
            &artifact_length) != OIR_STATUS_OK)
        goto cleanup;

    occ_diagnostics_init(&diagnostics);
    diagnostics_initialized = 1;
    memset(verify_inputs, 0, sizeof(verify_inputs));
    verify_inputs[0].bytes = bad_artifact;
    verify_inputs[0].length = (uint64_t)artifact_length;
    verify_inputs[1].bytes = semantic_bytes;
    verify_inputs[1].length = (uint64_t)semantic_length;
    verify_status = occ_module_loader_invoke(verifier_loaded,
        verify_inputs, 2u, envelope.header.job_id, &diagnostics,
        64u, 16u * 1024u * 1024u, &rejected_output,
        &rejected_output_length);
    for (i = 0u; i < occ_diagnostics_count(&diagnostics); ++i) {
        OccDiagnosticView diagnostic;
        if (occ_diagnostics_get(&diagnostics, i, &diagnostic) &&
            diagnostic.record->code == 8628u)
            saw_provenance_error = 1;
    }
    ok = verify_status == OCC_MODULE_LOADER_INVOKE_FAILED &&
        rejected_output == NULL && rejected_output_length == 0u &&
        saw_provenance_error;

cleanup:
    free(rejected_output);
    free(bad_artifact);
    free(map_bytes);
    free(records);
    if (diagnostics_initialized) occ_diagnostics_destroy(&diagnostics);
    return ok;
}


static int test_rejects_source_map_variant(
    const OccLoadedStageModule* verifier_loaded,
    const uint8_t* module_artifact_bytes, size_t module_artifact_length,
    const uint8_t* semantic_bytes, size_t semantic_length,
    int mutation
) {
    OirArtifactView envelope;
    OirSectionView section;
    OirModuleView module;
    OirSourceMapView map_view;
    OirSectionInput sections[8];
    OirSourceMapSource* sources = NULL;
    OirSourceMapSpan* spans = NULL;
    OirSourceMapEntity* entities = NULL;
    uint8_t* map_bytes = NULL;
    uint8_t* bad_artifact = NULL;
    uint8_t* rejected_output = NULL;
    size_t map_capacity = 0u, map_length = 0u;
    size_t artifact_capacity = OIR_HEADER_SIZE, artifact_length = 0u;
    size_t rejected_output_length = 0u;
    uint32_t i;
    int replaced = 0, saw_provenance_error = 0, ok = 0;
    int diagnostics_initialized = 0;
    OccModuleArtifactInputV1 verify_inputs[2];
    OccDiagnosticCollector diagnostics;
    uint32_t verify_status;

    memset(&diagnostics, 0, sizeof(diagnostics));
    memset(&map_view, 0, sizeof(map_view));
    memset(&module, 0, sizeof(module));
    if (!verifier_loaded || !module_artifact_bytes || !semantic_bytes ||
        oir_artifact_open(module_artifact_bytes, module_artifact_length,
            &envelope) != OIR_STATUS_OK || envelope.section_count > 8u)
        return 0;

    memset(sections, 0, sizeof(sections));
    for (i = 0u; i < envelope.section_count; ++i) {
        if (oir_artifact_get_section(&envelope, i, &section) != OIR_STATUS_OK)
            goto cleanup;
        sections[i].type = section.type;
        sections[i].version = section.version;
        sections[i].flags = section.flags;
        sections[i].data = section.data;
        sections[i].length = section.length;
        if (section.type == OIR_SECTION_PAYLOAD) {
            if (oir_module_open(section.data, (size_t)section.length,
                    &module) != OIR_STATUS_OK)
                goto cleanup;
        } else if (section.type == OIR_SECTION_SOURCE_MAP) {
            if (replaced ||
                oir_source_map_open(section.data, (size_t)section.length,
                    &map_view) != OIR_STATUS_OK)
                goto cleanup;
            replaced = 1;
        }
        {
            size_t section_bytes;
            if (!checked_size_add((size_t)section.length,
                    OIR_SECTION_HEADER_SIZE, &section_bytes) ||
                !checked_size_add(artifact_capacity, section_bytes,
                    &artifact_capacity))
                goto cleanup;
        }
    }
    if (!replaced || map_view.source_count == 0u ||
        map_view.span_count == 0u || map_view.entity_count == 0u)
        goto cleanup;

    sources = (OirSourceMapSource*)calloc(map_view.source_count, sizeof(*sources));
    spans = (OirSourceMapSpan*)calloc(map_view.span_count, sizeof(*spans));
    entities = (OirSourceMapEntity*)calloc(map_view.entity_count, sizeof(*entities));
    map_capacity = OIR_SOURCE_MAP_HEADER_SIZE +
        (size_t)map_view.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        (size_t)map_view.span_count * OIR_SOURCE_MAP_SPAN_RECORD_SIZE +
        (size_t)map_view.entity_count * OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    map_bytes = (uint8_t*)malloc(map_capacity);
    if (!sources || !spans || !entities || !map_bytes)
        goto cleanup;

    for (i = 0u; i < map_view.source_count; ++i)
        if (oir_source_map_get_source(&map_view, i, &sources[i]) != OIR_STATUS_OK)
            goto cleanup;
    for (i = 0u; i < map_view.span_count; ++i)
        if (oir_source_map_get_span(&map_view, i, &spans[i]) != OIR_STATUS_OK)
            goto cleanup;
    for (i = 0u; i < map_view.entity_count; ++i)
        if (oir_source_map_get_entity(&map_view, i, &entities[i]) != OIR_STATUS_OK)
            goto cleanup;

    switch (mutation) {
        case 1: /* Valid coordinates, but the AST span is shifted. */
            if (spans[0].start_column == UINT32_MAX ||
                spans[0].end_column == UINT32_MAX)
                goto cleanup;
            ++spans[0].start_column;
            ++spans[0].end_column;
            break;
        case 2: /* Source length disagrees with the Semantic artifact. */
            if (sources[0].source_length == UINT64_MAX)
                goto cleanup;
            ++sources[0].source_length;
            break;
        case 3: { /* Valid bounded offsets, but not the AST's original range. */
            uint32_t span_index;
            int changed = 0;
            for (span_index = 0u; span_index < map_view.span_count; ++span_index) {
                if (spans[span_index].end_offset < sources[0].source_length) {
                    ++spans[span_index].start_offset;
                    ++spans[span_index].end_offset;
                    changed = 1;
                    break;
                }
                if (spans[span_index].start_offset != 0u) {
                    --spans[span_index].start_offset;
                    --spans[span_index].end_offset;
                    changed = 1;
                    break;
                }
            }
            if (!changed) goto cleanup;
            break;
        }
        default:
            goto cleanup;
    }

    if (oir_source_map_write(map_bytes, map_capacity,
            sources, map_view.source_count, spans, map_view.span_count,
            entities, map_view.entity_count, &map_length) != OIR_STATUS_OK)
        goto cleanup;
    for (i = 0u; i < envelope.section_count; ++i) {
        if (sections[i].type == OIR_SECTION_SOURCE_MAP) {
            sections[i].data = map_bytes;
            sections[i].length = map_length;
            break;
        }
    }
    if (i == envelope.section_count)
        goto cleanup;
    bad_artifact = (uint8_t*)malloc(artifact_capacity);
    if (!bad_artifact ||
        oir_artifact_write(bad_artifact, artifact_capacity,
            &envelope.header, sections, envelope.section_count,
            &artifact_length) != OIR_STATUS_OK)
        goto cleanup;

    occ_diagnostics_init(&diagnostics);
    diagnostics_initialized = 1;
    memset(verify_inputs, 0, sizeof(verify_inputs));
    verify_inputs[0].bytes = bad_artifact;
    verify_inputs[0].length = (uint64_t)artifact_length;
    verify_inputs[1].bytes = semantic_bytes;
    verify_inputs[1].length = (uint64_t)semantic_length;
    verify_status = occ_module_loader_invoke(verifier_loaded,
        verify_inputs, 2u, envelope.header.job_id, &diagnostics,
        64u, 16u * 1024u * 1024u, &rejected_output,
        &rejected_output_length);
    for (i = 0u; i < occ_diagnostics_count(&diagnostics); ++i) {
        OccDiagnosticView diagnostic;
        if (occ_diagnostics_get(&diagnostics, i, &diagnostic) &&
            diagnostic.record->code == 8628u)
            saw_provenance_error = 1;
    }
    ok = verify_status == OCC_MODULE_LOADER_INVOKE_FAILED &&
        rejected_output == NULL && rejected_output_length == 0u &&
        saw_provenance_error;

cleanup:
    free(rejected_output);
    free(bad_artifact);
    free(map_bytes);
    free(entities);
    free(spans);
    free(sources);
    if (diagnostics_initialized) occ_diagnostics_destroy(&diagnostics);
    return ok;
}

static int serialize_runtime_module_variant(
    const OirModuleView*, const OirModuleRuntimeCheckObligation*,
    uint32_t, uint8_t*, size_t, size_t*
);
static int test_rejects_runtime_module_variant(
    const OccLoadedStageModule*, const uint8_t*, size_t,
    const uint8_t*, size_t, const OirModuleView*,
    const OirModuleRuntimeCheckObligation*, uint32_t, uint32_t
);

static int test_rejects_float_family_flag_variant(
    const OccLoadedStageModule*, const uint8_t*, size_t,
    const uint8_t*, size_t, const OirModuleView*, uint32_t, uint32_t
);

static int test_lowering_stage_module(
    const OccLoadedStageModule* loaded,
    const OccLoadedStageModule* verifier_loaded,
    const uint8_t* semantic_bytes,
    size_t semantic_length,
    uint32_t expected_type_count,
    uint32_t expected_block_count,
    uint32_t expected_conversion_count,
    uint32_t expected_runtime_check_count,
    int test_float_family_mutations
) {
    OccModuleArtifactInputV1 input;
    OccDiagnosticCollector diagnostics;
    uint8_t* output = NULL;
    uint8_t* verified_output = NULL;
    size_t output_length = 0u, verified_output_length = 0u;
    OirArtifactView envelope;
    OirSectionView payload = {0};
    OirModuleView module;
    OirSourceMapView source_map = {0};
    OirConversionMapView conversion_map = {0};
    OirModuleFunction function;
    uint32_t i;
    int found_payload = 0, found_source_map = 0, found_conversion_map = 0;
    int ok = 0;

    if (!loaded || !verifier_loaded || !semantic_bytes || semantic_length == 0u) return 0;
    memset(&input, 0, sizeof(input));
    input.bytes = semantic_bytes;
    input.length = (uint64_t)semantic_length;
    occ_diagnostics_init(&diagnostics);

    /* 64 bytes intentionally forces the loader's NEED_OUTPUT_BUFFER retry path. */
    {
        uint32_t invoke_status = occ_module_loader_invoke(loaded, &input, 1u, 1u,
            &diagnostics, 64u, 16u * 1024u * 1024u, &output, &output_length);
        if (invoke_status != OCC_MODULE_LOADER_OK) {
            size_t diagnostic_index;
            fprintf(stderr,"lowering stage invoke status=%u\\n",invoke_status);
            for(diagnostic_index=0u;diagnostic_index<occ_diagnostics_count(&diagnostics);
                ++diagnostic_index) {
                OccDiagnosticView diagnostic;
                if(occ_diagnostics_get(&diagnostics,diagnostic_index,&diagnostic))
                    fprintf(stderr,"lowering diagnostic code=%u message=%.*s\\n",
                        diagnostic.record->code,(int)diagnostic.record->message_length,
                        diagnostic.message ? diagnostic.message : "");
            }
            goto cleanup;
        }
    }
    if (!output || occ_diagnostics_count(&diagnostics) != 0u ||
        oir_artifact_open(output, output_length, &envelope) != OIR_STATUS_OK ||
        envelope.header.artifact_kind != OIR_KIND_MODULE ||
        envelope.header.payload_schema_major != OIR_MODULE_SCHEMA_MAJOR ||
        envelope.header.payload_schema_minor != OIR_MODULE_SCHEMA_MINOR ||
        envelope.header.producer_stage_id != OCC_STAGE_OIR_LOWERING ||
        envelope.header.validity != OIR_VALIDITY_VALID ||
        envelope.header.job_id != 1u) goto cleanup;

    for (i = 0u; i < envelope.section_count; ++i) {
        OirSectionView section;
        if (oir_artifact_get_section(&envelope, i, &section) != OIR_STATUS_OK)
            goto cleanup;
        if (section.type == OIR_SECTION_PAYLOAD) {
            if (found_payload) goto cleanup;
            payload = section;
            found_payload = 1;
        } else if (section.type == OIR_SECTION_SOURCE_MAP) {
            if (found_source_map || section.version != OIR_SOURCE_MAP_VERSION ||
                (section.flags & OIR_SECTION_FLAG_REQUIRED) == 0u ||
                oir_source_map_open(section.data,(size_t)section.length,&source_map)!=OIR_STATUS_OK)
                goto cleanup;
            found_source_map = 1;
        } else if (section.type == OIR_SECTION_CONVERSION_MAP) {
            if (found_conversion_map || section.version != OIR_CONVERSION_MAP_VERSION ||
                (section.flags & OIR_SECTION_FLAG_REQUIRED) == 0u ||
                oir_conversion_map_open(section.data,(size_t)section.length,
                    &conversion_map)!=OIR_STATUS_OK)
                goto cleanup;
            found_conversion_map = 1;
        }
    }
    if (!found_payload || !found_source_map ||
        oir_module_open(payload.data, (size_t)payload.length, &module) != OIR_STATUS_OK ||
        module.type_count != expected_type_count || module.function_count != 1u ||
        module.block_count != expected_block_count ||
        module.runtime_check_obligation_count != expected_runtime_check_count ||
        module.instruction_count < 2u || module.value_count == 0u ||
        source_map.entity_count != module.instruction_count ||
        source_map.source_count == 0u || source_map.span_count == 0u ||
        oir_module_get_function(&module, 0u, &function) != OIR_STATUS_OK ||
        function.id != 1u || function.entry_block_id != 1u) {
        fprintf(stderr,"stage module structure mismatch: types=%u/%u blocks=%u/%u obligations=%u/%u instructions=%u source-map=%u\\n",
            module.type_count, expected_type_count, module.block_count,
            expected_block_count, module.runtime_check_obligation_count,
            expected_runtime_check_count, module.instruction_count,
            source_map.entity_count);
        goto cleanup;
    }
    for (i = 0u; i < source_map.entity_count; ++i) {
        OirSourceMapEntity entity;
        if (oir_source_map_get_entity(&source_map, i, &entity) != OIR_STATUS_OK ||
            entity.entity_kind != OIR_SOURCE_MAP_ENTITY_INSTRUCTION ||
            entity.entity_id != i + 1u || entity.source_id != 0u ||
            entity.ast_node_id == 0u) goto cleanup;
    }
    if (expected_conversion_count == 0u) {
        if (found_conversion_map) goto cleanup;
    } else {
        if (!found_conversion_map ||
            conversion_map.record_count != expected_conversion_count ||
            conversion_map.semantic_conversion_count != expected_conversion_count)
            goto cleanup;
        for (i=0u;i<conversion_map.record_count;i++) {
            OirConversionMapRecord mapping;
            OirModuleValue source_value,result_value;
            if (oir_conversion_map_get(&conversion_map,i,&mapping)!=OIR_STATUS_OK ||
                !mapping.node_id || !mapping.source_value_id || !mapping.result_value_id ||
                !mapping.source_semantic_type_id || !mapping.destination_semantic_type_id ||
                !mapping.source_module_type_id || !mapping.destination_module_type_id ||
                mapping.source_module_type_id>module.type_count ||
                mapping.destination_module_type_id>module.type_count ||
                oir_module_get_value(&module,mapping.source_value_id-1u,&source_value)!=OIR_STATUS_OK ||
                oir_module_get_value(&module,mapping.result_value_id-1u,&result_value)!=OIR_STATUS_OK ||
                source_value.type_id!=mapping.source_module_type_id ||
                result_value.type_id!=mapping.destination_module_type_id)
                goto cleanup;
            if (mapping.conversion_kind==OIR_SEMANTIC_CONVERSION_IDENTITY) {
                if (mapping.cast_instruction_id!=0u ||
                    mapping.source_value_id!=mapping.result_value_id)
                    goto cleanup;
            } else if (mapping.cast_instruction_id==0u ||
                mapping.cast_instruction_id>module.instruction_count) {
                goto cleanup;
            }
        }
    }
    {
        OccModuleArtifactInputV1 verify_inputs[2];
        OirArtifactView verified_envelope;
        memset(verify_inputs,0,sizeof(verify_inputs));
        verify_inputs[0].bytes=output;
        verify_inputs[0].length=(uint64_t)output_length;
        verify_inputs[1].bytes=semantic_bytes;
        verify_inputs[1].length=(uint64_t)semantic_length;
        {
            uint32_t verify_status=occ_module_loader_invoke(verifier_loaded,
                verify_inputs,2u,1u,&diagnostics,64u,16u*1024u*1024u,
                &verified_output,&verified_output_length);
            if(verify_status!=OCC_MODULE_LOADER_OK) {
                size_t diagnostic_index;
                fprintf(stderr,"verifier invoke failed status=%u\\n",verify_status);
                for(diagnostic_index=0u;diagnostic_index<occ_diagnostics_count(&diagnostics);
                    ++diagnostic_index) {
                    OccDiagnosticView diagnostic;
                    if(occ_diagnostics_get(&diagnostics,diagnostic_index,&diagnostic))
                        fprintf(stderr,"verifier diagnostic code=%u message=%.*s\\n",
                            diagnostic.record->code,(int)diagnostic.record->message_length,
                            diagnostic.message?diagnostic.message:"");
                }
                goto cleanup;
            }
        }
        if(!verified_output ||
           occ_diagnostics_count_severity(&diagnostics,OCC_DIAG_ERROR)!=0u ||
           occ_diagnostics_count_severity(&diagnostics,OCC_DIAG_FATAL)!=0u ||
           oir_artifact_open(verified_output,verified_output_length,
                &verified_envelope)!=OIR_STATUS_OK ||
           verified_envelope.header.artifact_kind!=OIR_KIND_MODULE ||
           verified_envelope.header.producer_stage_id!=OCC_STAGE_OIR_VERIFY ||
           verified_envelope.header.validity!=OIR_VALIDITY_VALID ||
           verified_envelope.header.job_id!=1u) {
            fprintf(stderr,"verifier output contract invalid; diagnostics=%zu errors=%zu length=%zu\\n",
                occ_diagnostics_count(&diagnostics),
                occ_diagnostics_count_severity(&diagnostics,OCC_DIAG_ERROR),
                verified_output_length);
            goto cleanup;
        }
    }

    if (expected_runtime_check_count != 0u) {
        OirModuleRuntimeCheckObligation obligation;
        OirModuleInstruction check, branch, trap, subject;
        OirModuleOperand operand;
        OirStatus obligation_status =
            oir_module_get_runtime_check_obligation(&module, 0u, &obligation);
        if (expected_runtime_check_count != 1u ||
            module.check_registry_major != OIR_RUNTIME_CHECK_REGISTRY_MAJOR ||
            module.fault_registry_major != OIR_RUNTIME_FAULT_REGISTRY_MAJOR ||
            obligation_status != OIR_STATUS_OK ||
            obligation.obligation_id != 1u ||
            obligation.check_kind_id != OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE ||
            obligation.flags != OIR_MODULE_RUNTIME_CHECK_FLAG_REQUIRED ||
            obligation.source_node_id == 0u ||
            obligation.subject_operand_ordinal != 0u ||
            obligation.checked_value_id == 0u ||
            obligation.constraint_type_id == 0u ||
            oir_module_get_instruction(&module, obligation.check_instruction_id - 1u,
                &check) != OIR_STATUS_OK ||
            oir_module_get_instruction(&module, obligation.branch_instruction_id - 1u,
                &branch) != OIR_STATUS_OK ||
            oir_module_get_instruction(&module, obligation.trap_instruction_id - 1u,
                &trap) != OIR_STATUS_OK ||
            oir_module_get_instruction(&module, obligation.subject_instruction_id - 1u,
                &subject) != OIR_STATUS_OK ||
            check.opcode_id != OIR_OP_CHECK ||
            branch.opcode_id != OIR_OP_COND_BRANCH ||
            trap.opcode_id != OIR_OP_TRAP ||
            subject.opcode_id != OIR_OP_CAST ||
            oir_module_get_operand(&module, check.first_operand + 1u, &operand) != OIR_STATUS_OK ||
            operand.kind != OIR_OPERAND_VALUE ||
            operand.reference_id != obligation.checked_value_id) {
            fprintf(stderr,"runtime obligation structure assertion failed\\n");
            goto cleanup;
        }
    }

    /* Runtime-check association negative matrix. Each mutation remains
       structurally decodable unless the test specifically targets duplicate
       canonical obligation keys. */
    if (expected_runtime_check_count != 0u) {
        OirModuleRuntimeCheckObligation original, variant, pair[2];
        if (expected_runtime_check_count != 1u ||
            oir_module_get_runtime_check_obligation(&module, 0u,
                &original) != OIR_STATUS_OK ||
            module.value_count < 2u || module.type_count < 2u)
            goto cleanup;

        variant = original;
        {
            uint32_t source_index, wrong_node_id = 0u;
            for (source_index = 0u; source_index < source_map.entity_count;
                 ++source_index) {
                OirSourceMapEntity source_entity;
                if (oir_source_map_get_entity(&source_map, source_index,
                        &source_entity) != OIR_STATUS_OK)
                    goto cleanup;
                if (source_entity.ast_node_id != 0u &&
                    source_entity.ast_node_id != original.source_node_id) {
                    wrong_node_id = source_entity.ast_node_id;
                    break;
                }
            }
            if (wrong_node_id == 0u) goto cleanup;
            variant.source_node_id = wrong_node_id;
        }
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 8628u))
            goto cleanup;

        variant = original;
        variant.subject_operand_ordinal = 1u;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        variant = original;
        variant.checked_value_id =
            original.checked_value_id == module.value_count ? 1u : module.value_count;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        variant = original;
        variant.constraint_type_id =
            original.constraint_type_id == 1u ? 2u : 1u;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        variant = original;
        variant.subject_instruction_id = original.branch_instruction_id;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        variant = original;
        variant.check_instruction_id = original.branch_instruction_id;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        variant = original;
        variant.branch_instruction_id = original.check_instruction_id;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        variant = original;
        variant.trap_instruction_id = original.check_instruction_id;
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, &variant, 1u, 0u))
            goto cleanup;

        /* Missing obligation: CHECK/TRAP must not survive without provenance. */
        if (!test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, NULL, 0u, 0u))
            goto cleanup;

        /* An extra obligation with a distinct subject is structurally valid,
           but the Verifier must reject the unpaired extra proof claim. */
        pair[0] = original;
        pair[1] = original;
        pair[1].obligation_id = 2u;
        pair[1].subject_instruction_id = module.instruction_count;
        if (pair[1].subject_instruction_id <= pair[0].subject_instruction_id ||
            !test_rejects_runtime_module_variant(verifier_loaded,
                output, output_length, semantic_bytes, semantic_length,
                &module, pair, 2u, 0u))
            goto cleanup;

        /* A duplicate canonical key is rejected by the OIR module codec. */
        pair[1] = original;
        pair[1].obligation_id = 2u;
        {
            uint8_t duplicate_payload[32768];
            size_t duplicate_written = 0u;
            if (serialize_runtime_module_variant(&module, pair, 2u,
                    duplicate_payload, sizeof(duplicate_payload),
                    &duplicate_written))
                goto cleanup;
        }
    }

    /* Cross-artifact negative: a syntactically valid sidecar with a dangling
       source SSA value must be rejected by the independent Verifier. */
    if(expected_conversion_count!=0u) {
        OirSectionInput sections[4];
        OirArtifactHeader bad_header;
        OirConversionMapRecord* bad_records=NULL;
        uint8_t* bad_conversion_bytes=NULL;
        uint8_t* bad_artifact=NULL;
        size_t bad_conversion_capacity=0u,bad_conversion_length=0u;
        size_t bad_artifact_capacity=OIR_HEADER_SIZE,bad_artifact_length=0u;
        uint32_t section_index;
        int replaced_conversion=0, saw_provenance_error=0, negative_ok=0;
        OccModuleArtifactInputV1 verify_inputs[2];
        uint8_t* rejected_output=NULL;
        size_t rejected_output_length=0u;
        uint32_t verify_status;
        if(envelope.section_count>4u) goto negative_cleanup;
        memset(sections,0,sizeof(sections));
        for(section_index=0u;section_index<envelope.section_count;section_index++) {
            OirSectionView section;
            if(oir_artifact_get_section(&envelope,section_index,&section)!=OIR_STATUS_OK)
                goto negative_cleanup;
            sections[section_index].type=section.type;
            sections[section_index].version=section.version;
            sections[section_index].flags=section.flags;
            sections[section_index].data=section.data;
            sections[section_index].length=section.length;
            if(section.type==OIR_SECTION_CONVERSION_MAP) {
                OirConversionMapView sidecar;
                uint32_t record_index;
                size_t bad_record_bytes;
                if(replaced_conversion ||
                   oir_conversion_map_open(section.data,(size_t)section.length,&sidecar)!=OIR_STATUS_OK ||
                   sidecar.record_count==0u ||
                   !checked_size_multiply((size_t)sidecar.record_count,
                       sizeof(*bad_records), &bad_record_bytes))
                    goto negative_cleanup;
                bad_records=(OirConversionMapRecord*)calloc(1u,bad_record_bytes);
                bad_conversion_capacity=OIR_CONVERSION_MAP_HEADER_SIZE+
                    (size_t)sidecar.record_count*OIR_CONVERSION_MAP_RECORD_SIZE;
                bad_conversion_bytes=(uint8_t*)malloc(bad_conversion_capacity);
                if(!bad_records||!bad_conversion_bytes) goto negative_cleanup;
                for(record_index=0u;record_index<sidecar.record_count;record_index++)
                    if(oir_conversion_map_get(&sidecar,record_index,
                            &bad_records[record_index])!=OIR_STATUS_OK)
                        goto negative_cleanup;
                bad_records[0].source_value_id=module.value_count+1u;
                if(oir_conversion_map_write(bad_conversion_bytes,bad_conversion_capacity,
                        bad_records,sidecar.record_count,sidecar.semantic_conversion_count,
                        &bad_conversion_length)!=OIR_STATUS_OK ||
                   bad_conversion_length!=bad_conversion_capacity)
                    goto negative_cleanup;
                sections[section_index].data=bad_conversion_bytes;
                sections[section_index].length=bad_conversion_length;
                replaced_conversion=1;
            }
            {
                size_t section_bytes;
                if (!checked_size_add((size_t)section.length,
                        OIR_SECTION_HEADER_SIZE, &section_bytes) ||
                    !checked_size_add(bad_artifact_capacity, section_bytes,
                        &bad_artifact_capacity))
                    goto negative_cleanup;
            }
        }
        if(!replaced_conversion) goto negative_cleanup;
        bad_artifact=(uint8_t*)malloc(bad_artifact_capacity);
        if(!bad_artifact) goto negative_cleanup;
        bad_header=envelope.header;
        if(oir_artifact_write(bad_artifact,bad_artifact_capacity,&bad_header,
                sections,envelope.section_count,&bad_artifact_length)!=OIR_STATUS_OK)
            goto negative_cleanup;

        free(verified_output); verified_output=NULL; verified_output_length=0u;
        occ_diagnostics_destroy(&diagnostics);
        occ_diagnostics_init(&diagnostics);
        memset(verify_inputs,0,sizeof(verify_inputs));
        verify_inputs[0].bytes=bad_artifact;
        verify_inputs[0].length=(uint64_t)bad_artifact_length;
        verify_inputs[1].bytes=semantic_bytes;
        verify_inputs[1].length=(uint64_t)semantic_length;
        verify_status=occ_module_loader_invoke(verifier_loaded,verify_inputs,2u,1u,
            &diagnostics,64u,16u*1024u*1024u,&rejected_output,&rejected_output_length);
        for(section_index=0u;section_index<occ_diagnostics_count(&diagnostics);section_index++) {
            OccDiagnosticView diagnostic;
            if(occ_diagnostics_get(&diagnostics,section_index,&diagnostic) &&
               diagnostic.record->code==8628u)
                saw_provenance_error=1;
        }
        if(verify_status==OCC_MODULE_LOADER_INVOKE_FAILED &&
           rejected_output==NULL && rejected_output_length==0u &&
           saw_provenance_error)
            negative_ok=1;
negative_cleanup:
        free(rejected_output);
        free(bad_artifact);
        free(bad_conversion_bytes);
        free(bad_records);
        if(!negative_ok) goto cleanup;
    }
    {
        int mutation;
        for (mutation = 1; mutation <= 3; ++mutation) {
            if (!test_rejects_source_map_variant(verifier_loaded,
                    output, output_length, semantic_bytes, semantic_length,
                    mutation)) {
                fprintf(stderr, "cross-artifact SOURCE_MAP mutation %d was not rejected as expected\\n",
                    mutation);
                goto cleanup;
            }
        }
    }
    if (expected_conversion_count != 0u) {
        int mutation;
        for (mutation = 1; mutation <= 9; ++mutation) {
            /* Mutation 8 needs a third SSA value; defer it to a richer fixture. */
            if (mutation == 8 &&
                (conversion_mutation8_tested || module.value_count <= 2u))
                continue;
            if (!test_rejects_conversion_provenance_variant(verifier_loaded,
                    output, output_length, semantic_bytes, semantic_length,
                    mutation)) {
                fprintf(stderr, "cross-artifact CONVERSION_MAP mutation %d was not rejected as expected\\n",
                    mutation);
                goto cleanup;
            }
            if (mutation == 8)
                conversion_mutation8_tested = 1;
        }
        if (test_float_family_mutations) {
            uint32_t type_index, binary_type_id = 0u, decimal_type_id = 0u;
            OirModuleType type;
            for (type_index = 0u; type_index < module.type_count; ++type_index) {
                if (oir_module_get_type(&module, type_index, &type) != OIR_STATUS_OK)
                    goto cleanup;
                if (type.kind != OIR_MODULE_TYPE_FLOAT) continue;
                if ((type.flags & OIR_MODULE_TYPE_FLAG_FLOAT_BINARY) != 0u)
                    binary_type_id = type.id;
                if ((type.flags & OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL) != 0u)
                    decimal_type_id = type.id;
            }
            if (!binary_type_id || !decimal_type_id) goto cleanup;
            {
                OirModuleType binary_type, decimal_type;
                if (oir_module_get_type(&module, binary_type_id - 1u,
                        &binary_type) != OIR_STATUS_OK ||
                    oir_module_get_type(&module, decimal_type_id - 1u,
                        &decimal_type) != OIR_STATUS_OK ||
                    !test_rejects_float_family_flag_variant(verifier_loaded,
                        output, output_length, semantic_bytes, semantic_length,
                        &module, binary_type_id,
                        (binary_type.flags & ~OIR_MODULE_TYPE_FLAG_FLOAT_BINARY) |
                            OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL) ||
                    !test_rejects_float_family_flag_variant(verifier_loaded,
                        output, output_length, semantic_bytes, semantic_length,
                        &module, decimal_type_id,
                        (decimal_type.flags & ~OIR_MODULE_TYPE_FLAG_FLOAT_DECIMAL) |
                            OIR_MODULE_TYPE_FLAG_FLOAT_BINARY))
                    goto cleanup;
            }
        }
    }
    ok = 1;

cleanup:
    free(verified_output);
    free(output);
    occ_diagnostics_destroy(&diagnostics);
    return ok;
}

static int test_lowering_stage_rejects_bad_input(
    const OccLoadedStageModule* loaded
) {
    static const uint8_t invalid_bytes[] = { 'N', 'O', 'T', 'O', 'I', 'R' };
    OccModuleArtifactInputV1 input;
    OccDiagnosticCollector diagnostics;
    uint8_t* output = NULL;
    size_t output_length = 0u;
    uint32_t status;

    memset(&input, 0, sizeof(input));
    input.bytes = invalid_bytes;
    input.length = sizeof(invalid_bytes);
    occ_diagnostics_init(&diagnostics);
    status = occ_module_loader_invoke(loaded, &input, 1u, 1u, &diagnostics,
        64u, 16u * 1024u * 1024u, &output, &output_length);
    free(output);
    occ_diagnostics_destroy(&diagnostics);
    /* Any loader rejection is valid here; the contract is that malformed
     * input never yields a published output artifact. */
    return status != OCC_MODULE_LOADER_OK &&
        output == NULL && output_length == 0u;
}

static int module_find_opcode(
    const OirModuleView* module, uint16_t opcode, uint32_t start,
    uint32_t* out_index
) {
    uint32_t i;
    if(!module||!out_index) return 0;
    for(i=start;i<module->instruction_count;i++) {
        OirModuleInstruction instruction;
        if(oir_module_get_instruction(module,i,&instruction)!=OIR_STATUS_OK)
            return 0;
        if(instruction.opcode_id==opcode) {
            *out_index=i;
            return 1;
        }
    }
    return 0;
}

static int serialize_runtime_module_variant(
    const OirModuleView* module,
    const OirModuleRuntimeCheckObligation* obligations,
    uint32_t obligation_count,
    uint8_t* output,
    size_t output_capacity,
    size_t* out_written
) {
    OirModuleType types[64];
    OirModuleFunction functions[8];
    OirModuleBlock blocks[64];
    OirModuleValue values[128];
    OirModuleInstruction instructions[128];
    OirModuleOperand operands[256];
    OirModuleFunctionSignature signatures[8];
    OirModuleFunctionEffect effects[8];
    OirModuleInput input;
    uint32_t i;
    if (out_written) *out_written = 0u;
    if (!module || !output || !out_written ||
        module->type_count > 64u || module->function_count > 8u ||
        module->block_count > 64u || module->value_count > 128u ||
        module->instruction_count > 128u || module->operand_count > 256u ||
        module->function_signature_count > 8u ||
        module->function_effect_count > 8u ||
        module->parameter_type_count != 0u ||
        module->runtime_check_payload_length != 0u ||
        module->block_parameter_count != 0u ||
        module->edge_argument_count != 0u ||
        module->address_space_count != 0u ||
        module->pointer_descriptor_count != 0u ||
        module->memory_access_count != 0u ||
        (obligation_count != 0u && !obligations))
        return 0;
    for (i = 0u; i < module->type_count; ++i)
        if (oir_module_get_type(module, i, &types[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->function_count; ++i)
        if (oir_module_get_function(module, i, &functions[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->block_count; ++i)
        if (oir_module_get_block(module, i, &blocks[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->value_count; ++i)
        if (oir_module_get_value(module, i, &values[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->instruction_count; ++i)
        if (oir_module_get_instruction(module, i, &instructions[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->operand_count; ++i)
        if (oir_module_get_operand(module, i, &operands[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->function_signature_count; ++i)
        if (oir_module_get_function_signature(module, i, &signatures[i]) != OIR_STATUS_OK) return 0;
    for (i = 0u; i < module->function_effect_count; ++i)
        if (oir_module_get_function_effect(module, i, &effects[i]) != OIR_STATUS_OK) return 0;

    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = module->type_count;
    input.functions = functions; input.function_count = module->function_count;
    input.blocks = blocks; input.block_count = module->block_count;
    input.values = values; input.value_count = module->value_count;
    input.instructions = instructions; input.instruction_count = module->instruction_count;
    input.operands = operands; input.operand_count = module->operand_count;
    input.strings = module->strings; input.strings_length = module->strings_length;
    input.schema_minor = module->schema_minor;
    input.function_signatures = signatures;
    input.function_signature_count = module->function_signature_count;
    input.runtime_check_obligations = obligations;
    input.runtime_check_obligation_count = obligation_count;
    if (obligation_count != 0u) {
        input.check_registry_major = module->check_registry_major;
        input.check_registry_minor = module->check_registry_minor;
        input.fault_registry_major = module->fault_registry_major;
        input.fault_registry_minor = module->fault_registry_minor;
    }
    input.function_effects = effects;
    input.function_effect_count = module->function_effect_count;
    return oir_module_write(output, output_capacity, &input, out_written) == OIR_STATUS_OK;
}

static int test_rejects_runtime_module_variant(
    const OccLoadedStageModule* verifier_loaded,
    const uint8_t* original_artifact,
    size_t original_artifact_length,
    const uint8_t* semantic_bytes,
    size_t semantic_length,
    const OirModuleView* original_module,
    const OirModuleRuntimeCheckObligation* obligations,
    uint32_t obligation_count,
    uint32_t expected_diagnostic_code
) {
    uint8_t module_bytes[32768], bad_artifact[65536];
    size_t module_written = 0u, bad_artifact_length = 0u;
    size_t bad_artifact_capacity = OIR_HEADER_SIZE;
    OirArtifactView envelope;
    OirSectionInput sections[4];
    OirArtifactHeader header;
    OccModuleArtifactInputV1 verify_inputs[2];
    OccDiagnosticCollector diagnostics;
    uint8_t* rejected_output = NULL;
    size_t rejected_output_length = 0u;
    uint32_t i, verify_status;
    int replaced_payload = 0, rejected = 0, saw_expected_diagnostic = 0;

    if (!verifier_loaded || !original_artifact || !semantic_bytes ||
        !original_module || !serialize_runtime_module_variant(original_module,
            obligations, obligation_count, module_bytes, sizeof(module_bytes),
            &module_written))
        return 0;
    if (oir_artifact_open(original_artifact, original_artifact_length,
            &envelope) != OIR_STATUS_OK || envelope.section_count > 4u)
        return 0;
    memset(sections, 0, sizeof(sections));
    for (i = 0u; i < envelope.section_count; ++i) {
        OirSectionView section;
        if (oir_artifact_get_section(&envelope, i, &section) != OIR_STATUS_OK)
            return 0;
        sections[i].type = section.type;
        sections[i].version = section.version;
        sections[i].flags = section.flags;
        sections[i].data = section.data;
        sections[i].length = section.length;
        if (section.type == OIR_SECTION_PAYLOAD) {
            if (replaced_payload) return 0;
            sections[i].data = module_bytes;
            sections[i].length = module_written;
            replaced_payload = 1;
        }
        {
            size_t section_bytes;
            if (!checked_size_add((size_t)sections[i].length,
                    OIR_SECTION_HEADER_SIZE, &section_bytes) ||
                !checked_size_add(bad_artifact_capacity, section_bytes,
                    &bad_artifact_capacity))
                return 0;
        }
    }
    if (!replaced_payload || bad_artifact_capacity > sizeof(bad_artifact))
        return 0;
    header = envelope.header;
    if (oir_artifact_write(bad_artifact, sizeof(bad_artifact), &header,
            sections, envelope.section_count, &bad_artifact_length) != OIR_STATUS_OK)
        return 0;

    occ_diagnostics_init(&diagnostics);
    memset(verify_inputs, 0, sizeof(verify_inputs));
    verify_inputs[0].bytes = bad_artifact;
    verify_inputs[0].length = (uint64_t)bad_artifact_length;
    verify_inputs[1].bytes = semantic_bytes;
    verify_inputs[1].length = (uint64_t)semantic_length;
    verify_status = occ_module_loader_invoke(verifier_loaded, verify_inputs,
        2u, 1u, &diagnostics, 64u, 16u * 1024u * 1024u,
        &rejected_output, &rejected_output_length);
    for (i = 0u; i < occ_diagnostics_count(&diagnostics); ++i) {
        OccDiagnosticView diagnostic;
        if (occ_diagnostics_get(&diagnostics, i, &diagnostic) &&
            (expected_diagnostic_code == 0u ||
             diagnostic.record->code == expected_diagnostic_code))
            saw_expected_diagnostic = 1;
    }
    rejected = verify_status == OCC_MODULE_LOADER_INVOKE_FAILED &&
        rejected_output == NULL && rejected_output_length == 0u &&
        saw_expected_diagnostic;
    free(rejected_output);
    occ_diagnostics_destroy(&diagnostics);
    return rejected;
}

static int test_rejects_float_family_flag_variant(
    const OccLoadedStageModule* verifier_loaded,
    const uint8_t* original_artifact,
    size_t original_artifact_length,
    const uint8_t* semantic_bytes,
    size_t semantic_length,
    const OirModuleView* module,
    uint32_t type_id,
    uint32_t replacement_flags
) {
    uint8_t module_bytes[32768], bad_artifact[65536];
    size_t module_length = 0u, artifact_length = 0u;
    size_t artifact_capacity = OIR_HEADER_SIZE;
    OirArtifactView envelope;
    OirSectionInput sections[4];
    OirArtifactHeader header;
    OccModuleArtifactInputV1 inputs[2];
    OccDiagnosticCollector diagnostics;
    uint8_t* rejected_output = NULL;
    size_t rejected_output_length = 0u;
    size_t type_offset;
    uint32_t i, verify_status;
    int replaced_payload = 0, rejected = 0;

    if (!verifier_loaded || !original_artifact || !semantic_bytes || !module ||
        type_id == 0u || type_id > module->type_count ||
        !module->types ||
        oir_artifact_open(original_artifact, original_artifact_length,
            &envelope) != OIR_STATUS_OK || envelope.section_count > 4u)
        return 0;
    {
        OirSectionView payload;
        int found = 0;
        for (i = 0u; i < envelope.section_count; ++i) {
            OirSectionView section;
            if (oir_artifact_get_section(&envelope, i, &section) != OIR_STATUS_OK)
                return 0;
            if (section.type == OIR_SECTION_PAYLOAD) {
                payload = section;
                found = 1;
                break;
            }
        }
        if (!found || payload.length > sizeof(module_bytes)) return 0;
        if (module->types < payload.data ||
            module->types >= payload.data + payload.length)
            return 0;
        type_offset = (size_t)(module->types - payload.data);
        if (type_offset > (size_t)payload.length ||
            (size_t)payload.length - type_offset <
                (size_t)module->type_count * 12u)
            return 0;
        memcpy(module_bytes, payload.data, (size_t)payload.length);
        put32(module_bytes + type_offset + (size_t)(type_id - 1u) * 12u + 8u,
            replacement_flags);
        module_length = (size_t)payload.length;
    }

    memset(sections, 0, sizeof(sections));
    for (i = 0u; i < envelope.section_count; ++i) {
        OirSectionView section;
        if (oir_artifact_get_section(&envelope, i, &section) != OIR_STATUS_OK)
            return 0;
        sections[i].type = section.type;
        sections[i].version = section.version;
        sections[i].flags = section.flags;
        sections[i].data = section.data;
        sections[i].length = section.length;
        if (section.type == OIR_SECTION_PAYLOAD) {
            if (replaced_payload) return 0;
            sections[i].data = module_bytes;
            sections[i].length = module_length;
            replaced_payload = 1;
        }
        {
            size_t section_bytes;
            if (!checked_size_add((size_t)sections[i].length,
                    OIR_SECTION_HEADER_SIZE, &section_bytes) ||
                !checked_size_add(artifact_capacity, section_bytes,
                    &artifact_capacity))
                return 0;
        }
    }
    if (!replaced_payload || artifact_capacity > sizeof(bad_artifact)) return 0;
    header = envelope.header;
    if (oir_artifact_write(bad_artifact, sizeof(bad_artifact), &header,
            sections, envelope.section_count, &artifact_length) != OIR_STATUS_OK)
        return 0;

    occ_diagnostics_init(&diagnostics);
    memset(inputs, 0, sizeof(inputs));
    inputs[0].bytes = bad_artifact;
    inputs[0].length = (uint64_t)artifact_length;
    inputs[1].bytes = semantic_bytes;
    inputs[1].length = (uint64_t)semantic_length;
    verify_status = occ_module_loader_invoke(verifier_loaded, inputs, 2u,
        1u, &diagnostics, 64u, 16u * 1024u * 1024u,
        &rejected_output, &rejected_output_length);
    rejected = verify_status == OCC_MODULE_LOADER_INVOKE_FAILED &&
        rejected_output == NULL && rejected_output_length == 0u &&
        occ_diagnostics_count(&diagnostics) != 0u;
    free(rejected_output);
    occ_diagnostics_destroy(&diagnostics);
    return rejected;
}

static int test_real_frontend_to_module(const OccLoadedStageModule* stage_module,
    const OccLoadedStageModule* verifier_module, const uint8_t* source,
    size_t source_length, int arithmetic) {
    ParserContext* parser = NULL;
    SemanticContext semantic;
    OirAstPointerIndexEntry index[256];
    OirAstNodeRecord records[256];
    uint8_t fields[16384], strings[4096], ast_payload[32768];
    uint32_t node_count = 0u;
    OirAstFrontendRequirements requirements;
    TestResolver resolver;
    uint8_t semantic_artifact[65536];
    uint8_t ast_artifact_bytes[32768], source_map_payload[8192];
    OirSourceMapSpan source_spans[256];
    size_t semantic_length = 0u, ast_artifact_length = 0u, ast_artifact_required = 0u;
    OirSemanticAstArtifactView artifact;
    OirArtifactView ast_envelope;
    OirSectionView ast_payload_section = {0}, ast_source_map_section = {0};
    int found_ast_payload = 0, found_ast_source_map = 0;
    uint32_t incoming[256], owner_scope[257];
    uint8_t visited[256];
    OirAstGraphStackEntry graph_stack[256];
    OirLoweringWorkspace workspace;
    OirModuleType module_types[64];
    uint32_t semantic_type_map[64];
    OirConversionMapRecord conversion_maps[64];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[32];
    OirModuleValue values[32];
    OirLoweringLocal locals[8];
    OirModuleInstruction instructions[64];
    OirModuleOperand operands[128];
    OirModuleRuntimeCheckObligation runtime_check_obligations[8];
    OirModuleBlockParameter block_parameters[64];
    uint32_t parameter_type_ids[64];
    OirModuleEdgeArgument edge_arguments[128];
    uint8_t module_strings[64], module_bytes[8192];
    size_t module_length = 0u;
    OirModuleView module;
    int ok = 0;
    int semantic_initialized = 0;
    const char* failed_at = "parser";

    memset(&semantic, 0, sizeof(semantic));
    memset(&workspace, 0, sizeof(workspace));
    memset(semantic_type_map,0,sizeof(semantic_type_map));
    memset(conversion_maps,0,sizeof(conversion_maps));
    memset(&artifact, 0, sizeof(artifact));
    memset(&module, 0, sizeof(module));
    parser = parser_init_source("real-lowering.nxf", source, source_length);
    if (!parser || parser_run(parser) != PARSER_STATUS_OK ||
        parser_get_status(parser) != PARSER_STATUS_OK || !parser->ast_root)
        goto cleanup;

    failed_at = "AST frontend index/measure/write";
    {
        OirStatus ast_status = oir_ast_frontend_index_build((ASTNode*)parser->ast_root,
            index, 256u, &node_count);
        if (ast_status != OIR_STATUS_OK) {
            if (arithmetic == 8) fprintf(stderr, "bit fixture=8 AST index status=%u\\n", (unsigned)ast_status);
            goto cleanup;
        }
        ast_status = oir_ast_frontend_measure((ASTNode*)parser->ast_root,
            index, 256u, node_count, &requirements);
        if (ast_status != OIR_STATUS_OK ||
            requirements.field_data_length > sizeof(fields) ||
            requirements.string_table_length > sizeof(strings) ||
            requirements.payload_size > sizeof(ast_payload)) {
            if (arithmetic == 8) fprintf(stderr, "bit fixture=8 AST measure status=%u nodes=%u fields=%u strings=%u payload=%zu\\n",
                (unsigned)ast_status, node_count, requirements.field_data_length,
                requirements.string_table_length, requirements.payload_size);
            goto cleanup;
        }
        ast_status = oir_ast_artifact_write_frontend_ast_with_source_map(
            (ASTNode*)parser->ast_root,index,256u,node_count,records,256u,
            fields,sizeof(fields),strings,sizeof(strings),ast_payload,sizeof(ast_payload),
            0u,(uint64_t)source_length,source_spans,256u,
            source_map_payload,sizeof(source_map_payload),ast_artifact_bytes,
            sizeof(ast_artifact_bytes),1u,&ast_artifact_length,
            &ast_artifact_required,&requirements);
        if (ast_status != OIR_STATUS_OK ||
            oir_artifact_open(ast_artifact_bytes,ast_artifact_length,&ast_envelope)!=OIR_STATUS_OK)
            goto cleanup;
        {
            uint32_t section_index;
            for(section_index=0u;section_index<ast_envelope.section_count;section_index++) {
                OirSectionView section;
                if(oir_artifact_get_section(&ast_envelope,section_index,&section)!=OIR_STATUS_OK)
                    goto cleanup;
                if(section.type==OIR_SECTION_PAYLOAD) {
                    ast_payload_section=section; found_ast_payload=1;
                } else if(section.type==OIR_SECTION_SOURCE_MAP) {
                    ast_source_map_section=section; found_ast_source_map=1;
                }
            }
        }
        if(!found_ast_payload || !found_ast_source_map) goto cleanup;
    }

    failed_at = "Semantic check/finalize";
    resolver.entries = index;
    resolver.capacity = 256u;
    semantic_init(&semantic, "real-lowering.nxf", NULL);
    semantic_initialized = 1;
    semantic_attach_node_id_resolver(&semantic, test_resolve_node_id, &resolver);
    semantic_check(&semantic, (ASTNode*)parser->ast_root);
    if (semantic.error_count != 0) {
        if (arithmetic == 7 || arithmetic == 8 || arithmetic == 9)
            fprintf(stderr, "bitwise/shift semantic errors=%d\\n", semantic.error_count);
        goto cleanup;
    }
    if (semantic_finalize_result(&semantic, node_count) != SEMANTIC_RESULT_OK ||
        semantic.result.finalized != 1u) goto cleanup;
    failed_at = "Semantic AST artifact write";
    if (oir_semantic_ast_artifact_write_with_source_map(ast_payload_section.data,
            (size_t)ast_payload_section.length,ast_source_map_section.data,
            (size_t)ast_source_map_section.length,&semantic.result,1u,semantic_artifact,
            sizeof(semantic_artifact), &semantic_length) != OIR_STATUS_OK)
        goto cleanup;
    failed_at = "Semantic AST artifact open/graph validation";
    if (oir_semantic_ast_artifact_open(semantic_artifact, semantic_length,
            &artifact, incoming, 256u, visited, 256u, graph_stack, 256u,
            owner_scope, 257u) != OIR_STATUS_OK)
        goto cleanup;

    failed_at = "OIR lowering";
    workspace.types = module_types; workspace.type_capacity = 64u;
    workspace.semantic_type_to_module_type_ids=semantic_type_map;
    workspace.semantic_type_map_capacity=64u;
    workspace.conversion_map_records=conversion_maps;
    workspace.conversion_map_capacity=64u;
    workspace.functions = functions; workspace.function_capacity = 1u;
    workspace.blocks = blocks; workspace.block_capacity = 32u;
    workspace.values = values; workspace.value_capacity = 32u;
    workspace.runtime_check_obligations = runtime_check_obligations;
    workspace.runtime_check_obligation_capacity = 8u;
    workspace.block_parameters = block_parameters;
    workspace.block_parameter_capacity = 64u;
    workspace.parameter_type_ids = parameter_type_ids;
    workspace.parameter_type_capacity = 64u;
    workspace.edge_arguments = edge_arguments;
    workspace.edge_argument_capacity = 128u;
    workspace.locals = locals; workspace.local_capacity = 8u;
    workspace.instructions = instructions; workspace.instruction_capacity = 64u;
    workspace.operands = operands; workspace.operand_capacity = 128u;
    workspace.strings = module_strings; workspace.string_capacity = sizeof(module_strings);
    {
        OirStatus lower_status = oir_lower_semantic_ast_return(&artifact, &workspace,
            module_bytes, sizeof(module_bytes), &module_length);
        if (lower_status != OIR_STATUS_OK) {
            uint32_t ti, ai;
            fprintf(stderr, "lower fixture=%d status=%u types=%u annotations=%u\\n",
                arithmetic,(unsigned)lower_status,artifact.types.record_count,
                artifact.annotations.record_count);
            if (arithmetic == 14)
                fprintf(stderr, "workspace params=%u edgeargs=%u conversions=%u runtime=%u\\n",
                    workspace.block_parameter_count, workspace.edge_argument_count,
                    workspace.conversion_map_count,
                    workspace.runtime_check_obligation_count);
            for(ti=0u;ti<artifact.types.record_count;ti++) {
                OirSemanticType stype; const uint8_t* tname=NULL;
                if(oir_semantic_types_get(&artifact.types,ti,&stype,&tname)==OIR_STATUS_OK)
                    fprintf(stderr," type id=%u kind=%u flags=%u name=%.*s map=%u\\n",
                        stype.type_id,stype.kind,stype.flags,(int)stype.name_length,
                        (const char*)tname,semantic_type_map[stype.type_id]);
            }
            for(ai=0u;ai<artifact.annotations.record_count;ai++) {
                OirSemanticAnnotation ann;
                if(oir_semantic_annotations_get(&artifact.annotations,ai,&ann)==OIR_STATUS_OK)
                    fprintf(stderr," annotation node=%u type=%u symbol=%u\\n",
                        ann.node_id,ann.resolved_type_id,ann.resolved_symbol_id);
            }
            for(ai=0u;ai<artifact.conversions.record_count;ai++) {
                OirSemanticConversion conv;
                if(oir_semantic_conversions_get(&artifact.conversions,ai,&conv)==OIR_STATUS_OK)
                    fprintf(stderr," conversion[%u] node=%u operand=%u src=%u dst=%u kind=%u flags=%u\\n",
                        ai,conv.node_id,conv.operand_ordinal,conv.source_type_id,
                        conv.destination_type_id,conv.kind,conv.flags);
            }
            for(ai=0u;ai<workspace.conversion_map_capacity;ai++) {
                if(conversion_maps[ai].source_value_id)
                    fprintf(stderr," map[%u] node=%u srcv=%u resultv=%u cast=%u\\n",
                        ai,conversion_maps[ai].node_id,conversion_maps[ai].source_value_id,
                        conversion_maps[ai].result_value_id,conversion_maps[ai].cast_instruction_id);
            }
            goto cleanup;
        }
    }
    failed_at = "OIR module open/contract";
    {
        OirStatus open_status = oir_module_open(module_bytes, module_length, &module);
        if (open_status != OIR_STATUS_OK) {
            if (arithmetic == 7 || arithmetic == 8 || arithmetic == 9)
                fprintf(stderr, "bit fixture=%d module open status=%u length=%zu\\n",
                    arithmetic, (unsigned)open_status, module_length);
            goto cleanup;
        }
    }
    failed_at = "OIR module type/return contract";
    if ((arithmetic == 10 || arithmetic == 11 || arithmetic == 12
            ? module.type_count < 4u
            : module.type_count != ((arithmetic == 5 || arithmetic == 6 || arithmetic == 13 || arithmetic == 14 || arithmetic == 15) ? 4u : 3u)) ||
        module.function_count != 1u) {
        fprintf(stderr, "fixture=%d header types=%u functions=%u blocks=%u ins=%u values=%u\\n",
            arithmetic,module.type_count,module.function_count,module.block_count,
            module.instruction_count,module.value_count);
        if (arithmetic == 7 || arithmetic == 8 || arithmetic == 9)
            fprintf(stderr, "bit fixture=%d module header types=%u functions=%u blocks=%u ins=%u operands=%u values=%u\\n",
                arithmetic, module.type_count, module.function_count, module.block_count,
                module.instruction_count, module.operand_count, module.value_count);
        goto cleanup;
    }
    {
        OirModuleFunctionSignature signature;
        OirModuleType return_type;
        uint32_t type_index;
        int found_return_type = 0;
        if (oir_module_get_function_signature(&module,0u,&signature)!=OIR_STATUS_OK ||
            signature.return_type_id==0u)
            goto cleanup;
        for(type_index=0u;type_index<module.type_count;type_index++) {
            if(oir_module_get_type(&module,type_index,&return_type)!=OIR_STATUS_OK)
                goto cleanup;
            if(return_type.id==signature.return_type_id) {
                found_return_type=1;
                break;
            }
        }
        if(!found_return_type ||
           return_type.kind!=OIR_MODULE_TYPE_INTEGER ||
           (return_type.flags&OIR_MODULE_TYPE_FLAG_HARD)==0u)
            goto cleanup;
    }
    failed_at = "OIR instruction shape";
    {
        uint32_t constant_index=0u, cast_index=0u, return_index=0u;
        uint32_t add_index=0u, mul_index=0u, sub_index=0u;
        uint32_t div_index=0u;
        uint32_t compare_index=0u, compare2_index=0u, branch_index=0u;
        uint32_t i, cast_count=0u, branch_count=0u, return_count=0u;
        OirModuleInstruction instruction;
        for(i=0u;i<module.instruction_count;i++) {
            if(oir_module_get_instruction(&module,i,&instruction)!=OIR_STATUS_OK)
                goto cleanup;
            if(instruction.opcode_id==OIR_OP_CAST) ++cast_count;
            if(instruction.opcode_id==OIR_OP_COND_BRANCH) ++branch_count;
            if(instruction.opcode_id==OIR_OP_RETURN) {
                ++return_count;
                return_index=i;
            }
        }
        if(!module_find_opcode(&module,OIR_OP_CONST_INT,0u,&constant_index) ||
           !module_find_opcode(&module,OIR_OP_RETURN,0u,&return_index))
            goto cleanup;
        if(arithmetic==0 || arithmetic==2) {
            if(!module_find_opcode(&module,OIR_OP_CAST,0u,&cast_index) ||
               !(constant_index<cast_index && cast_index<return_index) ||
               cast_count<1u) goto cleanup;
        } else if(arithmetic==1) {
            if(!module_find_opcode(&module,OIR_OP_MUL,0u,&mul_index) ||
               !module_find_opcode(&module,OIR_OP_ADD,mul_index+1u,&add_index) ||
               !(mul_index<add_index && add_index<return_index)) goto cleanup;
        } else if(arithmetic==3 || arithmetic==4) {
            if(!module_find_opcode(&module,OIR_OP_ADD,0u,&add_index) ||
               !(add_index<return_index) || cast_count<2u) goto cleanup;
            if(arithmetic==4 &&
               (!module_find_opcode(&module,OIR_OP_MUL,add_index+1u,&mul_index) ||
                !module_find_opcode(&module,OIR_OP_SUB,mul_index+1u,&sub_index) ||
                !(add_index<mul_index && mul_index<sub_index &&
                  sub_index<return_index) || cast_count<5u)) goto cleanup;
        } else if(arithmetic==5) {
            OirModuleFunction function;
            if(module.block_count!=3u ||
               !module_find_opcode(&module,OIR_OP_CMP_LT,0u,&compare_index) ||
               !module_find_opcode(&module,OIR_OP_COND_BRANCH,compare_index+1u,&branch_index) ||
               oir_module_get_function(&module,0u,&function)!=OIR_STATUS_OK ||
               function.function_type_id!=4u || branch_count!=1u ||
               return_count!=2u || cast_count<3u) goto cleanup;
        } else if(arithmetic==6) {
            if(module.block_count!=5u ||
               !module_find_opcode(&module,OIR_OP_CMP_LT,0u,&compare_index) ||
               !module_find_opcode(&module,OIR_OP_CMP_GT,compare_index+1u,&compare2_index) ||
               branch_count!=2u || return_count!=3u || cast_count<5u)
                goto cleanup;
        } else if (arithmetic == 12) {
            if (module.block_count != 1u ||
                module.runtime_check_obligation_count != 0u ||
                !module_find_opcode(&module, OIR_OP_CAST, 0u, &cast_index) ||
                !module_find_opcode(&module, OIR_OP_ADD, 0u, &add_index) ||
                !module_find_opcode(&module, OIR_OP_SUB, 0u, &sub_index) ||
                !module_find_opcode(&module, OIR_OP_MUL, 0u, &mul_index) ||
                !module_find_opcode(&module, OIR_OP_DIV, 0u, &div_index) ||
                cast_count < 3u || branch_count != 0u)
                goto cleanup;
        } else if (arithmetic == 11) {
            if (module.block_count != 1u ||
                module.runtime_check_obligation_count != 0u ||
                !module_find_opcode(&module, OIR_OP_CAST, 0u, &cast_index) ||
                cast_count < 2u || branch_count != 0u)
                goto cleanup;
        } else if (arithmetic == 14) {
            OirModuleBlockParameter parameter;
            OirModuleEdgeArgument edge0, edge1;
            OirModuleInstruction ret_instruction;
            OirModuleOperand ret_operand;
            if (module.block_count != 4u ||
                module.block_parameter_count != 1u ||
                module.parameter_type_count != 0u ||
                module.edge_argument_count != 2u ||
                branch_count != 1u || return_count != 1u ||
                oir_module_get_block_parameter(&module, 0u, &parameter) != OIR_STATUS_OK ||
                parameter.block_id != 4u || parameter.parameter_index != 0u ||
                parameter.value_id == 0u ||
                oir_module_get_edge_argument(&module, 0u, &edge0) != OIR_STATUS_OK ||
                oir_module_get_edge_argument(&module, 1u, &edge1) != OIR_STATUS_OK ||
                edge0.terminator_instruction_id >= edge1.terminator_instruction_id ||
                edge0.successor_index != 0u || edge1.successor_index != 0u ||
                edge0.argument_index != 0u || edge1.argument_index != 0u ||
                edge0.value_id == edge1.value_id ||
                oir_module_get_instruction(&module, return_index,
                    &ret_instruction) != OIR_STATUS_OK ||
                oir_module_get_operand(&module, ret_instruction.first_operand,
                    &ret_operand) != OIR_STATUS_OK ||
                ret_operand.kind != OIR_OPERAND_VALUE ||
                ret_operand.reference_id != parameter.value_id)
                goto cleanup;
        } else if (arithmetic == 15) {
            OirModuleBlockParameter parameter;
            OirModuleEdgeArgument edge0, edge1;
            OirModuleInstruction ret_instruction;
            OirModuleOperand ret_operand;
            if (module.block_count != 4u ||
                module.block_parameter_count != 1u ||
                module.parameter_type_count != 0u ||
                module.edge_argument_count != 2u ||
                oir_module_get_block_parameter(&module, 0u, &parameter) != OIR_STATUS_OK ||
                parameter.block_id != 4u || parameter.parameter_index != 0u ||
                oir_module_get_edge_argument(&module, 0u, &edge0) != OIR_STATUS_OK ||
                oir_module_get_edge_argument(&module, 1u, &edge1) != OIR_STATUS_OK ||
                edge0.argument_index != 0u || edge1.argument_index != 0u ||
                edge0.value_id == edge1.value_id ||
                oir_module_get_instruction(&module, return_index,
                    &ret_instruction) != OIR_STATUS_OK ||
                oir_module_get_operand(&module, ret_instruction.first_operand,
                    &ret_operand) != OIR_STATUS_OK ||
                ret_operand.kind != OIR_OPERAND_VALUE ||
                ret_operand.reference_id == parameter.value_id)
                goto cleanup;
        } else if (arithmetic == 13) {
            uint32_t add_count = 0u;
            if (module.block_count != 3u || module.block_parameter_count != 0u ||
                branch_count != 1u || return_count != 2u)
                goto cleanup;
            for (i = 0u; i < module.instruction_count; ++i) {
                if (oir_module_get_instruction(&module, i, &instruction) != OIR_STATUS_OK)
                    goto cleanup;
                if (instruction.opcode_id == OIR_OP_ADD) ++add_count;
            }
            if (add_count < 3u) goto cleanup;
        } else if (arithmetic == 10) {
            uint32_t check_index=0u, guard_branch_index=0u, trap_index=0u;
            if (module.runtime_check_obligation_count != 1u ||
                !module_find_opcode(&module,OIR_OP_CHECK,0u,&check_index) ||
                !module_find_opcode(&module,OIR_OP_COND_BRANCH,check_index+1u,&guard_branch_index) ||
                !module_find_opcode(&module,OIR_OP_TRAP,guard_branch_index+1u,&trap_index) ||
                !module_find_opcode(&module,OIR_OP_CAST,trap_index+1u,&cast_index) ||
                !(check_index < guard_branch_index && guard_branch_index < trap_index &&
                  trap_index < cast_index && cast_index < return_index) ||
                branch_count != 1u || cast_count < 2u)
                goto cleanup;
        } else {
            uint16_t bit_opcode=arithmetic==7 ? OIR_OP_BIT_AND :
                (arithmetic==8 ? OIR_OP_BIT_SHL : OIR_OP_BIT_SHR);
            uint32_t bit_index=0u;
            if(!module_find_opcode(&module,bit_opcode,0u,&bit_index) ||
               !(bit_index<return_index) || cast_count<2u)
                goto cleanup;
        }
    }
    failed_at = "OIR stage/Verifier integration";
    if (!test_lowering_stage_module(stage_module,verifier_module,
            semantic_artifact, semantic_length,
            module.type_count, module.block_count,
            artifact.has_conversions ? artifact.conversions.record_count : 0u,
            artifact.has_runtime_checks ? artifact.runtime_checks.record_count : 0u,
            arithmetic == 11)) {
        fprintf(stderr, "if fixture: direct lowerer passed but stage DLL invocation failed\\n");
        goto cleanup;
    }
    ok = 1;

cleanup:
    if (!ok && (arithmetic == 8 || arithmetic == 12))
        fprintf(stderr, "fixture=%d failed at %s\\n", arithmetic, failed_at);
    if (semantic_initialized) semantic_destroy(&semantic);
    if (parser) parser_destroy(parser);
    return ok;
}

int main(int argc, char** argv) {
    OccLoadedStageModule stage_module;
    OccLoadedStageModule verifier_module;
    char loader_error[512];
    memset(&stage_module, 0, sizeof(stage_module));
    memset(&verifier_module, 0, sizeof(verifier_module));
    if (argc != 3) return 2;
    if (occ_module_loader_open(&stage_module, argv[1], loader_error,
            sizeof(loader_error)) != OCC_MODULE_LOADER_OK) {
        fprintf(stderr, "Could not load OIR lowering stage: %s\\n", loader_error);
        return 1;
    }
    if (occ_module_loader_open(&verifier_module,argv[2],loader_error,
            sizeof(loader_error))!=OCC_MODULE_LOADER_OK) {
        fprintf(stderr,"Could not load OIR verifier stage: %s\\n",loader_error);
        occ_module_loader_close(&stage_module);
        return 1;
    }
    uint8_t fields[256], ast_payload[1024], types_payload[128], annotations_payload[64];
    uint8_t module_bytes[1024], strings[] = {'m','a','i','n','i','3','2'};
    uint8_t type_name[] = {'i','3','2'};
    uint8_t tmp[8];
    OirAstNodeRecord nodes[5];
    OirAstTlvWriter writer;
    size_t fields_used=0u, ast_length=0u, types_length=0u, annotations_length=0u, module_length=0u;
    OirSemanticType semantic_type;
    OirSemanticAnnotation annotations[2];
    OirSemanticAstArtifactView artifact;
    OirLoweringWorkspace workspace;
    OirModuleType module_types[2];
    OirModuleFunction functions[1];
    OirModuleBlock blocks[1];
    OirModuleValue values[1];
    OirModuleInstruction instructions[2];
    OirModuleOperand operands[2];
    uint8_t module_strings[16];
    OirModuleView module;
    OirSemanticTypesView types_view;
    OirSemanticAnnotationsView annotations_view;

    memset(nodes,0,sizeof(nodes));
    nodes[0].node_id=1u; nodes[0].node_kind_id=1u;
    nodes[1].node_id=2u; nodes[1].node_kind_id=4u;
    nodes[2].node_id=3u; nodes[2].node_kind_id=2u;
    nodes[3].node_id=4u; nodes[3].node_kind_id=26u;
    nodes[4].node_id=5u; nodes[4].node_kind_id=13u;

    nodes[0].field_data_offset=(uint32_t)fields_used;
    oir_ast_tlv_writer_init(&writer,fields+fields_used,sizeof(fields)-fields_used);
    put32(tmp,2u); write_field(&writer,1u,OIR_AST_VALUE_NODE_REF,tmp,4u);
    nodes[0].field_data_length=(uint32_t)writer.used; fields_used+=writer.used;

    nodes[1].field_data_offset=(uint32_t)fields_used;
    oir_ast_tlv_writer_init(&writer,fields+fields_used,sizeof(fields)-fields_used);
    put32(tmp,0u); put32(tmp+4,4u); write_field(&writer,1u,OIR_AST_VALUE_STRING_REF,tmp,8u);
    put32(tmp,4u); put32(tmp+4,3u); write_field(&writer,2u,OIR_AST_VALUE_STRING_REF,tmp,8u);
    tmp[0]=0u; write_field(&writer,3u,OIR_AST_VALUE_BOOL,tmp,1u);
    tmp[0]=0u; write_field(&writer,4u,OIR_AST_VALUE_BOOL,tmp,1u);
    tmp[0]=0u; write_field(&writer,5u,OIR_AST_VALUE_BOOL,tmp,1u);
    put32(tmp,0u); write_field(&writer,6u,OIR_AST_VALUE_NODE_REF,tmp,4u);
    put32(tmp,3u); write_field(&writer,7u,OIR_AST_VALUE_NODE_REF,tmp,4u);
    nodes[1].field_data_length=(uint32_t)writer.used; fields_used+=writer.used;

    nodes[2].field_data_offset=(uint32_t)fields_used;
    oir_ast_tlv_writer_init(&writer,fields+fields_used,sizeof(fields)-fields_used);
    put32(tmp,4u); write_field(&writer,1u,OIR_AST_VALUE_NODE_REF,tmp,4u);
    nodes[2].field_data_length=(uint32_t)writer.used; fields_used+=writer.used;

    nodes[3].field_data_offset=(uint32_t)fields_used;
    oir_ast_tlv_writer_init(&writer,fields+fields_used,sizeof(fields)-fields_used);
    put16(tmp,9u); write_field(&writer,1u,OIR_AST_VALUE_TOKEN_ID,tmp,2u);
    put32(tmp,5u); write_field(&writer,2u,OIR_AST_VALUE_NODE_REF,tmp,4u);
    nodes[3].field_data_length=(uint32_t)writer.used; fields_used+=writer.used;

    nodes[4].field_data_offset=(uint32_t)fields_used;
    oir_ast_tlv_writer_init(&writer,fields+fields_used,sizeof(fields)-fields_used);
    put16(tmp,4u); write_field(&writer,1u,OIR_AST_VALUE_TOKEN_ID,tmp,2u);
    put32(tmp,0u); write_field(&writer,2u,OIR_AST_VALUE_U32,tmp,4u);
    put64(tmp,42u); write_field(&writer,3u,OIR_AST_VALUE_I64,tmp,8u);
    nodes[4].field_data_length=(uint32_t)writer.used; fields_used+=writer.used;

    assert(oir_ast_node_table_write(ast_payload,sizeof(ast_payload),nodes,5u,1u,
        fields,(uint32_t)fields_used,strings,sizeof(strings),&ast_length)==OIR_STATUS_OK);

    memset(&semantic_type,0,sizeof(semantic_type));
    semantic_type.type_id=1u; semantic_type.kind=OIR_SEMANTIC_TYPE_PRIMITIVE;
    semantic_type.name_offset=0u; semantic_type.name_length=3u;
    assert(oir_semantic_types_write(types_payload,sizeof(types_payload),&semantic_type,1u,
        type_name,sizeof(type_name),&types_length)==OIR_STATUS_OK);
    assert(oir_semantic_types_open(types_payload,types_length,&types_view)==OIR_STATUS_OK);

    memset(annotations,0,sizeof(annotations));
    annotations[0].node_id=2u; annotations[0].scope_id=1u;
    annotations[0].resolved_type_id=1u;
    annotations[0].value_category=OIR_SEMANTIC_VALUE_FUNCTION_DESIGNATOR;
    annotations[1].node_id=5u; annotations[1].scope_id=1u;
    annotations[1].resolved_type_id=1u;
    annotations[1].value_category=OIR_SEMANTIC_VALUE_RVALUE;
    assert(oir_semantic_annotations_write(annotations_payload,sizeof(annotations_payload),
        annotations,2u,&annotations_length)==OIR_STATUS_OK);
    assert(oir_semantic_annotations_open(annotations_payload,annotations_length,
        &annotations_view)==OIR_STATUS_OK);

    memset(&artifact,0,sizeof(artifact));
    assert(oir_ast_node_table_open(ast_payload,ast_length,&artifact.ast)==OIR_STATUS_OK);
    artifact.types=types_view; artifact.annotations=annotations_view;

    memset(&workspace,0,sizeof(workspace));
    workspace.types=module_types; workspace.type_capacity=2u;
    workspace.functions=functions; workspace.function_capacity=1u;
    workspace.blocks=blocks; workspace.block_capacity=1u;
    workspace.values=values; workspace.value_capacity=1u;
    workspace.instructions=instructions; workspace.instruction_capacity=2u;
    workspace.operands=operands; workspace.operand_capacity=2u;
    workspace.strings=module_strings; workspace.string_capacity=sizeof(module_strings);

    assert(oir_lower_semantic_ast_literal_return(&artifact,&workspace,module_bytes,
        sizeof(module_bytes),&module_length)==OIR_STATUS_OK);
    assert(oir_module_open(module_bytes,module_length,&module)==OIR_STATUS_OK);
    assert(module.type_count==2u && module.function_count==1u);
    assert(module.block_count==1u && module.value_count==1u);
    assert(module.instruction_count==2u && module.operand_count==2u);
    {
        OirModuleOperand immediate;
        OirModuleInstruction constant;
        assert(oir_module_get_instruction(&module,0u,&constant)==OIR_STATUS_OK);
        assert(constant.opcode_id==OIR_OP_CONST_INT);
        assert(oir_module_get_operand(&module,0u,&immediate)==OIR_STATUS_OK);
        assert(immediate.kind==OIR_OPERAND_INTEGER_IMMEDIATE && immediate.immediate==42u);
    }
    {
        OirModuleFunction fn;
        assert(oir_module_get_function(&module,0u,&fn)==OIR_STATUS_OK);
        assert(fn.name_length==4u && memcmp(module.strings+fn.name_offset,"main",4u)==0);
    }
    {
        static const uint8_t literal_source[] = "f:main() !i32 { ret 42; }";
        static const uint8_t arithmetic_source[] = "f:main() !i32 { ret 10 + 20 * 3; }";
        static const uint8_t local_source[] = "f:main() !i32 { v:x!i32 = 42; ret x; }";
        static const uint8_t assignment_source[] =
            "f:main() !i32 { v:x!i32 = 40; x = x + 2; ret x; }";
        static const uint8_t multi_assignment_source[] =
            "f:main() !i32 { v:x!i32 = 5; v:y!i32 = 2; "
            "x = x + 1; y = x * 2; x = y - 3; ret x; }";
        static const uint8_t if_else_source[] =
            "f:main() !i32 { v:x!i32 = 42; "
            "if (x < 50) { ret x; } els { ret 0; } }";
        static const uint8_t if_elsif_else_source[] =
            "f:main() !i32 { v:x!i32 = 42; "
            "if (x < 0) { ret 0; } elsif (x > 50) { ret 1; } els { ret x; } }";
        static const uint8_t multi_statement_if_source[] =
            "f:main() !i32 { v:x!i32 = 42; "
            "if (x < 50) { v:y!i32 = x + 1; y = y + 1; ret y; } "
            "els { v:z!i32 = 0; z = z + 2; ret z; } }";
        static const uint8_t if_join_source[] =
            "f:main() !i32 { v:x!i32 = 1; "
            "if (x < 10) { x = x + 1; } els { x = x + 2; } ret x; }";
        static const uint8_t if_partial_join_source[] =
            "f:main() !i32 { v:x!i32 = 1; v:y!i32 = 2; "
            "if (x < 10) { y = y + 1; } els { y = y + 2; } "
            "ret x + y; }";
        static const uint8_t bitwise_source[] = "f:main() !i32 { v:a!i32 = 5; v:b!i32 = 3; ret a & b; }";
        static const uint8_t bit_shift_source[] = "f:main() !i32 { v:a!i32 = 5; v:b!i32 = 3; ret a <<< b; }";
        static const uint8_t bit_shift_right_source[] = "f:main() !i32 { v:a!i32 = 5; v:b!i32 = 3; ret a >>> b; }";
        static const uint8_t scalar_runtime_check_source[] =
            "f:main() !i32 { v:index = 300; "
            "v:letter!char = cast(index, char); ret 0; }";
        static const uint8_t float_family_source[] =
            "f:main() !i32 { v:binary = cast(1, f32); "
            "v:decimal = cast(2, d32); ret 0; }";
        static const uint8_t scalar_constant_source[] =
            "f:main() !i32 { v:letter = cast(65, char); "
            "v:ascii = cast(cast(65, rune), char); "
            "v:unicode = cast(cast(65, char), rune); "
            "v:add = cast(64 + 1, char); v:sub = cast(66 - 1, char); "
            "v:mul = cast(13 * 5, char); v:div = cast(130 / 2, char); "
            "ret 0; }";
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, literal_source, sizeof(literal_source)-1u, 0));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, arithmetic_source, sizeof(arithmetic_source)-1u, 1));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, local_source, sizeof(local_source)-1u, 2));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, assignment_source, sizeof(assignment_source)-1u, 3));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, multi_assignment_source, sizeof(multi_assignment_source)-1u, 4));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, if_else_source, sizeof(if_else_source)-1u, 5));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, if_elsif_else_source, sizeof(if_elsif_else_source)-1u, 6));
    assert(test_real_frontend_to_module(&stage_module, &verifier_module,
        multi_statement_if_source, sizeof(multi_statement_if_source)-1u, 13));
    assert(test_real_frontend_to_module(&stage_module, &verifier_module,
        if_join_source, sizeof(if_join_source)-1u, 14));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module,
            if_partial_join_source, sizeof(if_partial_join_source)-1u, 15));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, bitwise_source, sizeof(bitwise_source)-1u, 7));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, bit_shift_source, sizeof(bit_shift_source)-1u, 8));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module, bit_shift_right_source, sizeof(bit_shift_right_source)-1u, 9));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module,
            scalar_runtime_check_source, sizeof(scalar_runtime_check_source)-1u, 10));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module,
            float_family_source, sizeof(float_family_source)-1u, 11));
        assert(test_real_frontend_to_module(&stage_module, &verifier_module,
            scalar_constant_source, sizeof(scalar_constant_source)-1u, 12));
    }
    assert(conversion_mutation8_tested);
    assert(test_lowering_stage_rejects_bad_input(&stage_module));
    occ_module_loader_close(&verifier_module);
    occ_module_loader_close(&stage_module);
    return 0;
}
