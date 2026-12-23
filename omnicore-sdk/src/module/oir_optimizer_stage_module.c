#include "occ_module_api.h"
#include "occ_stage_registry.h"
#include "oir_optimizer_config.h"
#include "oir_target_profile_artifact.h"
#include "target_profile.h"
#include "target_profile_parser.h"
#include "oir_optimizer_scalar.h"
#include "oir_optimizer_sccp.h"
#include "oir_optimizer_licm.h"
#include "oir_optimizer_strength_reduction.h"
#include "oir_optimizer_loop_unroll.h"
#include "oir_optimizer_schedule.h"
#include "oir_module.h"
#include "oir_source_map.h"
#include "oir_conversion_map.h"

#include <stdlib.h>
#include <string.h>

enum {
    OCC_OPTIMIZER_DIAG_UNSUPPORTED_PASS = 9701u,
    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE = 9702u
};



/* Keep the large evidence pools off the DLL call stack. The returned device
 * record is a compact immutable copy used by Pass 13 after this validation. */
static int optimizer_validate_resolved_profile(
    const OirTargetProfileArtifactView* view,
    OccTargetDevice* out_cpu_device,
    uint16_t* out_cpu_schema_minor,
    int* out_cpu_schedule_valid,
    char* error,
    size_t error_size) {
    OccTargetProfile* family_profile;
    OccTargetProfile* cpu_profile;
    int valid = 0;
    if (!view || !out_cpu_device || !out_cpu_schema_minor ||
        !out_cpu_schedule_valid || !view->is_resolved ||
        view->compatibility_validated != 1u ||
        view->compatibility_version != 1u) return 0;
    family_profile = (OccTargetProfile*)malloc(sizeof(*family_profile));
    cpu_profile = (OccTargetProfile*)malloc(sizeof(*cpu_profile));
    if (!family_profile || !cpu_profile) {
        free(family_profile);
        free(cpu_profile);
        return -1;
    }
    if (!occ_target_profile_parse_text(view->family_text,
            view->family_text_length, family_profile, error, error_size) ||
        !occ_target_profile_parse_text(view->cpu_text,
            view->cpu_text_length, cpu_profile, error, error_size) ||
        family_profile->profile_kind != OCC_TARGET_PROFILE_FAMILY ||
        cpu_profile->profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        occ_target_profile_validate_compatibility(family_profile,
            cpu_profile, error, error_size) != OCC_TARGET_PROFILE_OK) {
        valid = 0;
    } else {
        *out_cpu_device = cpu_profile->devices[0];
        *out_cpu_schema_minor = cpu_profile->schema_minor;
        *out_cpu_schedule_valid =
            oir_optimizer_schedule_validate_cpu_profile(&cpu_profile->devices[0]);
        valid = 1;
    }
    free(family_profile);
    free(cpu_profile);
    return valid;
}

static int optimizer_source_entity_compare(const void* left, const void* right) {
    const OirSourceMapEntity* a = (const OirSourceMapEntity*)left;
    const OirSourceMapEntity* b = (const OirSourceMapEntity*)right;
    if (a->entity_kind != b->entity_kind)
        return a->entity_kind < b->entity_kind ? -1 : 1;
    if (a->entity_id != b->entity_id)
        return a->entity_id < b->entity_id ? -1 : 1;
    return 0;
}

/* Strength reduction creates three instructions. Rebuild SOURCE_MAP with
 * synthetic provenance inherited from the replaced multiplication. */
static OirStatus optimizer_strength_remap_source_map(
    const uint8_t* input, size_t input_length,
    const uint32_t* old_to_new, uint32_t id_map_count,
    const uint32_t generated_ids[3], uint32_t replaced_instruction_id,
    uint8_t** out_payload, size_t* out_length) {
    OirSourceMapView view;
    OirSourceMapSource* sources = NULL;
    OirSourceMapSpan* spans = NULL;
    OirSourceMapEntity* entities = NULL;
    OirSourceMapEntity origin;
    uint32_t i, origin_count = 0u;
    size_t capacity;
    OirStatus status = OIR_STATUS_INVALID_SECTION;
    if (out_payload) *out_payload = NULL;
    if (out_length) *out_length = 0u;
    if (!input || !old_to_new || !generated_ids || !out_payload || !out_length ||
        replaced_instruction_id == 0u ||
        replaced_instruction_id > id_map_count)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (oir_source_map_open(input, input_length, &view) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (view.entity_count > OIR_SOURCE_MAP_COUNT_MAX - 3u ||
        view.source_count > OIR_SOURCE_MAP_COUNT_MAX ||
        view.span_count > OIR_SOURCE_MAP_COUNT_MAX)
        return OIR_STATUS_OVERFLOW;
    sources = (OirSourceMapSource*)calloc(view.source_count ? view.source_count : 1u,
        sizeof(*sources));
    spans = (OirSourceMapSpan*)calloc(view.span_count ? view.span_count : 1u,
        sizeof(*spans));
    entities = (OirSourceMapEntity*)calloc((size_t)view.entity_count + 3u,
        sizeof(*entities));
    if (!sources || !spans || !entities) {
        status = OIR_STATUS_OUT_OF_MEMORY; goto cleanup;
    }
    for (i = 0u; i < view.source_count; ++i) {
        status = oir_source_map_get_source(&view, i, &sources[i]);
        if (status != OIR_STATUS_OK) goto cleanup;
    }
    for (i = 0u; i < view.span_count; ++i) {
        status = oir_source_map_get_span(&view, i, &spans[i]);
        if (status != OIR_STATUS_OK) goto cleanup;
    }
    memset(&origin, 0, sizeof(origin));
    for (i = 0u; i < view.entity_count; ++i) {
        status = oir_source_map_get_entity(&view, i, &entities[i]);
        if (status != OIR_STATUS_OK) goto cleanup;
        if (entities[i].entity_kind == OIR_SOURCE_MAP_ENTITY_INSTRUCTION &&
            entities[i].entity_id == replaced_instruction_id) {
            origin = entities[i];
            ++origin_count;
        }
        if (entities[i].entity_kind == OIR_SOURCE_MAP_ENTITY_INSTRUCTION) {
            if (entities[i].entity_id == 0u ||
                entities[i].entity_id > id_map_count ||
                old_to_new[entities[i].entity_id - 1u] == 0u) {
                status = OIR_STATUS_INVALID_SECTION; goto cleanup;
            }
            entities[i].entity_id = old_to_new[entities[i].entity_id - 1u];
        }
    }
    if (origin_count != 1u) { status = OIR_STATUS_INVALID_SECTION; goto cleanup; }
    for (i = 0u; i < 3u; ++i) {
        OirSourceMapEntity* entity = &entities[view.entity_count + i];
        if (generated_ids[i] == 0u) { status = OIR_STATUS_INVALID_SECTION; goto cleanup; }
        entity->entity_kind = OIR_SOURCE_MAP_ENTITY_INSTRUCTION;
        entity->flags = OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC;
        entity->entity_id = generated_ids[i];
        entity->source_id = origin.source_id;
        entity->ast_node_id = origin.ast_node_id;
    }
    qsort(entities, (size_t)view.entity_count + 3u,
        sizeof(*entities), optimizer_source_entity_compare);
    for (i = 1u; i < view.entity_count + 3u; ++i) {
        if (entities[i - 1u].entity_kind == entities[i].entity_kind &&
            entities[i - 1u].entity_id == entities[i].entity_id) {
            status = OIR_STATUS_INVALID_SECTION; goto cleanup;
        }
    }
    if (view.source_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE) /
            OIR_SOURCE_MAP_SOURCE_RECORD_SIZE ||
        view.span_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE -
            (size_t)view.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE) /
            OIR_SOURCE_MAP_SPAN_RECORD_SIZE) {
        status = OIR_STATUS_OVERFLOW; goto cleanup;
    }
    capacity = OIR_SOURCE_MAP_HEADER_SIZE +
        (size_t)view.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        (size_t)view.span_count * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    if ((size_t)view.entity_count + 3u >
        (SIZE_MAX - capacity) / OIR_SOURCE_MAP_ENTITY_RECORD_SIZE) {
        status = OIR_STATUS_OVERFLOW; goto cleanup;
    }
    capacity += ((size_t)view.entity_count + 3u) *
        OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    *out_payload = (uint8_t*)malloc(capacity);
    if (!*out_payload) { status = OIR_STATUS_OUT_OF_MEMORY; goto cleanup; }
    status = oir_source_map_write(*out_payload, capacity,
        sources, view.source_count, spans, view.span_count,
        entities, view.entity_count + 3u, out_length);
    if (status != OIR_STATUS_OK) {
        free(*out_payload); *out_payload = NULL; *out_length = 0u;
    }
