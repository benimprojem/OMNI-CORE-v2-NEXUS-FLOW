#include "target_parser.h"
#include "target_profile_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int copy_target_field(char* destination, size_t capacity, const char* source) {
    size_t length;
    if (!destination || !source || capacity == 0u) return 0;
    length = strlen(source);
    if (length >= capacity) return 0;
    memcpy(destination, source, length + 1u);
    return 1;
}

static int map_abi(const char* name, TargetABI* abi) {
    if (!name || !abi) return 0;
    if (strcmp(name, "none") == 0) *abi = ABI_NONE;
    else if (strcmp(name, "baremetal") == 0) *abi = ABI_BAREMETAL;
    else if (strcmp(name, "ms_x64") == 0) *abi = ABI_WIN64;
    else if (strcmp(name, "sysv_amd64") == 0) *abi = ABI_SYSV;
    else if (strcmp(name, "ilp32") == 0) *abi = ABI_ILP32;
    else if (strcmp(name, "aapcs64") == 0) *abi = ABI_AAPCS64;
    else return 0;
    return 1;
}

static unsigned int map_isa_features(const OccTargetDevice* cpu) {
    unsigned int features = 0u;
    uint32_t i;
    for (i = 0u; i < cpu->isa_extension_count; ++i) {
        const char* ext = cpu->isa_extensions[i];
        if (strcmp(ext, "sse") == 0) features |= FEAT_SSE;
        else if (strcmp(ext, "sse2") == 0) features |= FEAT_SSE | FEAT_SSE2;
        else if (strcmp(ext, "sse3") == 0) features |= FEAT_SSE3;
        else if (strcmp(ext, "sse4.1") == 0 || strcmp(ext, "sse4.2") == 0)
            features |= FEAT_SSE4;
        else if (strcmp(ext, "avx") == 0) features |= FEAT_AVX;
        else if (strcmp(ext, "avx2") == 0) features |= FEAT_AVX2;
        else if (strcmp(ext, "avx512f") == 0) features |= FEAT_AVX512;
        else if (strcmp(ext, "neon") == 0) features |= FEAT_NEON;
    }
    return features;
}

int target_config_load(const char* path, TargetConfig* config,
                       char* error_message, size_t error_message_size) {
    OccTargetProfile* profile;
    const OccTargetDevice* cpu;
    if (error_message && error_message_size) error_message[0] = '\0';
    if (!path || !config) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size, "Target path or output config is null.");
        return 0;
    }
    profile = (OccTargetProfile*)malloc(sizeof(*profile));
    if (!profile) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size, "Target Profile allocation failed.");
        return 0;
    }
    if (!occ_target_profile_load(path, profile, error_message, error_message_size)) {
        free(profile);
        return 0;
    }
    if (profile->device_count != 1u || profile->devices[0].kind != OCC_TARGET_DEVICE_CPU) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size,
                "Current codegen adapter requires exactly one CPU device.");
        free(profile);
        return 0;
    }
    cpu = &profile->devices[0];
    memset(config, 0, sizeof(*config));
    if (!copy_target_field(config->identifier, sizeof(config->identifier), profile->profile_id) ||
        !copy_target_field(config->arch, sizeof(config->arch), cpu->architecture) ||
        !copy_target_field(config->os, sizeof(config->os), profile->os) ||
        !copy_target_field(config->format, sizeof(config->format), profile->binary_format) ||
        !copy_target_field(config->abi_name, sizeof(config->abi_name), profile->abi) ||
        !copy_target_field(config->endian, sizeof(config->endian),
            cpu->endian == OCC_TARGET_ENDIAN_LITTLE ? "little" :
            cpu->endian == OCC_TARGET_ENDIAN_BIG ? "big" : "unknown")) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size,
                "Target Profile field exceeds the current Codegen adapter capacity.");
        free(profile);
        return 0;
    }
    config->bits = cpu->word_size_bits;
    if (!map_abi(profile->abi, &config->abi)) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size, "Target Profile contains an unsupported ABI.");
        free(profile);
        return 0;
    }
    config->features = map_isa_features(cpu);
    config->stack_size = 4096u;
    free(profile);
    return 1;
}

int target_backend_check(const TargetConfig* config,
                         char* error_message, size_t error_message_size) {
    if (error_message && error_message_size) error_message[0] = '\0';
    if (!config) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size, "Target config is null.");
        return 0;
    }
    if (strcmp(config->arch, "x86_64") != 0 || config->bits != 64u) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size,
                "The current C backend supports only x86_64/64-bit targets (requested %s/%u).",
                config->arch, config->bits);
        return 0;
    }
    if (strcmp(config->os, "none") != 0 ||
        (config->abi != ABI_NONE && config->abi != ABI_BAREMETAL) ||
        strcmp(config->format, "raw") != 0) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size,
                "The current C backend supports only the bare-metal raw profile (requested OS=%s ABI=%s format=%s).",
                config->os, config->abi_name, config->format);
        return 0;
    }
    if (strcmp(config->endian, "little") != 0) {
        if (error_message && error_message_size)
            (void)snprintf(error_message, error_message_size,
                "The current C backend supports little-endian targets only.");
        return 0;
    }
    return 1;
}
