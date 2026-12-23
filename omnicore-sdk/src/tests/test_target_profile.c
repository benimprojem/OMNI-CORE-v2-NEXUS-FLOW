#include "target_profile_parser.h"

#include <stdio.h>
#include <string.h>

static const char* valid_descriptor =
    "[target_info]\n"
    "schema_major = 2\n"
    "schema_minor = 0\n"
    "profile_id = \"Test64\"\n"
    "profile_kind = \"family\"\n"
    "os = \"test_os\"\n"
    "runtime = \"test_runtime\"\n"
    "package_format = \"test_pkg\"\n"
    "abi = \"test_abi\"\n"
    "binary_format = \"test_bin\"\n"
    "entry_point = \"main\"\n"
    "stack_alignment_bytes = 16\n"
    "\n"
    "[cpu]\n"
    "id = \"cpu0\"\n"
    "kind = \"cpu\"\n"
    "architecture = \"x86_64\"\n"
    "isa_profile = \"test64\"\n"
    "word_size_bits = 64\n"
    "address_size_bits = 64\n"
    "endian = \"little\"\n"
    "general_register_count = 16\n"
    "atomic_widths = 8,16,32,64\n"
    "fp_formats = fp32,fp64\n"
    "features = atomics,hardware_float\n"
    "isa_extensions = sse,sse2\n";

static const char* cpu_implementation_identity_schema20 =
    "[target_info]\n"
    "schema_major = 2\n"
    "schema_minor = 0\n"
    "profile_id = \"TestCPUIdentity\"\n"
    "profile_kind = \"cpu_implementation\"\n"
    "[cpu]\n"
    "id = \"cpu0\"\n"
    "kind = \"cpu\"\n"
    "vendor = \"TestVendor\"\n"
    "model = \"TestCore\"\n"
    "architecture = \"x86_64\"\n"
    "isa_profile = \"test64\"\n"
    "word_size_bits = 64\n"
    "address_size_bits = 64\n"
    "endian = \"little\"\n"
    "general_register_count = 16\n"
    "atomic_widths = 8,16,32,64\n"
    "fp_formats = fp32,fp64\n"
    "features = atomics,hardware_float\n"
    "isa_extensions = sse,sse2\n";

static const char* cpu_implementation_schema22 =
    "[target_info]\n"
    "schema_major = 2\n"
    "schema_minor = 2\n"
    "profile_id = \"TestCPU\"\n"
    "profile_kind = \"cpu_implementation\"\n"
    "\n"
    "[cpu]\n"
    "id = \"cpu0\"\n"
    "kind = \"cpu\"\n"
    "vendor = \"TestVendor\"\n"
    "model = \"TestCore\"\n"
    "architecture = \"x86_64\"\n"
    "isa_profile = \"test64\"\n"
    "word_size_bits = 64\n"
    "address_size_bits = 64\n"
    "endian = \"little\"\n"
    "general_register_count = 16\n"
    "atomic_widths = 8,16,32,64\n"
    "fp_formats = fp32,fp64\n"
    "features = atomics,hardware_float\n"
    "isa_extensions = sse,sse2\n"
    "issue_width = 4\n"
    "scheduling_complete = true\n"
    "[resources]\n"
    "resource_alu = 2\n"
    "resource_mul = 1\n"
    "[scheduling]\n"
    "opcode_1 = 1,1,alu\n"
    "opcode_16 = 1,1,alu+mul|alu\n"
    "\n"
    "[scheduling_evidence]\n"
    "issue_width = \"vendor_published|Test Architecture Manual|rev-1|CPU table 1|maximum instructions issued per cycle|instructions/cycle|integer dispatch domain|-\"\n"
    "resource_alu_capacity = \"vendor_published|Test Architecture Manual|rev-1|CPU table 2|integer execution capacity per cycle|operations/cycle|integer execution domain|-\"\n"
    "resource_mul_capacity = \"vendor_published|Test Architecture Manual|rev-1|CPU table 2|multiply execution capacity per cycle|operations/cycle|multiply execution domain|-\"\n"
    "opcode_1_latency = \"vendor_published|Test Optimization Guide|rev-1|Instruction row 1|result latency|cycles|integer pipeline|-\"\n"
    "opcode_1_initiation_interval = \"vendor_published|Test Optimization Guide|rev-1|Instruction row 1|minimum independent issue interval|cycles|integer pipeline|-\"\n"
    "opcode_1_eligibility = \"vendor_published|Test Optimization Guide|rev-1|Instruction row 1|eligible execution resource alternatives|resource IDs|integer pipeline|-\"\n"
    "opcode_16_latency = \"independently_measured|Test measurement|dataset-1|run 42|result latency|cycles|integer pipeline|sample fixture only\"\n"
    "opcode_16_initiation_interval = \"independently_measured|Test measurement|dataset-1|run 42|minimum independent issue interval|cycles|integer pipeline|sample fixture only\"\n"
    "opcode_16_eligibility = \"independently_measured|Test Optimization Guide|rev-1|Instruction row 16|eligible execution resource alternatives|resource IDs|integer pipeline|sample fixture only\"\n";