cleanup:
    free(sources); free(spans); free(entities);
    return status;
}


/* Clone SOURCE_MAP entities for every unrolled instruction while preserving
 * original instruction entities at their final-iteration IDs. */
static OirStatus optimizer_unroll_remap_source_map(
    const uint8_t* input, size_t input_length,
    const uint32_t* old_to_new, uint32_t id_map_count,
    const uint32_t* clone_ids, const uint32_t* clone_origins,
    uint32_t clone_count, uint8_t** out_payload, size_t* out_length) {
    OirSourceMapView view;
    OirSourceMapSource* sources = NULL;
    OirSourceMapSpan* spans = NULL;
    OirSourceMapEntity* entities = NULL;
    uint32_t i, j;
    size_t capacity;
    OirStatus status = OIR_STATUS_INVALID_SECTION;
    if (out_payload) *out_payload = NULL;
    if (out_length) *out_length = 0u;
    if (!input || !old_to_new || (!clone_ids && clone_count != 0u) ||
        (!clone_origins && clone_count != 0u) || !out_payload || !out_length)
        return OIR_STATUS_INVALID_ARGUMENT;
    if (oir_source_map_open(input, input_length, &view) != OIR_STATUS_OK)
        return OIR_STATUS_INVALID_SECTION;
    if (clone_count > OIR_SOURCE_MAP_COUNT_MAX ||
        view.entity_count > OIR_SOURCE_MAP_COUNT_MAX - clone_count ||
        (clone_count != 0u &&
         view.entity_count > UINT32_C(16777216) / clone_count))
        return OIR_STATUS_OVERFLOW;
    sources = (OirSourceMapSource*)calloc(view.source_count ? view.source_count : 1u,
        sizeof(*sources));
    spans = (OirSourceMapSpan*)calloc(view.span_count ? view.span_count : 1u,
        sizeof(*spans));
    entities = (OirSourceMapEntity*)calloc(
        ((size_t)view.entity_count + clone_count) ?
            (size_t)view.entity_count + clone_count : 1u,
        sizeof(*entities));
    if (!sources || !spans || !entities) {
        status = OIR_STATUS_OUT_OF_MEMORY; goto cleanup;
    }
    for (i = 0u; i < view.source_count; ++i) {
        status = oir_source_map_get_source(&view, i, &sources[i]);
        if (status != OIR_STATUS_OK) goto cleanup;
    }
    for (i = 0u; i < view.span_count; ++i) {
        status = oir_source_map_get_span(&view, i, &spans[i]);
        if (status != OIR_STATUS_OK) goto cleanup;
    }
    for (i = 0u; i < view.entity_count; ++i) {
        status = oir_source_map_get_entity(&view, i, &entities[i]);
        if (status != OIR_STATUS_OK) goto cleanup;
        if (entities[i].entity_kind == OIR_SOURCE_MAP_ENTITY_INSTRUCTION) {
            if (entities[i].entity_id == 0u ||
                entities[i].entity_id > id_map_count ||
                old_to_new[entities[i].entity_id - 1u] == 0u) {
                status = OIR_STATUS_INVALID_SECTION; goto cleanup;
            }
            entities[i].entity_id = old_to_new[entities[i].entity_id - 1u];
        }
    }
    for (i = 0u; i < clone_count; ++i) {
        OirSourceMapEntity origin;
        uint32_t matches = 0u;
        memset(&origin, 0, sizeof(origin));
        if (clone_ids[i] == 0u || clone_origins[i] == 0u ||
            clone_origins[i] > id_map_count) {
            status = OIR_STATUS_INVALID_SECTION; goto cleanup;
        }
        for (j = 0u; j < view.entity_count; ++j) {
            OirSourceMapEntity original;
            if (oir_source_map_get_entity(&view, j, &original) != OIR_STATUS_OK) {
                status = OIR_STATUS_INVALID_SECTION; goto cleanup;
            }
            if (original.entity_kind == OIR_SOURCE_MAP_ENTITY_INSTRUCTION &&
                original.entity_id == clone_origins[i]) {
                origin = original;
                ++matches;
            }
        }
        if (matches != 1u) { status = OIR_STATUS_INVALID_SECTION; goto cleanup; }
        entities[view.entity_count + i].entity_kind =
            OIR_SOURCE_MAP_ENTITY_INSTRUCTION;
        entities[view.entity_count + i].flags =
            OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC;
        entities[view.entity_count + i].entity_id = clone_ids[i];
        entities[view.entity_count + i].source_id = origin.source_id;
        entities[view.entity_count + i].ast_node_id = origin.ast_node_id;
    }
    qsort(entities, (size_t)view.entity_count + clone_count,
        sizeof(*entities), optimizer_source_entity_compare);
    for (i = 1u; i < view.entity_count + clone_count; ++i) {
        if (entities[i - 1u].entity_kind == entities[i].entity_kind &&
            entities[i - 1u].entity_id == entities[i].entity_id) {
            status = OIR_STATUS_INVALID_SECTION; goto cleanup;
        }
    }
    if (view.source_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE) /
            OIR_SOURCE_MAP_SOURCE_RECORD_SIZE ||
        view.span_count > (SIZE_MAX - OIR_SOURCE_MAP_HEADER_SIZE -
            (size_t)view.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE) /
            OIR_SOURCE_MAP_SPAN_RECORD_SIZE) {
        status = OIR_STATUS_OVERFLOW; goto cleanup;
    }
    capacity = OIR_SOURCE_MAP_HEADER_SIZE +
        (size_t)view.source_count * OIR_SOURCE_MAP_SOURCE_RECORD_SIZE +
        (size_t)view.span_count * OIR_SOURCE_MAP_SPAN_RECORD_SIZE;
    if ((size_t)view.entity_count + clone_count >
        (SIZE_MAX - capacity) / OIR_SOURCE_MAP_ENTITY_RECORD_SIZE) {
        status = OIR_STATUS_OVERFLOW; goto cleanup;
    }
    capacity += ((size_t)view.entity_count + clone_count) *
        OIR_SOURCE_MAP_ENTITY_RECORD_SIZE;
    *out_payload = (uint8_t*)malloc(capacity ? capacity : 1u);
    if (!*out_payload) { status = OIR_STATUS_OUT_OF_MEMORY; goto cleanup; }
    status = oir_source_map_write(*out_payload, capacity,
        sources, view.source_count, spans, view.span_count,
        entities, view.entity_count + clone_count, out_length);
    if (status != OIR_STATUS_OK) {
        free(*out_payload); *out_payload = NULL; *out_length = 0u;
    }
