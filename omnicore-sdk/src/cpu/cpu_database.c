#include "cpu_detect.h"

#include <string.h>
#include <ctype.h>

typedef struct OccCpuIdentityEntry {
    const char* vendor;
    uint32_t family;
    uint32_t model;
    const char* microarchitecture;
    const char* profile_id;
    const char* brand_token;
    uint8_t scheduling_profile_available;
} OccCpuIdentityEntry;

/* Exact SKU mappings precede family/model fallbacks. Brand tokens are
 * boundary-checked so i7-7700 does not match i7-7700K or another SKU. */
static const OccCpuIdentityEntry g_cpu_identity_database[] = {
    { "GenuineIntel", 6u, 0x9eu, "KabyLake", "Intel_Core_i7_7700", "i7-7700", 0u },
    { "GenuineIntel", 6u, 0x9eu, "KabyLake", "Intel_Core_i5_7300HQ", "i5-7300HQ", 0u },
    { "GenuineIntel", 6u, 0x8eu, "KabyLake", "Intel_KabyLake", NULL, 0u },
    { "GenuineIntel", 6u, 0x9eu, "KabyLake", "Intel_KabyLake", NULL, 0u }
};

static int brand_token_matches(const char* brand, const char* token) {
    size_t token_length;
    const char* p;
    if (!brand || !token || !token[0]) return 0;
    token_length = strlen(token);
    for (p = brand; *p; ++p) {
        size_t i;
        if (p != brand && (isalnum((unsigned char)p[-1]) || p[-1] == '-'))
            continue;
        for (i = 0u; i < token_length && p[i] &&
                tolower((unsigned char)p[i]) == tolower((unsigned char)token[i]); ++i) {}
        if (i == token_length &&
            (!p[i] || (!isalnum((unsigned char)p[i]) && p[i] != '-')))
            return 1;
    }
    return 0;
}

static void copy_field(char* destination, size_t capacity, const char* source) {
    size_t length;
    if (!destination || capacity == 0u) return;
    destination[0] = '\0';
    if (!source) return;
    length = strlen(source);
    if (length >= capacity) length = capacity - 1u;
    memcpy(destination, source, length);
    destination[length] = '\0';
}

OccCpuDatabaseStatus occ_cpu_database_resolve(
    const OccCpuInfo* info,
    OccCpuDatabaseMatch* out_match
) {
    size_t i;

    if (!info || !out_match ||
        !memchr(info->vendor, '\\0', sizeof(info->vendor)) ||
        !memchr(info->brand, '\\0', sizeof(info->brand)))
        return OCC_CPU_DATABASE_INVALID_ARGUMENT;
    memset(out_match, 0, sizeof(*out_match));
    copy_field(out_match->microarchitecture,
        sizeof(out_match->microarchitecture), "Unknown");
    copy_field(out_match->profile_id, sizeof(out_match->profile_id), "generic");
    out_match->database_revision = 2u;

    for (i = 0u; i < sizeof(g_cpu_identity_database) /
        sizeof(g_cpu_identity_database[0]); ++i) {
        const OccCpuIdentityEntry* entry = &g_cpu_identity_database[i];
        if (strcmp(info->vendor, entry->vendor) == 0 &&
            info->family == entry->family &&
            info->model == entry->model &&
            (!entry->brand_token || brand_token_matches(info->brand, entry->brand_token))) {
            copy_field(out_match->microarchitecture,
                sizeof(out_match->microarchitecture), entry->microarchitecture);
            copy_field(out_match->profile_id,
                sizeof(out_match->profile_id), entry->profile_id);
            out_match->matched = 1u;
            out_match->scheduling_profile_available = entry->scheduling_profile_available;
            return OCC_CPU_DATABASE_MATCH;
        }
    }
    return OCC_CPU_DATABASE_UNKNOWN;
}
