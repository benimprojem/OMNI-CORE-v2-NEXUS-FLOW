#ifdef NDEBUG
#undef NDEBUG
#endif
#include "occ_module_api.h"
#include "oir_optimizer_config.h"
#include "oir_target_profile_artifact.h"
#include "oir_module.h"
#include "oir_module_opcode.h"
#include "target_profile_handoff.h"
#include "diagnostics.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int replace_once(char* text, const char* needle,
                         const char* replacement) {
    char* at;
    size_t old_length, new_length;
    if (!text || !needle || !replacement ||
        !(at = strstr(text, needle))) return 0;
    old_length = strlen(needle);
    new_length = strlen(replacement);
    if (new_length > old_length) return 0;
    memcpy(at, replacement, new_length);
    if (new_length < old_length)
        memmove(at + new_length, at + old_length,
            strlen(at + old_length) + 1u);
    return 1;
}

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


static uint64_t o4_test_hash_bytes(uint64_t hash, const uint8_t* bytes,
                                   size_t length) {
    size_t i;
    for (i = 0u; i < length; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static uint64_t o4_test_composition_hash(const uint8_t* family,
    size_t family_length, const uint8_t* cpu, size_t cpu_length) {
    static const uint8_t version[] = "OCC-TARGET-COMPOSITION-v1";
    uint8_t lengths[16];
    uint64_t hash = UINT64_C(14695981039346656037);
    unsigned i;
    for (i = 0u; i < 8u; ++i) {
        lengths[i] = (uint8_t)((uint64_t)family_length >> (i * 8u));
        lengths[8u + i] = (uint8_t)((uint64_t)cpu_length >> (i * 8u));
    }
    hash = o4_test_hash_bytes(hash, version, sizeof(version));
    hash = o4_test_hash_bytes(hash, lengths, sizeof(lengths));
    hash = o4_test_hash_bytes(hash, family, family_length);
    return o4_test_hash_bytes(hash, cpu, cpu_length);
}

static int make_o4_module_artifact(uint8_t* output, size_t capacity,
                                   uint64_t job_id, size_t* out_length) {
    static const uint8_t name[] = { 'f' };
    const OirModuleType types[] = {
        { 1u, OIR_MODULE_TYPE_INTEGER, 64u, 0u },
        { 2u, OIR_MODULE_TYPE_FLOAT, 64u, OIR_MODULE_TYPE_FLAG_FLOAT_BINARY },
        { 3u, OIR_MODULE_TYPE_BOOLEAN, 1u, 0u },
        { 4u, OIR_MODULE_TYPE_FUNCTION, 0u, 0u }
    };
    const OirModuleFunction functions[] = {
        { 1u, 0u, 1u, 4u, 1u }
    };
    const OirModuleBlock blocks[] = {
        { 1u, 1u, 0u, 6u }
    };
    const OirModuleValue values[] = {
        { 1u, 1u, 1u, 0u },
        { 2u, 2u, 2u, 0u },
        { 3u, 1u, 3u, 0u },
        { 4u, 3u, 4u, 0u },
        { 5u, 1u, 5u, 0u }
    };
    const OirModuleInstruction instructions[] = {
        { 1u, 1u, OIR_OP_CONST_INT, 0u, 1u, 0u, 1u },
        { 2u, 1u, OIR_OP_CONST_FLOAT, 0u, 2u, 1u, 1u },
        { 3u, 1u, OIR_OP_ADD, 0u, 3u, 2u, 2u },
        { 4u, 1u, OIR_OP_CONST_BOOL, 0u, 4u, 4u, 1u },
        { 5u, 1u, OIR_OP_ADD, 0u, 5u, 5u, 2u },
        { 6u, 1u, OIR_OP_RETURN, 0u, 0u, 7u, 1u }
    };
    const OirModuleOperand operands[] = {
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_FLOAT_IMMEDIATE, 0u, UINT64_C(0x3ff0000000000000) },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_INTEGER_IMMEDIATE, 0u, 1u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 1u, 0u },
        { OIR_OPERAND_VALUE, 3u, 0u }
    };
    const OirModuleFunctionSignature signatures[] = {
        { 4u, 1u, 0u, 0u, OIR_MODULE_CALLING_CONVENTION_NEXUS_INTERNAL, 0u }
    };
    const OirModuleFunctionEffect effects[] = { { 1u, 0u, 0u } };
    uint8_t payload[1024];
    size_t payload_length = 0u;
    OirModuleInput input;
    OirArtifactHeader header;
    OirSectionInput section;
    memset(&input, 0, sizeof(input));
    input.types = types; input.type_count = 4u;
    input.functions = functions; input.function_count = 1u;
    input.blocks = blocks; input.block_count = 1u;
    input.values = values; input.value_count = 5u;
    input.instructions = instructions; input.instruction_count = 6u;
    input.operands = operands; input.operand_count = 8u;
    input.strings = name; input.strings_length = sizeof(name);
    input.schema_minor = OIR_MODULE_SCHEMA_MINOR;
    input.check_registry_major = 1u;
    input.fault_registry_major = 1u;
    input.function_signatures = signatures; input.function_signature_count = 1u;
    input.function_effects = effects; input.function_effect_count = 1u;
    if (oir_module_write(payload, sizeof(payload), &input,
            &payload_length) != OIR_STATUS_OK) return 0;
    memset(&header, 0, sizeof(header));
    header.container_major = OIR_CONTAINER_MAJOR;
    header.container_minor = OIR_CONTAINER_MINOR;
    header.artifact_kind = OIR_KIND_MODULE;
    header.payload_schema_major = 1u;
    header.payload_schema_minor = OIR_MODULE_SCHEMA_MINOR;
    header.producer_stage_id = OCC_STAGE_OIR_VERIFY;
    header.validity = OIR_VALIDITY_VALID;
    header.job_id = job_id;
    memset(&section, 0, sizeof(section));
    section.type = OIR_SECTION_PAYLOAD;
    section.version = 1u;
    section.flags = OIR_SECTION_FLAG_REQUIRED;
    section.data = payload;
    section.length = payload_length;
    return oir_artifact_write(output, capacity, &header, &section, 1u,
        out_length) == OIR_STATUS_OK;
}