cleanup:
    free(sources); free(spans); free(entities);
    return status;
}

static const OccStageModuleV1 g_oir_optimizer_module;

static uint32_t optimizer_fail(
    const OccModuleInvocationV1* invocation,
    OccModuleResultV1* result,
    uint32_t code,
    const char* message
) {
    OccModuleDiagnosticV1 diagnostic;
    size_t message_length = message ? strlen(message) : 0u;
    if (result) {
        result->bytes_written = 0u;
        result->required_output_capacity = 0u;
        result->output_validity = OIR_VALIDITY_NONE;
        result->failure_code = code;
        result->diagnostics_count = 0u;
    }
    if (!invocation || !result || !invocation->diagnostic_sink.report)
        return OCC_MODULE_STATUS_FAILED;
    memset(&diagnostic, 0, sizeof(diagnostic));
    diagnostic.struct_size = (uint32_t)sizeof(diagnostic);
    diagnostic.code = code;
    diagnostic.severity = OCC_DIAG_ERROR;
    diagnostic.message = message;
    diagnostic.message_length = (uint64_t)message_length;
    if (invocation->diagnostic_sink.report(
        invocation->diagnostic_sink.user_context, &diagnostic)) {
        result->diagnostics_count = 1u;
    }
    return OCC_MODULE_STATUS_FAILED;
}

