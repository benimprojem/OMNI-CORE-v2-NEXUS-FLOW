#ifdef NDEBUG
#undef NDEBUG
#endif
#include "occ_module_api.h"
#include "oir_optimizer_config.h"
#include "oir_target_profile_artifact.h"
#include "diagnostics.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int make_module(uint8_t* out, size_t cap, size_t* length) {
    static const uint8_t payload[] = { 0x4fu, 0x49u, 0x52u, 0x21u };
    OirArtifactHeader header;
    OirSectionInput section;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = 2u;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = 55u;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = sizeof(payload);
    return oir_artifact_write(out, cap, &header, &section, 1u, length) == OIR_STATUS_OK;
}

int main(void) {
    static const uint8_t valid_profile[] =
        "[target_info]\n"
        "schema_major = 2\n"
        "schema_minor = 0\n"
        "profile_id = \"StageTest\"\n"
        "profile_kind = \"family\"\n"
        "os = \"test_os\"\n"
        "runtime = \"test_runtime\"\n"
        "package_format = \"test_pkg\"\n"
        "abi = \"test_abi\"\n"
        "binary_format = \"test_bin\"\n"
        "entry_point = \"main\"\n"
        "stack_alignment_bytes = 16\n"
        "[cpu]\n"
        "id = \"cpu0\"\n"
        "kind = \"cpu\"\n"
        "architecture = \"test64\"\n"
        "isa_profile = \"test64\"\n"
        "word_size_bits = 64\n"
        "address_size_bits = 64\n"
        "endian = \"little\"\n"
        "general_register_count = 16\n"
        "atomic_widths = 8,16,32,64\n"
        "fp_formats = fp32,fp64\n"
        "features = atomics,hardware_float\n"
        "isa_extensions = base\n";
    static const uint8_t invalid_profile[] = "not a Target Profile\n";
    const OccStageModuleV1* stage = occ_get_stage_module_v1();
    uint8_t module_bytes[128], config_bytes[128], profile_bytes[4096], output[4096];
    size_t module_length = 0u, config_length = 0u, profile_length = 0u;
    OirOptimizerConfig config;
    OccModuleArtifactInputV1 inputs[3];
    OccModuleInvocationV1 invocation;
    OccModuleResultV1 result;
    OccDiagnosticCollector diagnostics;
    OccModuleDiagnosticHostContextV1 diagnostic_context;
    OccModuleDiagnosticSinkV1 diagnostic_sink;

    assert(stage != NULL);
    assert(make_module(module_bytes, sizeof(module_bytes), &module_length));
    memset(&config, 0, sizeof(config));
    config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
    config.optimization_level = 1u;
    config.pass_id = OIR_OPTIMIZER_PASS_ID_NOOP;
    assert(oir_optimizer_config_artifact_write(config_bytes, sizeof(config_bytes),
        OCC_STAGE_OCC_HOST, 55u, &config, &config_length) == OIR_OPTIMIZER_CONFIG_OK);
    assert(oir_target_profile_artifact_write(profile_bytes, sizeof(profile_bytes),
        OCC_STAGE_OCC_HOST, 55u, valid_profile, sizeof(valid_profile)-1u,
        &profile_length) == OIR_TARGET_PROFILE_ARTIFACT_OK);

    memset(inputs, 0, sizeof(inputs));
    inputs[0].bytes = module_bytes; inputs[0].length = module_length;
    inputs[1].bytes = config_bytes; inputs[1].length = config_length;
    inputs[2].bytes = profile_bytes; inputs[2].length = profile_length;

    occ_diagnostics_init(&diagnostics);
    memset(&diagnostic_context, 0, sizeof(diagnostic_context));
    assert(occ_module_diagnostic_sink_init_v1(&diagnostic_sink,
        &diagnostic_context, &diagnostics, OCC_STAGE_OIR_OPTIMIZER) == OCC_MODULE_STATUS_OK);
    memset(&invocation, 0, sizeof(invocation));
    invocation.struct_size = (uint32_t)sizeof(invocation);
    invocation.input_count = 3u;
    invocation.inputs = inputs;
    invocation.output_buffer = output;
    invocation.output_capacity = sizeof(output);
    invocation.job_id = 55u;
    invocation.diagnostic_sink = diagnostic_sink;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(stage->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
    assert(result.output_validity == OIR_VALIDITY_VALID);

    assert(oir_target_profile_artifact_write(profile_bytes, sizeof(profile_bytes),
        OCC_STAGE_OCC_HOST, 55u, invalid_profile, sizeof(invalid_profile)-1u,
        &profile_length) == OIR_TARGET_PROFILE_ARTIFACT_OK);
    inputs[2].length = profile_length;
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    assert(stage->process(&invocation, &result) == OCC_MODULE_STATUS_INVALID_INVOCATION);

    occ_diagnostics_destroy(&diagnostics);
    puts("Optimizer Target Profile independent parser checks passed.");
    return 0;
}
