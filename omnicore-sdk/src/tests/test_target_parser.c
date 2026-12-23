#include "target_parser.h"
#include "target_profile_parser.h"

#include <stdio.h>
#include <string.h>

static const char* valid_minimal_descriptor =
    "[target_info]\n"
    "schema_major = 2\n"
    "schema_minor = 0\n"
    "profile_id = \"TestBareMetal64\"\n"
    "profile_kind = \"family\"\n"
    "os = \"none\"\n"
    "runtime = \"baremetal\"\n"
    "package_format = \"raw\"\n"
    "abi = \"baremetal\"\n"
    "binary_format = \"raw\"\n"
    "entry_point = \"_start\"\n"
    "stack_alignment_bytes = 16\n"
    "[cpu]\n"
    "id = \"cpu0\"\n"
    "kind = \"cpu\"\n"
    "architecture = \"x86_64\"\n"
    "isa_profile = \"x86-64\"\n"
    "word_size_bits = 64\n"
    "address_size_bits = 64\n"
    "endian = \"little\"\n"
    "general_register_count = 16\n"
    "atomic_widths = 8,16,32,64\n"
    "fp_formats = fp32,fp64\n"
    "features = atomics,hardware_float\n"
    "isa_extensions = sse,sse2,sse3,sse4.2\n";


static const char* valid_cpu_implementation_descriptor =
    "[target_info]\n"
    "schema_major = 2\n"
    "schema_minor = 0\n"
    "profile_id = \"TestCpuImpl\"\n"
    "profile_kind = \"cpu_implementation\"\n"
    "[cpu]\n"
    "id = \"cpu0\"\n"
    "kind = \"cpu\"\n"
    "vendor = \"ExampleVendor\"\n"
    "model = \"ExampleCore\"\n"
    "architecture = \"x86_64\"\n"
    "isa_profile = \"x86-64\"\n"
    "word_size_bits = 64\n"
    "address_size_bits = 64\n"
    "endian = \"little\"\n"
    "general_register_count = 16\n"
    "atomic_widths = 8,16,32,64\n"
    "fp_formats = fp32,fp64\n"
    "features = atomics,hardware_float\n"
    "isa_extensions = sse,sse2,sse3,ssse3,sse4.1,sse4.2,avx,avx2\n";

static int test_cpu_implementation_profile(const char* family_path) {
    OccTargetProfile profile;
    OccTargetProfile family;
    OccTargetProfile incompatible;
    char error[256];
    static const char* missing_vendor =
        "[target_info]\n"
        "schema_major = 2\n"
        "schema_minor = 0\n"
        "profile_id = \"MissingVendor\"\n"
        "profile_kind = \"cpu_implementation\"\n"
        "[cpu]\n"
        "id = \"cpu0\"\n"
        "kind = \"cpu\"\n"
        "model = \"ExampleCore\"\n"
        "architecture = \"x86_64\"\n"
        "isa_profile = \"x86-64\"\n"
        "word_size_bits = 64\n"
        "address_size_bits = 64\n"
        "endian = \"little\"\n"
        "general_register_count = 16\n"
        "atomic_widths = 8,16,32,64\n"
        "fp_formats = fp32,fp64\n"
        "features = atomics,hardware_float\n"
        "isa_extensions = sse,sse2\n";
    if (!occ_target_profile_parse_text((const uint8_t*)valid_cpu_implementation_descriptor,
            strlen(valid_cpu_implementation_descriptor), &profile, error, sizeof(error))) {
        fprintf(stderr, "Valid CPU implementation profile rejected: %s\n", error);
        return 0;
    }
    if (profile.profile_kind != OCC_TARGET_PROFILE_CPU_IMPLEMENTATION ||
        strcmp(profile.devices[0].vendor, "ExampleVendor") != 0 ||
        strcmp(profile.devices[0].model, "ExampleCore") != 0 ||
        profile.devices[0].scheduling_complete != 0u) {
        fprintf(stderr, "CPU implementation profile identity or incomplete scheduling state was not preserved.\n");
        return 0;
    }
    {
        char schema21[sizeof(valid_cpu_implementation_descriptor)];
        char* minor;
        strcpy(schema21, valid_cpu_implementation_descriptor);
        minor = strstr(schema21, "schema_minor = 0");
        if (!minor) return 0;
        minor[strlen("schema_minor = ")] = '1';
        if (occ_target_profile_parse_text((const uint8_t*)schema21, strlen(schema21),
                &incompatible, error, sizeof(error))) {
            fprintf(stderr, "CPU schema 2.1 was accepted without evidence support.\\n");
            return 0;
        }
    }
    if (!occ_target_profile_load(family_path, &family, error, sizeof(error))) {
        fprintf(stderr, "Could not load family profile for compatibility test: %s\n", error);
        return 0;
    }
    if (occ_target_profile_validate_compatibility(&family, &profile, error, sizeof(error)) != OCC_TARGET_PROFILE_OK) {
        fprintf(stderr, "Compatible family/CPU profiles were rejected: %s\n", error);
        return 0;
    }
    incompatible = profile;
    strcpy(incompatible.devices[0].architecture, "aarch64");
    if (occ_target_profile_validate_compatibility(&family, &incompatible, error, sizeof(error)) != OCC_TARGET_PROFILE_INCOMPATIBLE) {
        fprintf(stderr, "Architecture-incompatible CPU profile was accepted.\n");
        return 0;
    }
    incompatible = profile;
    incompatible.devices[0].isa_extension_count = 1u;
    if (occ_target_profile_validate_compatibility(&family, &incompatible, error, sizeof(error)) != OCC_TARGET_PROFILE_INCOMPATIBLE) {
        fprintf(stderr, "CPU profile missing family ISA extensions was accepted.\n");
        return 0;
    }
    incompatible = family;
    strcpy(incompatible.abi, "unknown_abi");
    if (occ_target_profile_validate_compatibility(&incompatible, &profile, error, sizeof(error)) != OCC_TARGET_PROFILE_INCOMPATIBLE) {
        fprintf(stderr, "Unknown family ABI was accepted.\n");
        return 0;
    }
    if (occ_target_profile_parse_text((const uint8_t*)missing_vendor,
            strlen(missing_vendor), &profile, error, sizeof(error))) {
        fprintf(stderr, "CPU implementation profile without vendor identity was accepted.\n");
        return 0;
    }
    return 1;
}