static uint32_t OCC_MODULE_CALL optimizer_process(
    const OccModuleInvocationV1* invocation,
    OccModuleResultV1* result
) {
    const OccModuleArtifactInputV1* module_input = NULL;
    const OccModuleArtifactInputV1* config_input = NULL;
    const OccModuleArtifactInputV1* target_profile_input = NULL;
    int target_profile_resolved = 0;
    uint16_t target_profile_cpu_schema_minor = 0u;
    int target_profile_cpu_schedule_valid = 0;
    int target_profile_view_valid = 0;
    OccTargetDevice target_profile_cpu_device;
    OirTargetProfileArtifactView target_profile_view;
    OirArtifactView module_artifact;
    OirOptimizerConfigArtifactView config_artifact;
    OirArtifactHeader output_header;
    OirSectionInput* output_sections = NULL;
    uint8_t* optimized_payload = NULL;
    size_t optimized_payload_length = 0u;
    uint8_t* remapped_source_map = NULL;
    uint8_t* remapped_conversion_map = NULL;
    size_t remapped_source_map_length = 0u;
    size_t remapped_conversion_map_length = 0u;
    uint32_t* licm_instruction_id_map = NULL;
    uint32_t licm_instruction_id_map_count = 0u;
    uint32_t licm_moved_instruction_count = 0u;
    uint32_t schedule_reordered_block_count = 0u;
    uint32_t schedule_moved_instruction_count = 0u;
    uint32_t strength_generated_instruction_ids[3] = {0u, 0u, 0u};
    uint32_t strength_replaced_instruction_id = 0u;
    uint32_t* unroll_clone_instruction_ids = NULL;
    uint32_t* unroll_clone_origin_ids = NULL;
    uint32_t unroll_clone_count = 0u;
    uint32_t unroll_iteration_count = 0u;
    uint32_t folded_instruction_count = 0u;
    uint32_t sccp_rewritten_count = 0u;
    OirOptimizerSccpResult sccp_analysis;
    uint32_t i;
    size_t output_length = 0u;
    OirStatus write_status;
    uint32_t status;

    status = occ_module_validate_invocation_v1(
        &g_oir_optimizer_module.descriptor, invocation, result);
    if (status != OCC_MODULE_STATUS_OK) return status;

    result->diagnostics_count = 0u;
    result->bytes_written = 0u;
    result->required_output_capacity = 0u;
    result->output_validity = OIR_VALIDITY_NONE;
    result->failure_code = 0u;

    if ((invocation->input_count != 2u && invocation->input_count != 3u) || invocation->job_id == 0u)
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    memset(&module_artifact, 0, sizeof(module_artifact));
    memset(&target_profile_view, 0, sizeof(target_profile_view));
    memset(&target_profile_cpu_device, 0, sizeof(target_profile_cpu_device));
    memset(&sccp_analysis, 0, sizeof(sccp_analysis));

    for (i = 0u; i < invocation->input_count; ++i) {
        OirArtifactView view;
        const OccModuleArtifactInputV1* input = &invocation->inputs[i];
#if SIZE_MAX < UINT64_MAX
        if (input->length > (uint64_t)SIZE_MAX)
            return OCC_MODULE_STATUS_INVALID_INVOCATION;
#endif
        if (oir_artifact_open(input->bytes, (size_t)input->length, &view) !=
            OIR_STATUS_OK) {
            return OCC_MODULE_STATUS_INVALID_INVOCATION;
        }
        if (view.header.artifact_kind == OIR_KIND_MODULE) {
            if (module_input) return OCC_MODULE_STATUS_INVALID_INVOCATION;
            module_input = input;
            module_artifact = view;
        } else if (view.header.artifact_kind == OIR_KIND_OPTIMIZER_CONFIG) {
            if (config_input) return OCC_MODULE_STATUS_INVALID_INVOCATION;
            config_input = input;
        } else if (view.header.artifact_kind == OIR_KIND_TARGET_PROFILE) {
            OirTargetProfileArtifactView target_view;
            char target_error[256];
            if (target_profile_input ||
                oir_target_profile_artifact_open(input->bytes, (size_t)input->length,
                    OCC_STAGE_OCC_HOST, invocation->job_id, &target_view) !=
                    OIR_TARGET_PROFILE_ARTIFACT_OK)
                return OCC_MODULE_STATUS_INVALID_INVOCATION;
            if (target_view.is_resolved) {
                int resolved_status = optimizer_validate_resolved_profile(
                    &target_view, &target_profile_cpu_device,
                    &target_profile_cpu_schema_minor,
                    &target_profile_cpu_schedule_valid,
                    target_error, sizeof(target_error));
                if (resolved_status < 0) return OCC_MODULE_STATUS_OUT_OF_MEMORY;
                if (resolved_status == 0)
                    return OCC_MODULE_STATUS_INVALID_INVOCATION;
                target_profile_resolved = 1;
            } else {
                OccTargetProfile parsed_profile;
                if (!occ_target_profile_parse_text(target_view.text,
                        target_view.text_length, &parsed_profile,
                        target_error, sizeof(target_error)) ||
                    parsed_profile.profile_kind != OCC_TARGET_PROFILE_FAMILY ||
                    occ_target_profile_validate(&parsed_profile, target_error,
                        sizeof(target_error)) != OCC_TARGET_PROFILE_OK)
                    return OCC_MODULE_STATUS_INVALID_INVOCATION;
            }
            target_profile_view = target_view;
            target_profile_view_valid = 1;
            target_profile_input = input;
        } else {
            return OCC_MODULE_STATUS_INVALID_INVOCATION;
        }
    }
    if (!module_input || !config_input ||
        module_artifact.header.validity != OIR_VALIDITY_VALID ||
        !occ_stage_is_verified_oir_producer(
            module_artifact.header.producer_stage_id) ||
        module_artifact.header.payload_schema_major != 1u ||
        module_artifact.header.payload_schema_minor < 2u ||
        module_artifact.header.payload_schema_minor > 7u ||
        module_artifact.header.job_id != invocation->job_id) {
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    }

    status = (uint32_t)oir_optimizer_config_artifact_open(
        config_input->bytes, (size_t)config_input->length,
        OCC_STAGE_OCC_HOST, invocation->job_id, &config_artifact);
    if (status != (uint32_t)OIR_OPTIMIZER_CONFIG_OK)
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    if (config_artifact.config.optimization_level >= 4u &&
        (!target_profile_input || !target_profile_resolved ||
         target_profile_cpu_schema_minor != 2u ||
         !target_profile_cpu_schedule_valid))
        return OCC_MODULE_STATUS_INVALID_INVOCATION;
    if (config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING &&
        config_artifact.config.optimization_level < 4u) {
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_UNSUPPORTED_PASS,
            "Pass 13 requires optimization level O4");
    }
    if ((config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION ||
         config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION ||
         config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOOP_UNROLLING) &&
        config_artifact.config.optimization_level < 3u) {
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_UNSUPPORTED_PASS,
            "O3 loop passes require optimization level O3 or higher");
    }
    if ((config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION ||
         config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION ||
         config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION ||
         config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION) &&
        config_artifact.config.optimization_level < 2u) {
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_UNSUPPORTED_PASS,
            "local CSE requires optimization level O2 or higher");
    }

    if (invocation->output_capacity < module_input->length) {
        result->required_output_capacity = module_input->length;
        return OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER;
    }
    if (!invocation->output_buffer)
        return OCC_MODULE_STATUS_INVALID_INVOCATION;

    if (config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOOP_UNROLLING ||
        config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING) {
        OirSectionView payload_section = {0};
        uint32_t payload_sections = 0u;
        OirOptimizerPassStatus pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
        for (i = 0u; i < module_artifact.section_count; ++i) {
            OirSectionView section_view;
            if (oir_artifact_get_section(&module_artifact, i,
                &section_view) != OIR_STATUS_OK) {
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "optimizer could not inspect the verified OIR sections");
            }
            if (section_view.type == OIR_SECTION_PAYLOAD) {
                payload_section = section_view;
                payload_sections++;
            }
        }
        if (payload_sections != 1u) {
            return optimizer_fail(invocation, result,
                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                "verified OIR module does not contain exactly one payload");
        }

        if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_UNROLLING ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING) {
            uint32_t source_map_count = 0u, conversion_map_count = 0u;
            pass_status = OIR_OPTIMIZER_PASS_CHANGED;
            for (i = 0u; i < module_artifact.section_count; ++i) {
                OirSectionView section_view;
                if (oir_artifact_get_section(&module_artifact, i,
                        &section_view) != OIR_STATUS_OK)
                    return optimizer_fail(invocation, result,
                        OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                        "LICM could not inspect artifact sidecar sections");
                if (section_view.type == OIR_SECTION_PAYLOAD) continue;
                if (section_view.type == OIR_SECTION_SOURCE_MAP) {
                    if (++source_map_count > 1u) {
                        pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        break;
                    }
                } else if (section_view.type == OIR_SECTION_CONVERSION_MAP) {
                    if (++conversion_map_count > 1u) {
                        pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        break;
                    }
                } else {
                    /* Unknown sections may carry opaque OIR IDs. */
                    pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                    break;
                }
            }
        }

        /* DCE rewrites instruction/value IDs. Until section-specific remappers
           exist, retain a strict payload-only gate rather than copying opaque
           sidecars whose references could become stale. */
        if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION) {
            /* These passes may affect references represented outside the
               payload. Until section-specific remappers exist, do not rewrite
               an artifact carrying any external sidecar section. */
            pass_status = OIR_OPTIMIZER_PASS_CHANGED;
            for (i = 0u; i < module_artifact.section_count; ++i) {
                OirSectionView section_view;
                if (oir_artifact_get_section(&module_artifact, i,
                    &section_view) != OIR_STATUS_OK)
                    return optimizer_fail(invocation, result,
                        OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                        "optimizer could not inspect ID-reference sidecar sections");
                if (section_view.type != OIR_SECTION_PAYLOAD) {
                    pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                    break;
                }
            }
        }
