#ifndef OCC_CPU_DETECT_H
#define OCC_CPU_DETECT_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define OCC_CPU_VENDOR_SIZE 16u
#define OCC_CPU_BRAND_SIZE 64u
#define OCC_CPU_UARCH_SIZE 32u
#define OCC_CPU_PROFILE_ID_SIZE 48u
typedef enum OccCpuArchitecture { OCC_CPU_ARCH_UNKNOWN=0, OCC_CPU_ARCH_X86=1, OCC_CPU_ARCH_X86_64=2, OCC_CPU_ARCH_ARM64=3 } OccCpuArchitecture;
#define OCC_CPU_FEATURE_SSE2      (UINT64_C(1) << 0)
#define OCC_CPU_FEATURE_SSE3      (UINT64_C(1) << 1)
#define OCC_CPU_FEATURE_SSSE3     (UINT64_C(1) << 2)
#define OCC_CPU_FEATURE_SSE41     (UINT64_C(1) << 3)
#define OCC_CPU_FEATURE_SSE42     (UINT64_C(1) << 4)
#define OCC_CPU_FEATURE_AES       (UINT64_C(1) << 5)
#define OCC_CPU_FEATURE_AVX       (UINT64_C(1) << 6)
#define OCC_CPU_FEATURE_AVX2      (UINT64_C(1) << 7)
#define OCC_CPU_FEATURE_FMA       (UINT64_C(1) << 8)
#define OCC_CPU_FEATURE_BMI1      (UINT64_C(1) << 9)
#define OCC_CPU_FEATURE_BMI2      (UINT64_C(1) << 10)
#define OCC_CPU_FEATURE_AVX512F   (UINT64_C(1) << 11)
#define OCC_CPU_FEATURE_NEON      (UINT64_C(1) << 12)
#define OCC_CPU_FEATURE_ARM_AES   (UINT64_C(1) << 13)
#define OCC_CPU_FEATURE_ARM_SHA1  (UINT64_C(1) << 14)
#define OCC_CPU_FEATURE_ARM_SHA2  (UINT64_C(1) << 15)
#define OCC_CPU_FEATURE_ARM_CRC32 (UINT64_C(1) << 16)

typedef enum OccCpuStatus { OCC_CPU_STATUS_OK=0, OCC_CPU_STATUS_PARTIAL=1, OCC_CPU_STATUS_INVALID_ARGUMENT=-1, OCC_CPU_STATUS_UNSUPPORTED_ARCH=-2, OCC_CPU_STATUS_DETECTION_FAILED=-3 } OccCpuStatus;
typedef enum OccCpuDatabaseStatus { OCC_CPU_DATABASE_MATCH=0, OCC_CPU_DATABASE_UNKNOWN=1, OCC_CPU_DATABASE_INVALID_ARGUMENT=-1 } OccCpuDatabaseStatus;
typedef struct OccCpuInfo {
 char vendor[OCC_CPU_VENDOR_SIZE], brand[OCC_CPU_BRAND_SIZE];
 uint32_t vendor_signature[3], family, model, stepping;
 uint32_t logical_processor_count, physical_core_count, cache_line_bytes;
 uint32_t cache_l1_data_bytes, cache_l1_instruction_bytes, cache_l2_bytes, cache_l3_bytes;
 uint64_t feature_flags;
 OccCpuArchitecture architecture;
 uint32_t max_basic_leaf;
 uint8_t identity_available, topology_available, cache_data_available, feature_data_available;
} OccCpuInfo;
typedef struct OccCpuDatabaseMatch {
 char microarchitecture[OCC_CPU_UARCH_SIZE], profile_id[OCC_CPU_PROFILE_ID_SIZE];
 uint32_t database_revision;
 uint8_t matched, scheduling_profile_available;
} OccCpuDatabaseMatch;
/* Reports process-visible capabilities. Missing data is never inferred. */
OccCpuStatus occ_cpu_detect(OccCpuInfo* out_info);
/* Identity lookup only; this database contains no guessed scheduling values. */
OccCpuDatabaseStatus occ_cpu_database_resolve(const OccCpuInfo* info, OccCpuDatabaseMatch* out_match);
int occ_cpu_supports(const OccCpuInfo* info, uint64_t feature_mask);
#ifdef __cplusplus
}
#endif
#endif
