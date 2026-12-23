#include "cpu_detect.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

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
    (void)snprintf(synthetic.brand, sizeof(synthetic.brand),
        "%s", "Intel(R) Core(TM) i7-7700 CPU @ 3.60GHz");
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_MATCH);
    assert(strcmp(match.microarchitecture, "KabyLake") == 0);
    assert(strcmp(match.profile_id, "Intel_Core_i7_7700") == 0);
    assert(match.database_revision == 2u);
    assert(match.matched != 0u);
    /* Profile exists, but automatic O4 activation remains disabled until
     * the consolidated runtime validation gate is passed. */
    assert(match.scheduling_profile_available == 0u);

    (void)snprintf(synthetic.brand, sizeof(synthetic.brand),
        "%s", "Intel(R) Core(TM) i5-7300HQ CPU @ 2.50GHz");
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_MATCH);
    assert(strcmp(match.profile_id, "Intel_Core_i5_7300HQ") == 0);
    assert(match.scheduling_profile_available == 0u);

    (void)snprintf(synthetic.brand, sizeof(synthetic.brand),
        "%s", "Intel(R) Core(TM) i7-7700K CPU @ 4.20GHz");
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_MATCH);
    assert(strcmp(match.profile_id, "Intel_KabyLake") == 0);
    assert(match.scheduling_profile_available == 0u);

    synthetic.brand[0] = '\\0';
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_MATCH);
    assert(strcmp(match.profile_id, "Intel_KabyLake") == 0);
    assert(match.scheduling_profile_available == 0u);

    memcpy(synthetic.vendor, "UnknownVendor", sizeof("UnknownVendor"));
    assert(occ_cpu_database_resolve(&synthetic, &match) ==
        OCC_CPU_DATABASE_UNKNOWN);
    assert(strcmp(match.profile_id, "generic") == 0);
    assert(match.matched == 0u);
    return 0;
}