#if SIZE_MAX < UINT64_MAX
        if (payload_section.length > (uint64_t)SIZE_MAX) {
            return optimizer_fail(invocation, result,
                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                "verified OIR payload exceeds host addressable memory");
        }
#endif
        if (config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER) {
            pass_status = oir_optimizer_fold_unsigned_integer_constants(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER) {
            pass_status = oir_optimizer_simplify_unsigned_integer_identities(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            pass_status = oir_optimizer_eliminate_dead_pure_values(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
            OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP) {
            pass_status = oir_optimizer_cleanup_local_cfg(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            pass_status = oir_optimizer_forward_local_ssa_values(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            pass_status = oir_optimizer_eliminate_local_common_subexpressions(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            pass_status = oir_optimizer_forward_block_parameter_aliases(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &folded_instruction_count);
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION ||
            config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION) {
            OirModuleView sccp_module;
            if (oir_module_open(payload_section.data,
                    (size_t)payload_section.length, &sccp_module) != OIR_STATUS_OK ||
                oir_optimizer_sccp_run(&sccp_module, &sccp_analysis) != OIR_STATUS_OK) {
                oir_optimizer_sccp_result_destroy(&sccp_analysis);
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "SCCP analysis rejected the independently verified OIR module");
            }
            optimized_payload = (uint8_t*)malloc(
                payload_section.length ? (size_t)payload_section.length : 1u);
            if (!optimized_payload) {
                oir_optimizer_sccp_result_destroy(&sccp_analysis);
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "SCCP could not allocate its rewritten OIR payload");
            }
            if (config_artifact.config.pass_id ==
                    OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION) {
                write_status = oir_optimizer_sccp_rewrite(&sccp_module,
                    &sccp_analysis, optimized_payload,
                    (size_t)payload_section.length, &optimized_payload_length,
                    &sccp_rewritten_count);
            } else {
                write_status = oir_optimizer_sccp_simplify_branches(&sccp_module,
                    &sccp_analysis, optimized_payload,
                    (size_t)payload_section.length, &optimized_payload_length,
                    &sccp_rewritten_count);
            }
            oir_optimizer_sccp_result_destroy(&sccp_analysis);
            if (write_status != OIR_STATUS_OK) {
                free(optimized_payload);
                optimized_payload = NULL;
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "SCCP could not serialize its constant-rewritten OIR payload");
            }
            if (sccp_rewritten_count == 0u) {
                free(optimized_payload);
                optimized_payload = NULL;
                optimized_payload_length = 0u;
                pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            } else {
                folded_instruction_count = sccp_rewritten_count;
                pass_status = OIR_OPTIMIZER_PASS_CHANGED;
            }
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            OirOptimizerPassStatus licm_status = oir_optimizer_licm(
                payload_section.data, (size_t)payload_section.length,
                &optimized_payload, &optimized_payload_length,
                &licm_instruction_id_map, &licm_instruction_id_map_count,
                &licm_moved_instruction_count);
            if (licm_status == OIR_OPTIMIZER_PASS_NO_CHANGE) {
                pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            } else if (licm_status != OIR_OPTIMIZER_PASS_CHANGED) {
                free(optimized_payload);
                free(licm_instruction_id_map);
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "LICM rejected the verified OIR payload");
            } else {
                for (i = 0u; i < module_artifact.section_count; ++i) {
                    OirSectionView section_view;
                    OirStatus remap_status;
                    if (oir_artifact_get_section(&module_artifact, i,
                            &section_view) != OIR_STATUS_OK) {
                        free(optimized_payload);
                        free(licm_instruction_id_map);
                        free(remapped_source_map);
                        free(remapped_conversion_map);
                        return optimizer_fail(invocation, result,
                            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                            "LICM could not inspect an artifact sidecar");
                    }
#if SIZE_MAX < UINT64_MAX
                    if (section_view.length > (uint64_t)SIZE_MAX) {
                        free(optimized_payload);
                        free(licm_instruction_id_map);
                        free(remapped_source_map);
                        free(remapped_conversion_map);
                        return optimizer_fail(invocation, result,
                            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                            "LICM sidecar exceeds host addressable memory");
                    }
#endif
                    if (section_view.type == OIR_SECTION_SOURCE_MAP) {
                        remapped_source_map = (uint8_t*)malloc(
                            section_view.length ? (size_t)section_view.length : 1u);
                        if (!remapped_source_map) remap_status = OIR_STATUS_OUT_OF_MEMORY;
                        else remap_status = oir_source_map_remap_instruction_ids(
                            remapped_source_map, (size_t)section_view.length,
                            section_view.data, (size_t)section_view.length,
                            licm_instruction_id_map,
                            licm_instruction_id_map_count, &output_length);
                        if (remap_status != OIR_STATUS_OK) {
                            free(optimized_payload);
                            free(licm_instruction_id_map);
                            free(remapped_source_map);
                            free(remapped_conversion_map);
                            remapped_source_map = NULL;
                            remapped_conversion_map = NULL;
                            return optimizer_fail(invocation, result,
                                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                                "LICM could not remap SOURCE_MAP instruction IDs");
                        }
                        remapped_source_map_length = (size_t)section_view.length;
                    } else if (section_view.type == OIR_SECTION_CONVERSION_MAP) {
                        remapped_conversion_map = (uint8_t*)malloc(
                            section_view.length ? (size_t)section_view.length : 1u);
                        if (!remapped_conversion_map)
                            remap_status = OIR_STATUS_OUT_OF_MEMORY;
                        else remap_status = oir_conversion_map_remap_instruction_ids(
                            remapped_conversion_map, (size_t)section_view.length,
                            section_view.data, (size_t)section_view.length,
                            licm_instruction_id_map,
                            licm_instruction_id_map_count, &output_length);
                        if (remap_status != OIR_STATUS_OK) {
                            free(optimized_payload);
                            free(licm_instruction_id_map);
                            free(remapped_source_map);
                            free(remapped_conversion_map);
                            remapped_source_map = NULL;
                            remapped_conversion_map = NULL;
                            return optimizer_fail(invocation, result,
                                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                                "LICM could not remap CONVERSION_MAP instruction IDs");
                        }
                        remapped_conversion_map_length = (size_t)section_view.length;
                    }
                }
                folded_instruction_count = licm_moved_instruction_count;
                pass_status = OIR_OPTIMIZER_PASS_CHANGED;
            }
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            OirOptimizerPassStatus strength_pass_status =
                oir_optimizer_loop_strength_reduction(
                    payload_section.data, (size_t)payload_section.length,
                    &optimized_payload, &optimized_payload_length,
                    &licm_instruction_id_map, &licm_instruction_id_map_count,
                    strength_generated_instruction_ids,
                    &strength_replaced_instruction_id);
            if (strength_pass_status == OIR_OPTIMIZER_PASS_NO_CHANGE) {
                pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            } else if (strength_pass_status != OIR_OPTIMIZER_PASS_CHANGED) {
                free(optimized_payload);
                free(licm_instruction_id_map);
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "loop strength reduction rejected the verified OIR payload");
            } else {
                OirModuleView original_view;
                OirModuleInstruction replaced_instruction;
                if (oir_module_open(payload_section.data,
                        (size_t)payload_section.length, &original_view) != OIR_STATUS_OK ||
                    oir_module_get_instruction(&original_view,
                        strength_replaced_instruction_id - 1u,
                        &replaced_instruction) != OIR_STATUS_OK) {
                    free(optimized_payload); free(licm_instruction_id_map);
                    return optimizer_fail(invocation, result,
                        OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                        "strength reduction could not recover replaced instruction provenance");
                }
                for (i = 0u; i < module_artifact.section_count; ++i) {
                    OirSectionView section_view;
                    OirStatus remap_status = OIR_STATUS_OK;
                    if (oir_artifact_get_section(&module_artifact, i,
                            &section_view) != OIR_STATUS_OK) {
                        free(optimized_payload); free(licm_instruction_id_map);
                        free(remapped_source_map); free(remapped_conversion_map);
                        return optimizer_fail(invocation, result,
                            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                            "strength reduction could not inspect an artifact sidecar");
                    }
                    if (section_view.type == OIR_SECTION_SOURCE_MAP) {
#if SIZE_MAX < UINT64_MAX
                        if (section_view.length > (uint64_t)SIZE_MAX)
                            remap_status = OIR_STATUS_OVERFLOW;
                        else
#endif
                            remap_status = optimizer_strength_remap_source_map(
                                section_view.data, (size_t)section_view.length,
                                licm_instruction_id_map, licm_instruction_id_map_count,
                                strength_generated_instruction_ids,
                                strength_replaced_instruction_id,
                                &remapped_source_map, &remapped_source_map_length);
                    } else if (section_view.type == OIR_SECTION_CONVERSION_MAP) {
                        OirConversionMapView conversion_view;
                        uint32_t record_index;
                        if (section_view.length > (uint64_t)SIZE_MAX) {
                            remap_status = OIR_STATUS_OVERFLOW;
                        } else if (oir_conversion_map_open(section_view.data,
                                (size_t)section_view.length, &conversion_view) != OIR_STATUS_OK) {
                            remap_status = OIR_STATUS_INVALID_SECTION;
                        } else {
                            for (record_index = 0u;
                                 record_index < conversion_view.record_count;
                                 ++record_index) {
                                OirConversionMapRecord record;
                                if (oir_conversion_map_get(&conversion_view,
                                        record_index, &record) != OIR_STATUS_OK ||
                                    record.source_value_id == replaced_instruction.result_value_id ||
                                    record.result_value_id == replaced_instruction.result_value_id) {
                                    remap_status = OIR_STATUS_INVALID_SECTION;
                                    break;
                                }
                            }
                        }
                        if (section_view.length > (uint64_t)SIZE_MAX)
                            remap_status = OIR_STATUS_OVERFLOW;
                        if (remap_status == OIR_STATUS_OK) {
                            remapped_conversion_map = (uint8_t*)malloc(
                                section_view.length ? (size_t)section_view.length : 1u);
                            if (!remapped_conversion_map)
                                remap_status = OIR_STATUS_OUT_OF_MEMORY;
                            else remap_status = oir_conversion_map_remap_instruction_ids(
                                remapped_conversion_map, (size_t)section_view.length,
                                section_view.data, (size_t)section_view.length,
                                licm_instruction_id_map,
                                licm_instruction_id_map_count,
                                &remapped_conversion_map_length);
                        }
                    }
                    if (remap_status != OIR_STATUS_OK) {
                        free(optimized_payload); optimized_payload = NULL;
                        free(licm_instruction_id_map); licm_instruction_id_map = NULL;
                        free(remapped_source_map); remapped_source_map = NULL;
                        free(remapped_conversion_map); remapped_conversion_map = NULL;
                        if (remap_status == OIR_STATUS_OUT_OF_MEMORY)
                            return optimizer_fail(invocation, result,
                                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                                "strength reduction could not allocate provenance output");
                        pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        break;
                    }
                }
                if (pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
                    licm_moved_instruction_count = 3u;
                    pass_status = OIR_OPTIMIZER_PASS_CHANGED;
                }
            }

        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            OirOptimizerPassStatus schedule_status;
            if (!target_profile_view_valid || !target_profile_view.is_resolved ||
                target_profile_cpu_schema_minor != 2u ||
                !target_profile_cpu_schedule_valid) {
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_UNSUPPORTED_PASS,
                    "Pass 13 requires a validated resolved CPU implementation profile");
            }
            schedule_status = oir_optimizer_schedule_basic_blocks(
                payload_section.data, (size_t)payload_section.length,
                &target_profile_cpu_device, &optimized_payload,
                &optimized_payload_length, &licm_instruction_id_map,
                &licm_instruction_id_map_count, &schedule_reordered_block_count,
                &schedule_moved_instruction_count);
            if (schedule_status == OIR_OPTIMIZER_PASS_NO_CHANGE) {
                pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            } else if (schedule_status != OIR_OPTIMIZER_PASS_CHANGED) {
                free(optimized_payload); optimized_payload = NULL;
                free(licm_instruction_id_map); licm_instruction_id_map = NULL;
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "Pass 13 rejected the verified OIR module");
            } else {
                for (i = 0u; i < module_artifact.section_count; ++i) {
                    OirSectionView section_view;
                    OirStatus remap_status = OIR_STATUS_OK;
                    if (oir_artifact_get_section(&module_artifact, i,
                            &section_view) != OIR_STATUS_OK) {
                        free(optimized_payload); optimized_payload = NULL;
                        free(licm_instruction_id_map); licm_instruction_id_map = NULL;
                        return optimizer_fail(invocation, result,
                            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                            "Pass 13 could not inspect an artifact sidecar");
                    }
#if SIZE_MAX < UINT64_MAX
                    if (section_view.length > (uint64_t)SIZE_MAX) {
                        remap_status = OIR_STATUS_OVERFLOW;
                    } else
#endif
                    if (section_view.type == OIR_SECTION_SOURCE_MAP) {
                        remapped_source_map = (uint8_t*)malloc(
                            section_view.length ? (size_t)section_view.length : 1u);
                        if (!remapped_source_map) remap_status = OIR_STATUS_OUT_OF_MEMORY;
                        else remap_status = oir_source_map_remap_instruction_ids(
                            remapped_source_map, (size_t)section_view.length,
                            section_view.data, (size_t)section_view.length,
                            licm_instruction_id_map, licm_instruction_id_map_count,
                            &remapped_source_map_length);
                    } else if (section_view.type == OIR_SECTION_CONVERSION_MAP) {
                        remapped_conversion_map = (uint8_t*)malloc(
                            section_view.length ? (size_t)section_view.length : 1u);
                        if (!remapped_conversion_map) remap_status = OIR_STATUS_OUT_OF_MEMORY;
                        else remap_status = oir_conversion_map_remap_instruction_ids(
                            remapped_conversion_map, (size_t)section_view.length,
                            section_view.data, (size_t)section_view.length,
                            licm_instruction_id_map, licm_instruction_id_map_count,
                            &remapped_conversion_map_length);
                    }
                    if (remap_status != OIR_STATUS_OK) {
                        free(optimized_payload); optimized_payload = NULL;
                        free(licm_instruction_id_map); licm_instruction_id_map = NULL;
                        free(remapped_source_map); remapped_source_map = NULL;
                        free(remapped_conversion_map); remapped_conversion_map = NULL;
                        return optimizer_fail(invocation, result,
                            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                            "Pass 13 could not remap instruction-indexed provenance");
                    }
                }
                folded_instruction_count = schedule_moved_instruction_count;
                pass_status = OIR_OPTIMIZER_PASS_CHANGED;
            }
        } else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_UNROLLING &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            OirOptimizerPassStatus unroll_pass_status =
                oir_optimizer_loop_unroll(
                    payload_section.data, (size_t)payload_section.length,
                    &optimized_payload, &optimized_payload_length,
                    &licm_instruction_id_map, &licm_instruction_id_map_count,
                    &unroll_clone_instruction_ids, &unroll_clone_origin_ids,
                    &unroll_clone_count, &unroll_iteration_count);
            if (unroll_pass_status == OIR_OPTIMIZER_PASS_NO_CHANGE) {
                pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
            } else if (unroll_pass_status != OIR_OPTIMIZER_PASS_CHANGED) {
                free(optimized_payload); free(licm_instruction_id_map);
                free(unroll_clone_instruction_ids); free(unroll_clone_origin_ids);
                return optimizer_fail(invocation, result,
                    OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                    "loop unrolling rejected the verified OIR payload");
            } else {
                for (i = 0u; i < module_artifact.section_count; ++i) {
                    OirSectionView section_view;
                    OirStatus remap_status = OIR_STATUS_OK;
                    if (oir_artifact_get_section(&module_artifact, i,
                            &section_view) != OIR_STATUS_OK) {
                        free(optimized_payload); free(licm_instruction_id_map);
                        free(unroll_clone_instruction_ids); free(unroll_clone_origin_ids);
                        free(remapped_source_map); free(remapped_conversion_map);
                        return optimizer_fail(invocation, result,
                            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                            "loop unrolling could not inspect an artifact sidecar");
                    }
                    if (section_view.type == OIR_SECTION_SOURCE_MAP) {
                        if (section_view.length > (uint64_t)SIZE_MAX) {
                            remap_status = OIR_STATUS_OVERFLOW;
                        } else {
                            remap_status = optimizer_unroll_remap_source_map(
                                section_view.data, (size_t)section_view.length,
                                licm_instruction_id_map, licm_instruction_id_map_count,
                                unroll_clone_instruction_ids, unroll_clone_origin_ids,
                                unroll_clone_count, &remapped_source_map,
                                &remapped_source_map_length);
                        }
                    } else if (section_view.type == OIR_SECTION_CONVERSION_MAP) {
                        if (section_view.length > (uint64_t)SIZE_MAX) {
                            remap_status = OIR_STATUS_OVERFLOW;
                        } else {
                            remapped_conversion_map = (uint8_t*)malloc(
                                section_view.length ? (size_t)section_view.length : 1u);
                            if (!remapped_conversion_map)
                                remap_status = OIR_STATUS_OUT_OF_MEMORY;
                            else remap_status = oir_conversion_map_remap_instruction_ids(
                                remapped_conversion_map, (size_t)section_view.length,
                                section_view.data, (size_t)section_view.length,
                                licm_instruction_id_map, licm_instruction_id_map_count,
                                &remapped_conversion_map_length);
                        }
                    }
                    if (remap_status != OIR_STATUS_OK) {
                        free(optimized_payload); optimized_payload = NULL;
                        free(licm_instruction_id_map); licm_instruction_id_map = NULL;
                        free(unroll_clone_instruction_ids); unroll_clone_instruction_ids = NULL;
                        free(unroll_clone_origin_ids); unroll_clone_origin_ids = NULL;
                        free(remapped_source_map); remapped_source_map = NULL;
                        free(remapped_conversion_map); remapped_conversion_map = NULL;
                        if (remap_status == OIR_STATUS_OUT_OF_MEMORY)
                            return optimizer_fail(invocation, result,
                                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                                "loop unrolling could not allocate provenance output");
                        pass_status = OIR_OPTIMIZER_PASS_NO_CHANGE;
                        break;
                    }
                }
                if (pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
                    licm_moved_instruction_count = unroll_clone_count;
                    pass_status = OIR_OPTIMIZER_PASS_CHANGED;
                }
            }
        }
        if (pass_status != OIR_OPTIMIZER_PASS_CHANGED &&
            pass_status != OIR_OPTIMIZER_PASS_NO_CHANGE) {
            free(optimized_payload);
            return optimizer_fail(invocation, result,
                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                "optimizer pass rejected the verified OIR payload");
        }
    } else if (config_artifact.config.pass_id != OIR_OPTIMIZER_PASS_NOOP) {
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_UNSUPPORTED_PASS,
            "optimizer pass ID is not registered by this stage version");
    }

