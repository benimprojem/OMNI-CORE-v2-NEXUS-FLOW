#include "cpu_detect.h"
#include <assert.h>
int main(void){
 OccCpuInfo info;OccCpuDatabaseMatch match;OccCpuStatus s=occ_cpu_detect(&info);OccCpuDatabaseStatus d;
 assert(s==OCC_CPU_STATUS_OK||s==OCC_CPU_STATUS_PARTIAL);assert(info.architecture!=OCC_CPU_ARCH_UNKNOWN);
 assert(info.identity_available&&info.vendor[0]);assert(info.logical_processor_count>0u);
 assert(occ_cpu_detect(0)==OCC_CPU_STATUS_INVALID_ARGUMENT);
 d=occ_cpu_database_resolve(&info,&match);assert(d==OCC_CPU_DATABASE_MATCH||d==OCC_CPU_DATABASE_UNKNOWN);
 assert(match.profile_id[0]);assert(!match.scheduling_profile_available);
 assert(occ_cpu_database_resolve(0,&match)==OCC_CPU_DATABASE_INVALID_ARGUMENT);
 assert(!occ_cpu_supports(&info,0u));return 0;
}
