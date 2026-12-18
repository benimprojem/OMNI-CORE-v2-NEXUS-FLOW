#ifdef NDEBUG
#undef NDEBUG
#endif
#include "occ_module_api.h"
#include "oir_optimizer_config.h"
#include "diagnostics.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int write_test_module_artifact(
    uint8_t* output,
    size_t capacity,
    uint32_t producer_stage_id,
    uint64_t job_id,
    size_t* out_length
) {
    static const uint8_t payload[] = {0x4fu, 0x49u, 0x52u, 0x21u};
    OirArtifactHeader header;
    OirSectionInput section;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = 2u;
    header.producer_stage_id = producer_stage_id;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = sizeof(payload);
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}

int main(void) {
    const OccStageModuleV1* module = occ_get_stage_module_v1();
    uint8_t module_bytes[128];
    uint8_t config_bytes[128];
    uint8_t output_bytes[256];
    size_t module_length = 0u;
    size_t config_length = 0u;
    OirOptimizerConfig config;
    OccModuleArtifactInputV1 inputs[2];
    OccModuleInvocationV1 invocation;
    OccModuleResultV1 result;
    OccDiagnosticCollector diagnostics;
    OccModuleDiagnosticHostContextV1 diagnostic_context;
    OccModuleDiagnosticSinkV1 diagnostic_sink;
    OirArtifactView output_view;
    OirSectionView output_payload;

    assert(module != NULL);
    assert(occ_module_validate_descriptor_v1(module) == OCC_MODULE_STATUS_OK);
    assert(module->descriptor.module_id == 0x00010007u);
    assert(module->descriptor.stage_id == OCC_STAGE_OIR_OPTIMIZER);
    assert(module->descriptor.output_artifact_kind == OIR_KIND_MODULE);
    assert(module->descriptor.min_input_count == 2u);
    assert(module->descriptor.max_input_count == 2u);

    assert(write_test_module_artifact(module_bytes, sizeof(module_bytes),
        OCC_STAGE_OIR_VERIFY, 55u, &module_length));
    memset(&config, 0, sizeof(config));
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 1u;
    config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);

    /* Input order is deliberately config-first; lookup is by artifact kind. */
    inputs[0].bytes = config_bytes;
    inputs[0].length = config_length;
    inputs[0].flags = 0u;
    inputs[0].reserved = 0u;
    inputs[1].bytes = module_bytes;
    inputs[1].length = module_length;
    inputs[1].flags = 0u;
    inputs[1].reserved = 0u;

    occ_diagnostics_init(&diagnostics);
    assert(occ_module_diagnostic_sink_init_v1(&diagnostic_sink,
        &diagnostic_context, &diagnostics, OCC_STAGE_OIR_OPTIMIZER) ==
        OCC_MODULE_STATUS_OK);
    memset(&invocation, 0, sizeof(invocation));
    invocation.struct_size = (uint32_t)sizeof(invocation);
    invocation.input_count = 2u;
    invocation.inputs = inputs;
    invocation.output_buffer = output_bytes;
    invocation.output_capacity = sizeof(output_bytes);
    invocation.job_id = 55u;
    invocation.diagnostic_sink = diagnostic_sink;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);

    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.bytes_written == module_length);
    assert(result.output_validity == OIR_VALIDITY_VALID);
    assert(result.failure_code == 0u);
    assert(result.diagnostics_count == 0u);
    assert(oir_artifact_open(output_bytes, (size_t)result.bytes_written,
        &output_view) == OIR_STATUS_OK);
    assert(output_view.header.artifact_kind == OIR_KIND_MODULE);
    assert(output_view.header.producer_stage_id == OCC_STAGE_OIR_OPTIMIZER);
    assert(output_view.header.validity == OIR_VALIDITY_VALID);
    assert(output_view.header.job_id == 55u);
    assert(oir_artifact_get_section(&output_view, 0u, &output_payload) ==
        OIR_STATUS_OK);
    assert(output_payload.length == 4u);
    assert(memcmp(output_payload.data, "OIR!", 4u) == 0);

    /* Output buffer retry is side-effect free and reports the exact capacity. */
    invocation.output_capacity = 1u;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) ==
        OCC_MODULE_STATUS_NEED_OUTPUT_BUFFER);
    assert(result.bytes_written == 0u);
    assert(result.required_output_capacity == module_length);
    assert(result.output_validity == OIR_VALIDITY_NONE);

    /* The integration-only stage rejects every not-yet-registered real pass. */
    config.pass_id = 2u; /* Reserved/unregistered pass ID. */
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    invocation.output_capacity = sizeof(output_bytes);
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) == OCC_MODULE_STATUS_FAILED);
    assert(result.failure_code == 9701u);
    assert(result.diagnostics_count == 1u);
    assert(occ_diagnostics_count_severity(&diagnostics, OCC_DIAG_ERROR) == 1u);

    /* A module artifact not stamped by the independent Verifier is rejected. */
    config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
    assert(oir_optimizer_config_artifact_write(config_bytes,
        sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
        &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    inputs[0].length = config_length;
    module_bytes[20] = (uint8_t)OCC_STAGE_OIR_LOWERING;
    module_bytes[21] = 0u;
    module_bytes[22] = 0u;
    module_bytes[23] = 0u;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(module->process(&invocation, &result) ==
        OCC_MODULE_STATUS_INVALID_INVOCATION);

    occ_diagnostics_destroy(&diagnostics);
    puts("OIR optimizer stage module tests passed.");
    return 0;
}
