#include "native_profile.h"
#include "target_profile_parser.h"
#include "target_profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    OccCpuInfo cpu;
    OccTargetProfile* profile;
    char message[256];
    char path[4096];
    if (argc != 3) return 2;
    memset(&cpu,0,sizeof(cpu));
    cpu.architecture=OCC_CPU_ARCH_X86_64;
    cpu.identity_available=1u;
    cpu.feature_data_available=1u;
    (void)snprintf(cpu.vendor,sizeof(cpu.vendor),"GenuineIntel");
    (void)snprintf(cpu.brand,sizeof(cpu.brand),"Synthetic x86_64 Test CPU");
    cpu.family=6u; cpu.model=0x9eu; cpu.stepping=1u;
    cpu.physical_core_count=4u; cpu.logical_processor_count=8u;
    cpu.feature_flags=OCC_CPU_FEATURE_SSE2|OCC_CPU_FEATURE_AVX|OCC_CPU_FEATURE_AVX2;
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
    { int n=snprintf(path,sizeof(path),"%s/native.target",argv[1]); if(n<0||(size_t)n>=sizeof(path)) return 1; }
    profile=(OccTargetProfile*)malloc(sizeof(*profile));
    if (!profile) return 1;
    if (!occ_target_profile_load(path,profile,message,sizeof(message))) {
        fprintf(stderr,"%s\n",message); free(profile); return 1;
    }
    if (strcmp(profile->profile_id,"native")!=0 ||
        profile->profile_kind!=OCC_TARGET_PROFILE_FAMILY ||
        profile->devices[0].core_count!=4u ||
        profile->devices[0].vector_width_bits!=128u ||
        profile->devices[0].predicate_register_count!=0u ||
        profile->devices[0].isa_extension_count!=1u ||
        strcmp(profile->devices[0].isa_extensions[0],"sse2")!=0) {
        free(profile); return 1;
    }
    free(profile);
    (void)snprintf(cpu.brand,sizeof(cpu.brand),"Changed CPU identity");
    if (occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) return 1;
    return 0;
}