static int write_text(const char* path, const char* text) {
    FILE* file = fopen(path, "wb");
    size_t length;
    int ok;
    if (!file) return 0;
    length = strlen(text);
    ok = fwrite(text, 1u, length, file) == length;
    if (fclose(file) != 0) ok = 0;
    return ok;
}

static int expect_invalid_text(const char* path, const char* text, const char* label) {
    TargetConfig config;
    char error[256];
    if (!write_text(path, text)) {
        fprintf(stderr, "Could not write fixture for %s.\n", label);
        return 0;
    }
    if (target_config_load(path, &config, error, sizeof(error))) {
        fprintf(stderr, "Invalid unified Target Profile accepted (%s).\n", label);
        return 0;
    }
    return 1;
}

static int expect_valid_target(const char* path, const char* identifier,
    const char* arch, const char* os, unsigned int bits, TargetABI abi,
    const char* format, int backend_supported) {
    TargetConfig config;
    char error[256];
    int supported;
    if (!target_config_load(path, &config, error, sizeof(error))) {
        fprintf(stderr, "Expected valid Target Profile %s: %s\n", path, error);
        return 0;
    }
    if (strcmp(config.identifier, identifier) != 0 ||
        strcmp(config.arch, arch) != 0 || strcmp(config.os, os) != 0 ||
        config.bits != bits || config.abi != abi ||
        strcmp(config.format, format) != 0) {
        fprintf(stderr, "Mapped target fields do not match expectations: %s\n", path);
        return 0;
    }
    supported = target_backend_check(&config, error, sizeof(error));
    if (supported != backend_supported) {
        fprintf(stderr, "Unexpected backend support result for %s: %s\n", path, error);
        return 0;
    }
    return 1;
}

static int test_invalid_profiles(const char* path) {
    static const char* unknown_section = "[unknown_section]\nkey = \"value\"\n";
    static const char* unknown_key = "[target_info]\nunknown_key = \"value\"\n";
    static const char* duplicate_key =
        "[target_info]\nschema_major = 2\nschema_major = 2\n";
    static const char* unsupported_schema =
        "[target_info]\nschema_major = 9\n";
    static const char* missing_cpu =
        "[target_info]\nschema_major = 2\n";
    if (!expect_invalid_text(path, unknown_section, "unknown section")) return 0;
    if (!expect_invalid_text(path, unknown_key, "unknown key")) return 0;
    if (!expect_invalid_text(path, duplicate_key, "duplicate key")) return 0;
    if (!expect_invalid_text(path, unsupported_schema, "unsupported schema")) return 0;
    if (!expect_invalid_text(path, missing_cpu, "missing CPU metadata")) return 0;

    if (!write_text(path, valid_minimal_descriptor)) return 0;
    {
        FILE* file = fopen(path, "ab");
        char oversized_line[600];
        int ok;
        if (!file) return 0;
        memset(oversized_line, 'X', sizeof(oversized_line));
        ok = fwrite(oversized_line, 1u, sizeof(oversized_line), file) == sizeof(oversized_line);
        if (fclose(file) != 0) ok = 0;
        if (!ok) return 0;
    }
    {
        TargetConfig config;
        char error[256];
        if (target_config_load(path, &config, error, sizeof(error))) {
            fprintf(stderr, "Overlong unified profile line was accepted.\n");
            return 0;
        }
    }
    return 1;
}

int main(int argc, char** argv) {
    if (argc != 7) {
        fprintf(stderr, "Usage: test_target_parser <baremetal> <linux> <windows> <macos-aarch64> <riscv> <temporary-profile>\n");
        return 1;
    }
    if (!expect_valid_target(argv[1], "BareMetal64", "x86_64", "none", 64u, ABI_BAREMETAL, "raw", 1)) return 2;
    if (!expect_valid_target(argv[2], "Linux64", "x86_64", "linux", 64u, ABI_SYSV, "elf", 0)) return 3;
    if (!expect_valid_target(argv[3], "Win64", "x86_64", "windows", 64u, ABI_WIN64, "pe", 0)) return 4;
    if (!expect_valid_target(argv[4], "macOS_AArch64", "aarch64", "macos", 64u, ABI_AAPCS64, "macho", 0)) return 5;
    if (!expect_valid_target(argv[5], "RV32IMC", "riscv32", "none", 32u, ABI_ILP32, "bin", 0)) return 6;
    if (!test_invalid_profiles(argv[6])) return 7;
    if (!test_cpu_implementation_profile(argv[2])) return 9;
    {
        char missing_path[1024];
        int length = snprintf(missing_path, sizeof(missing_path), "%s.missing", argv[6]);
        TargetConfig config;
        char error[256];
        if (length < 0 || (size_t)length >= sizeof(missing_path)) return 8;
        (void)remove(missing_path);
        if (target_config_load(missing_path, &config, error, sizeof(error))) return 8;
    }
    return 0;
}
