#include "cpu_detect.h"
#include <assert.h>
#include <string.h>

int main(void) {
    OccCpuInfo info;
    OccCpuInfo synthetic;
    OccCpuDatabaseMatch match;
    OccCpuStatus detect_status = occ_cpu_detect(&info);
    OccCpuDatabaseStatus database_status;

    assert(detect_status == OCC_CPU_STATUS_OK ||
        detect_status == OCC_CPU_STATUS_PARTIAL);
    assert(info.architecture != OCC_CPU_ARCH_UNKNOWN);
    assert(info.identity_available != 0u);
    assert(info.vendor[0] != '\0');
    assert(info.logical_processor_count > 0u);
    assert(occ_cpu_detect(NULL) == OCC_CPU_STATUS_INVALID_ARGUMENT);

    database_status = occ_cpu_database_resolve(&info, &match);
    assert(database_status == OCC_CPU_DATABASE_MATCH ||
        database_status == OCC_CPU_DATABASE_UNKNOWN);
    assert(match.profile_id[0] != '\0');
    assert(match.scheduling_profile_available == 0u);
    assert(occ_cpu_database_resolve(NULL, &match) ==
        OCC_CPU_DATABASE_INVALID_ARGUMENT);
    assert(occ_cpu_supports(&info, 0u) == 0);

    memset(&synthetic, 0, sizeof(synthetic));
    memcpy(synthetic.vendor, "GenuineIntel", sizeof("GenuineIntel"));
    synthetic.family = 6u;
    synthetic.model = 0x9eu;
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_MATCH);
    assert(strcmp(match.microarchitecture, "KabyLake") == 0);
    assert(strcmp(match.profile_id, "Intel_KabyLake") == 0);
    assert(match.matched != 0u);
    assert(match.scheduling_profile_available == 0u);

    memcpy(synthetic.vendor, "UnknownVendor", sizeof("UnknownVendor"));
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_UNKNOWN);
    assert(strcmp(match.profile_id, "generic") == 0);
    assert(match.matched == 0u);
    return 0;
}