#if SIZE_MAX < UINT64_MAX
    if (module_artifact.section_count > SIZE_MAX / sizeof(*output_sections))
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
            "optimizer section table exceeds host addressable memory");
#endif
    output_sections = (OirSectionInput*)calloc(
        (size_t)module_artifact.section_count, sizeof(*output_sections));
    if (!output_sections) {
        free(optimized_payload);
        free(remapped_source_map);
        free(remapped_conversion_map);
        free(licm_instruction_id_map);
        free(unroll_clone_instruction_ids);
        free(unroll_clone_origin_ids);
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
            "optimizer could not allocate its section table");
    }

    for (i = 0u; i < module_artifact.section_count; ++i) {
        OirSectionView section_view;
        if (oir_artifact_get_section(&module_artifact, i, &section_view) !=
            OIR_STATUS_OK) {
            free(output_sections);
            free(optimized_payload);
            free(remapped_source_map);
            free(remapped_conversion_map);
            free(licm_instruction_id_map);
            free(unroll_clone_instruction_ids);
            free(unroll_clone_origin_ids);
            return optimizer_fail(invocation, result,
                OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
                "optimizer could not read a verified OIR section");
        }
        output_sections[i].type = section_view.type;
        output_sections[i].version = section_view.version;
        output_sections[i].flags = section_view.flags;
        output_sections[i].data = section_view.data;
        output_sections[i].length = section_view.length;
        if (optimized_payload && section_view.type == OIR_SECTION_PAYLOAD) {
            output_sections[i].data = optimized_payload;
            output_sections[i].length = optimized_payload_length;
        } else if (remapped_source_map &&
            section_view.type == OIR_SECTION_SOURCE_MAP) {
            output_sections[i].data = remapped_source_map;
            output_sections[i].length = remapped_source_map_length;
        } else if (remapped_conversion_map &&
            section_view.type == OIR_SECTION_CONVERSION_MAP) {
            output_sections[i].data = remapped_conversion_map;
            output_sections[i].length = remapped_conversion_map_length;
        }
    }

    output_header = module_artifact.header;
    output_header.producer_stage_id = OCC_STAGE_OIR_OPTIMIZER;
    output_header.validity = OIR_VALIDITY_VALID;
    write_status = oir_artifact_write(
        invocation->output_buffer, (size_t)invocation->output_capacity,
        &output_header, output_sections, module_artifact.section_count,
        &output_length);
    free(output_sections);
    free(optimized_payload);
    free(remapped_source_map);
    free(remapped_conversion_map);
    free(licm_instruction_id_map);
    free(unroll_clone_instruction_ids);
    free(unroll_clone_origin_ids);

    if (write_status == OIR_STATUS_BUFFER_TOO_SMALL) {
        uint64_t extra_capacity = UINT64_C(0);
        if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION)
            extra_capacity = UINT64_C(1024);
        else if (config_artifact.config.pass_id ==
                OIR_OPTIMIZER_PASS_LOOP_UNROLLING)
            extra_capacity = UINT64_C(73728);
        if (module_input->length > UINT64_MAX - extra_capacity)
            return OCC_MODULE_STATUS_INVALID_INVOCATION;
        result->required_output_capacity = module_input->length + extra_capacity;
        return OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER;
    }
    if (write_status != OIR_STATUS_OK) {
        return optimizer_fail(invocation, result,
            OCC_OPTIMIZER_DIAG_INTERNAL_FAILURE,
            "optimizer could not serialize its output artifact");
    }

    result->bytes_written = (uint64_t)output_length;
    result->required_output_capacity = 0u;
    result->output_validity = OIR_VALIDITY_VALID;
    result->failure_code = 0u;
    return OCC_MODULE_STATUS_OK;
}

