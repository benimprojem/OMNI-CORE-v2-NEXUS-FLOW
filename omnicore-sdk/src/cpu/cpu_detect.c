#include "cpu_detect.h"
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#if defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))
#include <intrin.h>
#endif
#else
#include <unistd.h>
#endif
#if defined(__i386__) || defined(__x86_64__) || defined(_M_IX86) || defined(_M_X64)
#define OCC_CPU_X86 1
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#else
#define OCC_CPU_X86 0
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
#define OCC_CPU_ARM64 1
#else
#define OCC_CPU_ARM64 0
#endif
#if OCC_CPU_ARM64 && defined(__linux__)
#include <sys/auxv.h>
#if defined(__has_include)
#if __has_include(<asm/hwcap.h>)
#include <asm/hwcap.h>
#endif
#endif
#endif
static void copy_text(char* d,size_t cap,const char* s){size_t n;if(!d||!cap)return;d[0]=0;if(!s)return;n=strlen(s);if(n>=cap)n=cap-1u;memcpy(d,s,n);d[n]=0;}
#if OCC_CPU_X86
static int cpuid_ex(uint32_t leaf,uint32_t sub,uint32_t r[4]){
#if defined(_MSC_VER)
 int v[4];__cpuidex(v,(int)leaf,(int)sub);r[0]=(uint32_t)v[0];r[1]=(uint32_t)v[1];r[2]=(uint32_t)v[2];r[3]=(uint32_t)v[3];return 1;
#else
 unsigned int a,b,c,d;if(!__get_cpuid_count(leaf,sub,&a,&b,&c,&d))return 0;r[0]=a;r[1]=b;r[2]=c;r[3]=d;return 1;
#endif
}
static uint64_t xgetbv0(void){
#if defined(_MSC_VER)
 return (uint64_t)_xgetbv(0);
#elif defined(__GNUC__) || defined(__clang__)
 uint32_t a,d;__asm__ volatile("xgetbv":"=a"(a),"=d"(d):"c"(0));return ((uint64_t)d<<32)|a;
#else
 return 0;
#endif
}
static uint32_t cache_size(uint32_t b,uint32_t c){uint64_t n=(uint64_t)((b&0xfffu)+1u)*(((b>>12)&0x3ffu)+1u)*(((b>>22)&0x3ffu)+1u)*((uint64_t)c+1u);return n>UINT32_MAX?0u:(uint32_t)n;}
static int detect_x86(OccCpuInfo* o){
 uint32_t r[4],ext=0,i,sig,bf,bm,ef,em,logical=0;uint64_t xcr0=0;int osxsave=0,avx_hw=0;
 if(!cpuid_ex(0,0,r))return 0;o->max_basic_leaf=r[0];
 o->vendor_signature[0]=r[1];o->vendor_signature[1]=r[3];o->vendor_signature[2]=r[2];
 memcpy(o->vendor,&r[1],4);memcpy(o->vendor+4,&r[3],4);memcpy(o->vendor+8,&r[2],4);o->vendor[12]=0;o->identity_available=1;
 if(cpuid_ex(0x80000000u,0,r))ext=r[0];
 if(ext>=0x80000004u){char b[49];for(i=0;i<3;i++){cpuid_ex(0x80000002u+i,0,r);memcpy(b+i*16,r,16);}b[48]=0;copy_text(o->brand,sizeof(o->brand),b);}
 if(o->max_basic_leaf>=1&&cpuid_ex(1,0,r)){
  sig=r[0];bf=(sig>>8)&15u;bm=(sig>>4)&15u;ef=(sig>>20)&255u;em=(sig>>16)&15u;
  o->family=bf==15u?bf+ef:bf;o->model=(bf==6u||bf==15u)?bm|(em<<4):bm;o->stepping=sig&15u;
  logical=(r[1]>>16)&255u;
  if(r[3]&(1u<<26))o->feature_flags|=OCC_CPU_FEATURE_SSE2;
  if(r[2]&(1u<<0))o->feature_flags|=OCC_CPU_FEATURE_SSE3;
  if(r[2]&(1u<<9))o->feature_flags|=OCC_CPU_FEATURE_SSSE3;
  if(r[2]&(1u<<19))o->feature_flags|=OCC_CPU_FEATURE_SSE41;
  if(r[2]&(1u<<20))o->feature_flags|=OCC_CPU_FEATURE_SSE42;
  if(r[2]&(1u<<25))o->feature_flags|=OCC_CPU_FEATURE_AES;
  osxsave=(r[2]&(1u<<27))!=0;avx_hw=(r[2]&(1u<<28))!=0;
  if(osxsave&&avx_hw){xcr0=xgetbv0();if((xcr0&6u)==6u){o->feature_flags|=OCC_CPU_FEATURE_AVX;if(r[2]&(1u<<12))o->feature_flags|=OCC_CPU_FEATURE_FMA;}}
  if((r[1]>>8)&255u)o->cache_line_bytes=((r[1]>>8)&255u)*8u;
 }
 if(o->max_basic_leaf>=7&&cpuid_ex(7,0,r)&&(o->feature_flags&OCC_CPU_FEATURE_AVX)){
  if(r[1]&(1u<<5))o->feature_flags|=OCC_CPU_FEATURE_AVX2;
  if(r[1]&(1u<<3))o->feature_flags|=OCC_CPU_FEATURE_BMI1;
  if(r[1]&(1u<<8))o->feature_flags|=OCC_CPU_FEATURE_BMI2;
  if((r[1]&(1u<<16))&&(xcr0&0xe6u)==0xe6u)o->feature_flags|=OCC_CPU_FEATURE_AVX512F;
 }
 if(o->max_basic_leaf>=4){for(i=0;i<8;i++){uint32_t type,level,size;if(!cpuid_ex(4,i,r))break;type=r[0]&31u;if(!type)break;level=(r[0]>>5)&7u;size=cache_size(r[1],r[2]);if(level==1&&type==1)o->cache_l1_data_bytes=size;else if(level==1&&type==2)o->cache_l1_instruction_bytes=size;else if(level==2)o->cache_l2_bytes=size;else if(level==3)o->cache_l3_bytes=size;if(i==0)o->physical_core_count=((r[0]>>26)&63u)+1u;}o->cache_data_available=1;}
 o->feature_data_available=1;if(logical)o->logical_processor_count=logical;return 1;
}
#endif
static void detect_logical_count(OccCpuInfo* o){
#if defined(_WIN32)
 SYSTEM_INFO s;GetSystemInfo(&s);if(s.dwNumberOfProcessors)o->logical_processor_count=s.dwNumberOfProcessors;
#elif !defined(__wasi__)
 long n=sysconf(_SC_NPROCESSORS_ONLN);if(n>0&&(unsigned long)n<=UINT32_MAX)o->logical_processor_count=(uint32_t)n;
#endif
 if(o->logical_processor_count)o->topology_available=1;
}
#if OCC_CPU_ARM64
static void detect_arm64(OccCpuInfo* o){copy_text(o->vendor,sizeof(o->vendor),"ARM");copy_text(o->brand,sizeof(o->brand),"AArch64 processor");o->architecture=OCC_CPU_ARCH_ARM64;o->identity_available=1;o->feature_flags|=OCC_CPU_FEATURE_NEON;
#if defined(__linux__)
 {unsigned long h=getauxval(AT_HWCAP);
#ifdef HWCAP_ASIMD
 if(h&HWCAP_ASIMD)o->feature_flags|=OCC_CPU_FEATURE_NEON;
#endif
#ifdef HWCAP_AES
 if(h&HWCAP_AES)o->feature_flags|=OCC_CPU_FEATURE_ARM_AES;
#endif
#ifdef HWCAP_SHA1
 if(h&HWCAP_SHA1)o->feature_flags|=OCC_CPU_FEATURE_ARM_SHA1;
#endif
#ifdef HWCAP_SHA2
 if(h&HWCAP_SHA2)o->feature_flags|=OCC_CPU_FEATURE_ARM_SHA2;
#endif
#ifdef HWCAP_CRC32
 if(h&HWCAP_CRC32)o->feature_flags|=OCC_CPU_FEATURE_ARM_CRC32;
#endif
 }
#endif
 o->feature_data_available=1;}
#endif
OccCpuStatus occ_cpu_detect(OccCpuInfo* o){
 if(!o)return OCC_CPU_STATUS_INVALID_ARGUMENT;memset(o,0,sizeof(*o));
#if OCC_CPU_X86
#if defined(__x86_64__) || defined(_M_X64)
 o->architecture=OCC_CPU_ARCH_X86_64;
#else
 o->architecture=OCC_CPU_ARCH_X86;
#endif
 if(!detect_x86(o))return OCC_CPU_STATUS_DETECTION_FAILED;
#elif OCC_CPU_ARM64
 detect_arm64(o);
#else
 o->architecture=OCC_CPU_ARCH_UNKNOWN;return OCC_CPU_STATUS_UNSUPPORTED_ARCH;
#endif
 detect_logical_count(o);return o->identity_available?OCC_CPU_STATUS_OK:OCC_CPU_STATUS_PARTIAL;
}
int occ_cpu_supports(const OccCpuInfo* o,uint64_t f){if(!o||!f||!o->feature_data_available)return 0;return (o->feature_flags&f)==f;}