static int write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "w");
    int ok;
    if (!file) return 0;
    ok = fputs(text, file) >= 0;
    if (fclose(file) != 0) ok = 0;
    return ok;
}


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

static int remove_line(char* text, const char* prefix) {
    char* start;
    char* end;
    if (!text || !prefix || !(start = strstr(text, prefix))) return 0;
    end = strchr(start, '\n');
    if (!end) return 0;
    memmove(start, end + 1, strlen(end + 1) + 1u);
    return 1;
}

static int expect_rejected(const char* path, const char* text) {
    static OccTargetProfile profile;
    char error[256];
    if (!write_text(path, text)) {
        fprintf(stderr, "Could not write test descriptor: %s\n", path);
        return 0;
    }
    if (occ_target_profile_load(path, &profile, error, sizeof(error))) {
        fprintf(stderr, "Malformed descriptor was accepted: %s\n", error);
        return 0;
    }
    return 1;
}

int main(int argc, char** argv) {
    OccTargetProfile profile;
    char error[256];
    char duplicate_list[2048];
    char empty_list[2048];
    char duplicate_section[2048];
    char exact_machine[2048];
    char unsupported_minor[2048];
    char numeric_overflow[2048];
    char malformed_string[2048];
    char unsupported_cpu_kind[2048];
    char schema_22[4096];
    char obsolete_schema21[4096];
    char incomplete_schedule[4096];
    char unknown_execution_resource[4096];
    char todo_placeholder[2048];
    char zero_latency[4096];
    char zero_capacity[4096];
    char zero_issue_width[4096];
    char incomplete_marker[4096];
    char too_wide[4096];
    char too_capacity[4096];
    char too_latency[4096];
    char missing_evidence[4096];
    char bad_evidence_source[4096];
    char placeholder_evidence[4096];

    if (argc != 3) {
        fprintf(stderr, "Usage: test_target_profile <known-good-profile> <temp-file>\n");
        return 2;
    }

    if (!occ_target_profile_load(argv[1], &profile, error, sizeof(error))) {
        fprintf(stderr, "Known-good profile failed: %s\n", error);
        return 1;
    }
    if (profile.schema_major != OCC_TARGET_PROFILE_SCHEMA_MAJOR ||
        profile.device_count != 1u ||
        profile.devices[0].kind != OCC_TARGET_DEVICE_CPU) {
        fprintf(stderr, "Known-good profile produced unexpected normalized data.\n");
        return 1;
    }

    if (!write_text(argv[2], cpu_implementation_identity_schema20) ||
        !occ_target_profile_load(argv[2], &profile, error, sizeof(error)) ||
        profile.profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        profile.schema_minor != 0u || profile.devices[0].scheduling_complete != 0u ||
        profile.devices[0].execution_resource_count != 0u) {
        fprintf(stderr, "Identity-only CPU Profile 2.0 compatibility descriptor failed: %s\\n", error);
        return 1;
    }

    if (!write_text(argv[2], valid_descriptor) ||
        !occ_target_profile_load(argv[2], &profile, error, sizeof(error))) {
        fprintf(stderr, "Explicit schema_minor=0 descriptor failed: %s\n", error);
        return 1;
    }

    (void)snprintf(schema_22, sizeof(schema_22), "%s",
        cpu_implementation_schema22);
    if (!write_text(argv[2], schema_22) ||
        !occ_target_profile_load(argv[2], &profile, error, sizeof(error)) ||
        profile.schema_minor != 2u || profile.profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        profile.devices[0].issue_width != 4u ||
        profile.devices[0].execution_resource_count != 2u ||
        profile.devices[0].opcode_cost_count != 2u ||
        profile.devices[0].opcode_costs[1].alternative_count != 2u ||
        profile.devices[0].opcode_costs[1].alternatives[0].resource_count != 1u ||
        profile.devices[0].opcode_costs[1].alternatives[1].resource_count != 2u ||
        profile.evidence_record_count != 9u ||
        profile.evidence_text_pool_size == 0u) {
        fprintf(stderr, "Target CPU Profile 2.2 evidence descriptor failed: %s\\n", error);
        return 1;
    }

    (void)snprintf(obsolete_schema21, sizeof(obsolete_schema21), "%s",
        cpu_implementation_schema22);
    if (!replace_once(obsolete_schema21, "schema_minor = 2", "schema_minor = 1") ||
        !expect_rejected(argv[2], obsolete_schema21)) return 1;

    (void)snprintf(incomplete_schedule, sizeof(incomplete_schedule), "%s", valid_descriptor);
    {
        char* p = strstr(incomplete_schedule, "schema_minor = 0");
        if (!p) return 1;
        memcpy(p, "schema_minor = 1", strlen("schema_minor = 1"));
    }
    if (!expect_rejected(argv[2], incomplete_schedule)) return 1;

    (void)snprintf(unknown_execution_resource, sizeof(unknown_execution_resource), "%s", schema_22);
    {
        char* p = strstr(unknown_execution_resource, "opcode_1 = 1,1,alu");
        if (!p) return 1;
        memcpy(p, "opcode_1 = 1,1,bad", strlen("opcode_1 = 1,1,bad"));
    }
    if (!expect_rejected(argv[2], unknown_execution_resource)) return 1;

    (void)snprintf(zero_latency, sizeof(zero_latency), "%s", schema_22);
    {
        char* p = strstr(zero_latency, "opcode_16 = 1,1,alu");
        if (!p) return 1;
        memcpy(p, "opcode_16 = 0,1,alu", strlen("opcode_16 = 0,1,alu"));
    }
    if (!expect_rejected(argv[2], zero_latency)) return 1;

    (void)snprintf(zero_capacity, sizeof(zero_capacity), "%s", schema_22);
    {
        char* p = strstr(zero_capacity, "resource_alu = 2");
        if (!p) return 1;
        memcpy(p, "resource_alu = 0", strlen("resource_alu = 0"));
    }
    if (!expect_rejected(argv[2], zero_capacity)) return 1;

    (void)snprintf(zero_issue_width, sizeof(zero_issue_width), "%s", schema_22);
    {
        char* p = strstr(zero_issue_width, "issue_width = 4");
        if (!p) return 1;
        memcpy(p, "issue_width = 0", strlen("issue_width = 0"));
    }
    if (!expect_rejected(argv[2], zero_issue_width)) return 1;

    (void)snprintf(incomplete_marker, sizeof(incomplete_marker), "%s", schema_22);
    {
        char* p = strstr(incomplete_marker, "scheduling_complete = true");
        if (!p) return 1;
        {
            size_t old_length = strlen("scheduling_complete = true");
            size_t new_length = strlen("scheduling_complete = false");
            memmove(p + new_length, p + old_length, strlen(p + old_length) + 1u);
            memcpy(p, "scheduling_complete = false", new_length);
        }
    }
    if (!expect_rejected(argv[2], incomplete_marker)) return 1;

    (void)snprintf(too_wide, sizeof(too_wide), "%s", schema_22);
    {
        char* p = strstr(too_wide, "issue_width = 4");
        if (!p) return 1;
        {
            size_t old_length = strlen("issue_width = 4");
            size_t new_length = strlen("issue_width = 65");
            memmove(p + new_length, p + old_length, strlen(p + old_length) + 1u);
            memcpy(p, "issue_width = 65", new_length);
        }
    }
    if (!expect_rejected(argv[2], too_wide)) return 1;

    (void)snprintf(too_capacity, sizeof(too_capacity), "%s", schema_22);
    {
        char* p = strstr(too_capacity, "resource_alu = 2");
        if (!p) return 1;
        {
            size_t old_length = strlen("resource_alu = 2");
            size_t new_length = strlen("resource_alu = 65");
            memmove(p + new_length, p + old_length, strlen(p + old_length) + 1u);
            memcpy(p, "resource_alu = 65", new_length);
        }
    }
    if (!expect_rejected(argv[2], too_capacity)) return 1;

    (void)snprintf(too_latency, sizeof(too_latency), "%s", schema_22);
    {
        char* p = strstr(too_latency, "opcode_16 = 1,1,alu");
        if (!p) return 1;
        {
            size_t old_length = strlen("opcode_16 = 1,1,alu");
            size_t new_length = strlen("opcode_16 = 1000001,1,alu");
            memmove(p + new_length, p + old_length, strlen(p + old_length) + 1u);
            memcpy(p, "opcode_16 = 1000001,1,alu", new_length);
        }
    }
    if (!expect_rejected(argv[2], too_latency)) return 1;


    (void)snprintf(missing_evidence, sizeof(missing_evidence), "%s",
        cpu_implementation_schema22);
    {
        char* evidence_section = strstr(missing_evidence, "[scheduling_evidence]");
        if (!evidence_section || !remove_line(evidence_section, "resource_mul_capacity = ") ||
            !expect_rejected(argv[2], missing_evidence)) return 1;
    }

    (void)snprintf(bad_evidence_source, sizeof(bad_evidence_source), "%s",
        cpu_implementation_schema22);
    {
        char* p = strstr(bad_evidence_source, "issue_width = \"vendor_published");
        if (!p) return 1;
        memcpy(p + strlen("issue_width = \""), "unknown_source", 14u);
    }
    if (!expect_rejected(argv[2], bad_evidence_source)) return 1;

    (void)snprintf(placeholder_evidence, sizeof(placeholder_evidence), "%s",
        cpu_implementation_schema22);
    if (!replace_once(placeholder_evidence, "Test Architecture Manual", "-") ||
        !expect_rejected(argv[2], placeholder_evidence)) return 1;

    (void)snprintf(missing_evidence, sizeof(missing_evidence), "%s",
        cpu_implementation_schema22);
    (void)strcat(missing_evidence,
        "issue_width = \\"vendor_published|Duplicate|rev-1|table 1|duplicate fact|cycles|domain|-\"\n");
    if (!expect_rejected(argv[2], missing_evidence)) return 1;

    (void)snprintf(todo_placeholder, sizeof(todo_placeholder), "%s", valid_descriptor);
    {
        char* p = strstr(todo_placeholder, "profile_id = \"Test64\"");
        if (!p) return 1;
        {
            size_t old_length = strlen("profile_id = \"Test64\"");
            size_t new_length = strlen("profile_id = \"TODO\"");
            memmove(p + new_length, p + old_length, strlen(p + old_length) + 1u);
            memcpy(p, "profile_id = \"TODO\"", new_length);
        }
    }
    if (!expect_rejected(argv[2], todo_placeholder)) return 1;

    (void)snprintf(duplicate_list, sizeof(duplicate_list), "%s",
        valid_descriptor);
    {
        char* p = strstr(duplicate_list, "isa_extensions = sse,sse2");
        if (!p) return 1;
        (void)strcpy(p, "isa_extensions = sse,sse\n");
    }
    if (!expect_rejected(argv[2], duplicate_list)) return 1;

    (void)snprintf(empty_list, sizeof(empty_list), "%s", valid_descriptor);
    {
        char* p = strstr(empty_list, "isa_extensions = sse,sse2");
        if (!p) return 1;
        (void)strcpy(p, "isa_extensions = sse,,sse2\n");
    }
    if (!expect_rejected(argv[2], empty_list)) return 1;

    (void)snprintf(duplicate_section, sizeof(duplicate_section), "%s[cpu]\n",
        valid_descriptor);
    if (!expect_rejected(argv[2], duplicate_section)) return 1;

    (void)snprintf(exact_machine, sizeof(exact_machine), "%s",
        valid_descriptor);
    {
        char* p = strstr(exact_machine, "profile_kind = \"family\"");
        if (!p) return 1;
        (void)strcpy(p, "profile_kind = \"exact_machine\"\n");
    }
    if (!expect_rejected(argv[2], exact_machine)) return 1;

    (void)snprintf(unsupported_minor, sizeof(unsupported_minor), "%s",
        valid_descriptor);
    {
        char* p = strstr(unsupported_minor, "schema_minor = 0");
        if (!p) return 1;
        (void)memcpy(p, "schema_minor = 2", strlen("schema_minor = 2"));
    }
    if (!expect_rejected(argv[2], unsupported_minor)) return 1;

    (void)snprintf(numeric_overflow, sizeof(numeric_overflow), "%s",
        valid_descriptor);
    {
        char* p = strstr(numeric_overflow, "stack_alignment_bytes = 16");
        if (!p) return 1;
        (void)strcpy(p, "stack_alignment_bytes = 4294967296\n");
    }
    if (!expect_rejected(argv[2], numeric_overflow)) return 1;

    (void)snprintf(malformed_string, sizeof(malformed_string), "%s",
        valid_descriptor);
    {
        char* p = strstr(malformed_string, "profile_id = \"Test64\"");
        if (!p) return 1;
        (void)strcpy(p, "profile_id = \"Test64\" trailing\n");
    }
    if (!expect_rejected(argv[2], malformed_string)) return 1;

    (void)snprintf(unsupported_cpu_kind, sizeof(unsupported_cpu_kind), "%s",
        valid_descriptor);
    {
        char* p = strstr(unsupported_cpu_kind, "kind = \"cpu\"");
        if (!p) return 1;
        (void)strcpy(p, "kind = \"gpu\"\n");
    }
    if (!expect_rejected(argv[2], unsupported_cpu_kind)) return 1;

    (void)remove(argv[2]);
    puts("Target profile parser checks passed.");
    return 0;
}