static const OccStageModuleV1 g_oir_optimizer_module = {
    (uint32_t)sizeof(OccStageModuleV1),
    0u,
    {
        (uint32_t)sizeof(OccStageDescriptorV1),
        OCC_MODULE_ABI_MAJOR,
        OCC_MODULE_ABI_MINOR,
        0x00010007u,
        OCC_STAGE_OIR_OPTIMIZER,
        1u, 0u, 0u, 0u,
        OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_MODULE) |
            OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_OPTIMIZER_CONFIG) |
            OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_TARGET_PROFILE),
        OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_MODULE) |
            OCC_MODULE_ARTIFACT_KIND_MASK(OIR_KIND_OPTIMIZER_CONFIG),
        OIR_KIND_MODULE,
        2u, 3u, 0u,
        (uint64_t)OCC_MODULE_CAP_REENTRANT |
            (uint64_t)OCC_MODULE_CAP_DETERMINISTIC |
            (uint64_t)OCC_MODULE_CAP_STATELESS |
            (uint64_t)OCC_MODULE_CAP_DIAGNOSTIC_REPORTING,
        "occ-oir-optimizer"
    },
    optimizer_process
};

OCC_MODULE_EXPORT const OccStageModuleV1* OCC_MODULE_CALL
occ_get_stage_module_v1(void) {
    return &g_oir_optimizer_module;
}
