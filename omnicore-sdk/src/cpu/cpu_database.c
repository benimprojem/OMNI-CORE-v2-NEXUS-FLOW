#include "cpu_detect.h"

#include <string.h>

typedef struct OccCpuIdentityEntry {
    const char* vendor;
    uint32_t family;
    uint32_t model;
    const char* microarchitecture;
    const char* profile_id;
    uint8_t scheduling_profile_available;
} OccCpuIdentityEntry;

/* Identity classification only. Performance/scheduling facts are absent. */
static const OccCpuIdentityEntry g_cpu_identity_database[] = {
    { "GenuineIntel", 6u, 0x8eu, "KabyLake", "Intel_KabyLake", 0u },
    { "GenuineIntel", 6u, 0x9eu, "KabyLake", "Intel_KabyLake", 0u }
};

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

    if (!info || !out_match) return OCC_CPU_DATABASE_INVALID_ARGUMENT;
    memset(out_match, 0, sizeof(*out_match));
    copy_field(out_match->microarchitecture,
        sizeof(out_match->microarchitecture), "Unknown");
    copy_field(out_match->profile_id, sizeof(out_match->profile_id), "generic");
    out_match->database_revision = 1u;

    for (i = 0u; i < sizeof(g_cpu_identity_database) /
        sizeof(g_cpu_identity_database[0]); ++i) {
        const OccCpuIdentityEntry* entry = &g_cpu_identity_database[i];
        if (strcmp(info->vendor, entry->vendor) == 0 &&
            info->family == entry->family &&
            info->model == entry->model) {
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
