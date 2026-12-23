#include "cpu_detect.h"
#include <string.h>
typedef struct CpuIdentityEntry { const char* vendor; uint32_t family,model; const char* uarch; const char* profile; } CpuIdentityEntry;
/* Identity classification only. Performance/scheduling facts are deliberately absent. */
static const CpuIdentityEntry entries[]={
 {"GenuineIntel",6u,0x8eu,"KabyLake","Intel_KabyLake"},
 {"GenuineIntel",6u,0x9eu,"KabyLake","Intel_KabyLake"}
};
static void put(char* d,size_t cap,const char* s){size_t n;if(!d||!cap)return;d[0]=0;if(!s)return;n=strlen(s);if(n>=cap)n=cap-1u;memcpy(d,s,n);d[n]=0;}
OccCpuDatabaseStatus occ_cpu_database_resolve(const OccCpuInfo* info,OccCpuDatabaseMatch* out){
 size_t i;if(!info||!out)return OCC_CPU_DATABASE_INVALID_ARGUMENT;memset(out,0,sizeof(*out));
 put(out->microarchitecture,sizeof(out->microarchitecture),"Unknown");put(out->profile_id,sizeof(out->profile_id),"generic");out->database_revision=1u;
 for(i=0;i<sizeof(entries)/sizeof(entries[0]);i++)if(strcmp(info->vendor,entries[i].vendor)==0&&info->family==entries[i].family&&info->model==entries[i].model){
  put(out->microarchitecture,sizeof(out->microarchitecture),entries[i].uarch);put(out->profile_id,sizeof(out->profile_id),entries[i].profile);out->matched=1u;out->scheduling_profile_available=0u;return OCC_CPU_DATABASE_MATCH;
 }
 return OCC_CPU_DATABASE_UNKNOWN;
}
