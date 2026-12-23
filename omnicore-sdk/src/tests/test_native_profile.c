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
    char answer_path[4096];
    int arm_target;
    const char* expected_extension;
    if (argc != 3) return 2;
    arm_target = strstr(argv[2],"AArch64") != NULL;
    expected_extension = arm_target ? "neon" : "sse2";
    memset(&cpu,0,sizeof(cpu));
    cpu.architecture=arm_target ? OCC_CPU_ARCH_ARM64 : OCC_CPU_ARCH_X86_64;
    cpu.identity_available=1u;
    cpu.feature_data_available=1u;
    (void)snprintf(cpu.vendor,sizeof(cpu.vendor),"%s",arm_target?"Apple":"GenuineIntel");
    (void)snprintf(cpu.brand,sizeof(cpu.brand),"%s",arm_target?"Synthetic AArch64 Test CPU":"Synthetic x86_64 Test CPU");
    cpu.family=6u; cpu.model=0x9eu; cpu.stepping=1u;
    cpu.physical_core_count=4u; cpu.logical_processor_count=8u;
    cpu.feature_flags=arm_target ? OCC_CPU_FEATURE_NEON :
        (OCC_CPU_FEATURE_SSE2|OCC_CPU_FEATURE_AVX|OCC_CPU_FEATURE_AVX2);
    { int n=snprintf(path,sizeof(path),"%s/native.target",argv[1]); if(n<0||(size_t)n>=sizeof(path)) return 1; }
    (void)remove(path);
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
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
        profile->devices[0].vector_register_count!=(arm_target?32u:16u) ||
        profile->devices[0].isa_extension_count!=1u ||
        strcmp(profile->devices[0].isa_extensions[0],expected_extension)!=0) {
        free(profile); return 1;
    }
    free(profile);
    (void)snprintf(cpu.brand,sizeof(cpu.brand),"Changed CPU identity");
    if (occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) return 1;
    (void)snprintf(cpu.brand,sizeof(cpu.brand),"%s",arm_target?"Synthetic AArch64 Test CPU":"Synthetic x86_64 Test CPU");
    {
        FILE* edited=fopen(path,"ab");
        if(!edited) return 1;
        { int write_ok=fputs("# manual edit\n",edited)>=0; int close_ok=fclose(edited)==0; if(!write_ok||!close_ok) return 1; }
    }
    if (occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) return 1;
    {
        int n=snprintf(answer_path,sizeof(answer_path),"%s/native-profile-answer.txt",argv[1]);
        FILE* answer;
        if(n<0||(size_t)n>=sizeof(answer_path)) return 1;
        answer=fopen(answer_path,"wb");
        if(!answer) return 1;
        { int write_ok=fputs("k\n",answer)>=0; int close_ok=fclose(answer)==0; if(!write_ok||!close_ok) return 1; }
        if(!freopen(answer_path,"r",stdin)) return 1;
    }
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,1,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_OK,0,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
    {
        FILE* accepted=fopen(path,"rb");
        char line[256];
        int marker_found=0;
        if(!accepted) return 1;
        while(fgets(line,sizeof(line),accepted))
            if(strstr(line,"OCC_NATIVE_USER_ASSERTIONS=")!=NULL) marker_found=1;
        if(fclose(accepted)!=0 || !marker_found) return 1;
    }

    (void)remove(path);
    memset(&cpu,0,sizeof(cpu));
    cpu.logical_processor_count=8u;
    if (!occ_native_profile_prepare(argv[1],argv[2],&cpu,OCC_CPU_STATUS_DETECTION_FAILED,0,
            message,sizeof(message))) { fprintf(stderr,"%s\n",message); return 1; }
    profile=(OccTargetProfile*)malloc(sizeof(*profile));
    if (!profile) return 1;
    if (!occ_target_profile_load(path,profile,message,sizeof(message))) {
        fprintf(stderr,"%s\n",message); free(profile); return 1;
    }
    if (strcmp(profile->devices[0].vendor,"generic")!=0 ||
        strcmp(profile->devices[0].model,"host-cpu-identity-unavailable")!=0 ||
        profile->devices[0].core_count!=8u ||
        strcmp(profile->devices[0].isa_extensions[0],expected_extension)!=0) {
        free(profile); return 1;
    }
    free(profile);
    return 0;
}