int main(int argc, char** argv) {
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
        "page_size_bytes = 4096\n"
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

    static const uint8_t o4_family_profile[] =
        "[target_info]\n"
        "schema_major = 2\n"
        "schema_minor = 0\n"
        "profile_id = \"Linux64O4Test\"\n"
        "profile_kind = \"family\"\n"
        "os = \"linux\"\n"
        "runtime = \"gnu\"\n"
        "package_format = \"elf\"\n"
        "abi = \"sysv_amd64\"\n"
        "binary_format = \"elf\"\n"
        "entry_point = \"_start\"\n"
        "stack_alignment_bytes = 16\n"
        "[cpu]\n"
        "id = \"cpu0\"\n"
        "kind = \"cpu\"\n"
        "architecture = \"x86_64\"\n"
        "isa_profile = \"x86-64+avx2\"\n"
        "core_count = 0\n"
        "word_size_bits = 64\n"
        "address_size_bits = 64\n"
        "endian = \"little\"\n"
        "general_register_count = 16\n"
        "vector_register_count = 16\n"
        "predicate_register_count = 0\n"
        "vector_width_bits = 256\n"
        "atomic_widths = 8,16,32,64\n"
        "fp_formats = fp32,fp64\n"
        "features = atomics,unaligned_access,hardware_float,hardware_divide,privilege_levels,vector\n"
        "isa_extensions = sse,sse2,sse3,ssse3,sse4.1,sse4.2,avx,avx2\n";
    /* Synthetic fixture only: never use these values as a real CPU profile. */
    static const uint8_t o4_cpu_profile[] =
        "[target_info]\n"
        "schema_major = 2\n"
        "schema_minor = 2\n"
        "profile_id = \"TestCPU\"\n"
        "profile_kind = \"cpu_implementation\"\n"
        "[cpu]\n"
        "id = \"cpu0\"\n"
        "kind = \"cpu\"\n"
        "vendor = \"TestVendor\"\n"
        "model = \"TestCore\"\n"
        "architecture = \"x86_64\"\n"
        "isa_profile = \"x86-64+avx2\"\n"
        "word_size_bits = 64\n"
        "address_size_bits = 64\n"
        "endian = \"little\"\n"
        "general_register_count = 16\n"
        "vector_register_count = 16\n"
        "predicate_register_count = 0\n"
        "vector_width_bits = 256\n"
        "atomic_widths = 8,16,32,64\n"
        "fp_formats = fp32,fp64\n"
        "features = atomics,unaligned_access,hardware_float,hardware_divide,privilege_levels,vector\n"
        "isa_extensions = sse,sse2,sse3,ssse3,sse4.1,sse4.2,avx,avx2\n"
        "issue_width = 3\n"
        "scheduling_complete = true\n"
        "[resources]\n"
        "resource_alu = 2\n"
        "[scheduling]\n"
        "opcode_16 = 3,1,alu\n"
                "opcode_17 = 3,1,alu\n"
        "opcode_18 = 3,1,alu\n"
        "opcode_21 = 1,1,alu\n"
        "opcode_22 = 1,1,alu\n"
        "opcode_23 = 1,1,alu\n"
        "opcode_24 = 1,1,alu\n"
        "opcode_25 = 1,1,alu\n"
        "opcode_32 = 1,1,alu\n"
        "opcode_33 = 1,1,alu\n"
        "opcode_34 = 1,1,alu\n"
        "opcode_35 = 1,1,alu\n"
        "opcode_36 = 1,1,alu\n"
        "opcode_37 = 1,1,alu\n"
"[scheduling_evidence]\n"
        "issue_width = \"vendor_published|Test Fixture|rev-1|dispatch row|maximum issue width|instructions/cycle|test dispatch|-\"\n"
        "resource_alu_capacity = \"vendor_published|Test Fixture|rev-1|execution row|integer arithmetic capacity|operations/cycle|integer pipeline|-\"\n"
        "opcode_16_latency = \"vendor_published|Test Fixture|rev-1|opcode row 16|result latency|cycles|integer pipeline|-\"\n"
        "opcode_16_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 16|per-lane independent operation initiation interval|cycles|integer pipeline|-\"\n"
        "opcode_16_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 16|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_17_latency = \"vendor_published|Test Fixture|rev-1|opcode row 17|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_17_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 17|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_17_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 17|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_18_latency = \"vendor_published|Test Fixture|rev-1|opcode row 18|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_18_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 18|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_18_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 18|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_21_latency = \"vendor_published|Test Fixture|rev-1|opcode row 21|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_21_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 21|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_21_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 21|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_22_latency = \"vendor_published|Test Fixture|rev-1|opcode row 22|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_22_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 22|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_22_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 22|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_23_latency = \"vendor_published|Test Fixture|rev-1|opcode row 23|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_23_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 23|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_23_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 23|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_24_latency = \"vendor_published|Test Fixture|rev-1|opcode row 24|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_24_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 24|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_24_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 24|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_25_latency = \"vendor_published|Test Fixture|rev-1|opcode row 25|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_25_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 25|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_25_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 25|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_32_latency = \"vendor_published|Test Fixture|rev-1|opcode row 32|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_32_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 32|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_32_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 32|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_33_latency = \"vendor_published|Test Fixture|rev-1|opcode row 33|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_33_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 33|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_33_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 33|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_34_latency = \"vendor_published|Test Fixture|rev-1|opcode row 34|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_34_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 34|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_34_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 34|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_35_latency = \"vendor_published|Test Fixture|rev-1|opcode row 35|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_35_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 35|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_35_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 35|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_36_latency = \"vendor_published|Test Fixture|rev-1|opcode row 36|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_36_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 36|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_36_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 36|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n"
        "opcode_37_latency = \"vendor_published|Test Fixture|rev-1|opcode row 37|result latency|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_37_initiation_interval = \"vendor_published|Test Fixture|rev-1|opcode row 37|per-lane independent operation initiation interval|cycles|scalar pipeline|synthetic fixture only\"\n"
        "opcode_37_eligibility = \"vendor_published|Test Fixture|rev-1|opcode row 37|eligible execution resource alternatives|resource IDs|scalar pipeline|synthetic fixture only\"\n";
    static const uint8_t invalid_profile[] = "not a Target Profile\n";
    const OccStageModuleV1* stage = occ_get_stage_module_v1();
    uint8_t module_bytes[128], config_bytes[128], profile_bytes[8192], output[8192];
    uint8_t o4_module_bytes[4096];
    size_t module_length = 0u, config_length = 0u, profile_length = 0u;
    size_t o4_module_length = 0u;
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


    {
        size_t resolved_length = 0u;
        uint64_t hash = o4_test_composition_hash(o4_family_profile,
            sizeof(o4_family_profile) - 1u, o4_cpu_profile,
            sizeof(o4_cpu_profile) - 1u);
        assert(make_o4_module_artifact(o4_module_bytes,
            sizeof(o4_module_bytes), 55u, &o4_module_length));
        assert(oir_target_profile_artifact_write_resolved(profile_bytes,
            sizeof(profile_bytes), OCC_STAGE_OCC_HOST, 55u,
            o4_family_profile, sizeof(o4_family_profile) - 1u,
            o4_cpu_profile, sizeof(o4_cpu_profile) - 1u, hash,
            &resolved_length) == OIR_TARGET_PROFILE_ARTIFACT_OK);

        {
            const char* directory = argc > 1 ? argv[1] : ".";
            char family_path[1024], cpu_path[1024], pair_error[256];
            FILE* file;
            int family_path_length, cpu_path_length;
            uint8_t* host_resolved = NULL;
            size_t host_resolved_length = 0u;
            OirTargetProfileArtifactView host_view;
            family_path_length = snprintf(family_path, sizeof(family_path),
                "%s/O4FamilyFixture.target", directory);
            cpu_path_length = snprintf(cpu_path, sizeof(cpu_path),
                "%s/O4CPUFixture.target", directory);
            assert(family_path_length > 0 &&
                (size_t)family_path_length < sizeof(family_path));
            assert(cpu_path_length > 0 &&
                (size_t)cpu_path_length < sizeof(cpu_path));
            file = fopen(family_path, "wb"); assert(file != NULL);
            assert(fwrite(o4_family_profile, 1u,
                sizeof(o4_family_profile) - 1u, file) ==
                sizeof(o4_family_profile) - 1u);
            assert(fclose(file) == 0);
            file = fopen(cpu_path, "wb"); assert(file != NULL);
            assert(fwrite(o4_cpu_profile, 1u,
                sizeof(o4_cpu_profile) - 1u, file) ==
                sizeof(o4_cpu_profile) - 1u);
            assert(fclose(file) == 0);
            assert(!occ_target_profile_artifact_load_pair_named(
                family_path, cpu_path, "Linux64O4Test", "WrongCPU", 1, 55u,
                &host_resolved, &host_resolved_length,
                pair_error, sizeof(pair_error)));
            assert(host_resolved == NULL && host_resolved_length == 0u);
            assert(strstr(pair_error, "Selected CPU profile ID") != NULL);
            assert(!occ_target_profile_artifact_load_pair_named(
                family_path, cpu_path, "WrongFamily", "TestCPU", 1, 55u,
                &host_resolved, &host_resolved_length,
                pair_error, sizeof(pair_error)));
            assert(host_resolved == NULL && host_resolved_length == 0u);
            assert(strstr(pair_error, "Selected family profile ID") != NULL);
            assert(occ_target_profile_artifact_load_pair(family_path, cpu_path,
                1, 55u, &host_resolved, &host_resolved_length,
                pair_error, sizeof(pair_error)));
            assert(oir_target_profile_artifact_open(host_resolved,
                host_resolved_length, OCC_STAGE_OCC_HOST, 55u,
                &host_view) == OIR_TARGET_PROFILE_ARTIFACT_OK);
            assert(host_view.is_resolved == 1u);
            assert(host_view.compatibility_validated == 1u);
            assert(host_view.compatibility_version == 1u);
            assert(host_view.cpu_text_length == sizeof(o4_cpu_profile) - 1u);
            assert(memcmp(host_view.cpu_text, o4_cpu_profile,
                sizeof(o4_cpu_profile) - 1u) == 0);
            free(host_resolved);
            (void)remove(family_path);
            (void)remove(cpu_path);
        }
        memset(&config, 0, sizeof(config));
        config.request_version = OIR_OPTIMIZER_CONFIG_REQUEST_VERSION;
        config.optimization_level = 4u;
        config.pass_id = OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING;
        assert(oir_optimizer_config_artifact_write(config_bytes,
            sizeof(config_bytes), OCC_STAGE_OCC_HOST, 55u, &config,
            &config_length) == OIR_OPTIMIZER_CONFIG_OK);
        inputs[0].bytes = o4_module_bytes;
        inputs[0].length = o4_module_length;
        inputs[1].bytes = config_bytes;
        inputs[1].length = config_length;
        inputs[2].bytes = profile_bytes;
        inputs[2].length = resolved_length;
        memset(&result, 0, sizeof(result));
        result.struct_size = (uint32_t)sizeof(result);
        assert(stage->process(&invocation, &result) == OCC_MODULE_STATUS_OK);
        assert(result.output_validity == OIR_VALIDITY_VALID);
        {
            OirArtifactView output_artifact;
            OirSectionView output_section;
            OirModuleView output_module;
            OirModuleInstruction output_instruction;
            const uint16_t expected_opcodes[] = {
                OIR_OP_CONST_INT, OIR_OP_CONST_FLOAT, OIR_OP_CONST_BOOL,
                OIR_OP_ADD, OIR_OP_ADD, OIR_OP_RETURN
            };
            uint32_t k;
            assert(oir_artifact_open(output, (size_t)result.bytes_written,
                &output_artifact) == OIR_STATUS_OK);
            assert(output_artifact.header.artifact_kind == OIR_KIND_MODULE);
            assert(output_artifact.header.producer_stage_id == OCC_STAGE_OIR_OPTIMIZER);
            assert(oir_artifact_get_section(&output_artifact, 0u,
                &output_section) == OIR_STATUS_OK);
            assert(oir_module_open(output_section.data,
                (size_t)output_section.length, &output_module) == OIR_STATUS_OK);
            for (k = 0u; k < 6u; ++k) {
                assert(oir_module_get_instruction(&output_module, k,
                    &output_instruction) == OIR_STATUS_OK);
                assert(output_instruction.opcode_id == expected_opcodes[k]);
            }
        }

        /* Bypass the host handoff deliberately: the independent Optimizer DLL
         * must reject a schema-2.1 profile whose evidence source is invalid,
         * even when the resolved envelope hash is recomputed correctly. */
        {
            char invalid_cpu_profile[sizeof(o4_cpu_profile)];
            size_t invalid_resolved_length = 0u;
            uint64_t invalid_hash;
            memcpy(invalid_cpu_profile, o4_cpu_profile,
                sizeof(o4_cpu_profile));
            assert(replace_once(invalid_cpu_profile, "vendor_published",
                "invalid_source__"));
            invalid_hash = o4_test_composition_hash(o4_family_profile,
                sizeof(o4_family_profile) - 1u,
                (const uint8_t*)invalid_cpu_profile,
                sizeof(o4_cpu_profile) - 1u);
            assert(oir_target_profile_artifact_write_resolved(profile_bytes,
                sizeof(profile_bytes), OCC_STAGE_OCC_HOST, 55u,
                o4_family_profile, sizeof(o4_family_profile) - 1u,
                (const uint8_t*)invalid_cpu_profile,
                sizeof(o4_cpu_profile) - 1u, invalid_hash,
                &invalid_resolved_length) == OIR_TARGET_PROFILE_ARTIFACT_OK);
            inputs[2].bytes = profile_bytes;
            inputs[2].length = invalid_resolved_length;
            memset(&result, 0, sizeof(result));
            result.struct_size = (uint32_t)sizeof(result);
            assert(stage->process(&invocation, &result) ==
                OCC_MODULE_STATUS_INVALID_INVOCATION);
        }
    }

    occ_diagnostics_destroy(&diagnostics);
    puts("Optimizer Target Profile independent parser checks passed.");
    return 0;
}
