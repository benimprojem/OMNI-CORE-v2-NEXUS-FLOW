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

static void copy_text(char* destination, size_t capacity, const char* source) {
    size_t length;
    if (!destination || capacity == 0u) return;
    destination[0] = '\0';
    if (!source) return;
    length = strlen(source);
    if (length >= capacity) length = capacity - 1u;
    memcpy(destination, source, length);
    destination[length] = '\0';
}

#if OCC_CPU_X86
static int cpuid_ex(uint32_t leaf, uint32_t subleaf, uint32_t registers[4]) {
#if defined(_MSC_VER)
    int values[4];
    __cpuidex(values, (int)leaf, (int)subleaf);
    registers[0] = (uint32_t)values[0];
    registers[1] = (uint32_t)values[1];
    registers[2] = (uint32_t)values[2];
    registers[3] = (uint32_t)values[3];
    return 1;
#else
    unsigned int a, b, c, d;
    if (!__get_cpuid_count(leaf, subleaf, &a, &b, &c, &d)) return 0;
    registers[0] = a;
    registers[1] = b;
    registers[2] = c;
    registers[3] = d;
    return 1;
#endif
}

static uint64_t xgetbv0(void) {
#if defined(_MSC_VER)
    return (uint64_t)_xgetbv(0);
#elif defined(__GNUC__) || defined(__clang__)
    uint32_t eax, edx;
    __asm__ volatile("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
    return ((uint64_t)edx << 32) | eax;
#else
    return 0u;
#endif
}

static uint32_t cache_size_bytes(uint32_t ebx, uint32_t ecx) {
    uint64_t factors[4];
    uint64_t size = 1u;
    size_t i;
    factors[0] = (uint64_t)((ebx & 0xfffu) + 1u);
    factors[1] = (uint64_t)(((ebx >> 12) & 0x3ffu) + 1u);
    factors[2] = (uint64_t)(((ebx >> 22) & 0x3ffu) + 1u);
    factors[3] = (uint64_t)ecx + 1u;
    for (i = 0u; i < 4u; ++i) {
        if (factors[i] != 0u && size > UINT64_MAX / factors[i]) return 0u;
        size *= factors[i];
    }
    return size > UINT32_MAX ? 0u : (uint32_t)size;
}

static int detect_x86(OccCpuInfo* info) {
    uint32_t registers[4], max_extended = 0u, i;
    uint32_t signature, base_family, base_model, ext_family, ext_model;
    uint32_t logical_from_cpuid = 0u, cache_leaf = 0u;
    uint64_t xcr0 = 0u;
    int osxsave = 0, avx_hardware = 0, have_cache = 0;

    if (!cpuid_ex(0u, 0u, registers)) return 0;
    info->max_basic_leaf = registers[0];
    info->vendor_signature[0] = registers[1];
    info->vendor_signature[1] = registers[3];
    info->vendor_signature[2] = registers[2];
    memcpy(info->vendor, &registers[1], 4u);
    memcpy(info->vendor + 4u, &registers[3], 4u);
    memcpy(info->vendor + 8u, &registers[2], 4u);
    info->vendor[12] = '\0';
    info->identity_available = 1u;

    if (cpuid_ex(0x80000000u, 0u, registers))
        max_extended = registers[0];
    if (max_extended >= 0x80000004u) {
        char brand[49] = {0};
        for (i = 0u; i < 3u; ++i) {
            if (!cpuid_ex(0x80000002u + i, 0u, registers)) break;
            memcpy(brand + i * 16u, registers, 16u);
        }
        brand[48] = '\0';
        copy_text(info->brand, sizeof(info->brand), brand);
    }

    if (info->max_basic_leaf >= 1u && cpuid_ex(1u, 0u, registers)) {
        signature = registers[0];
        base_family = (signature >> 8) & 0x0fu;
        base_model = (signature >> 4) & 0x0fu;
        ext_family = (signature >> 20) & 0xffu;
        ext_model = (signature >> 16) & 0x0fu;
        info->family = base_family == 0x0fu ?
            base_family + ext_family : base_family;
        info->model = (base_family == 0x06u || base_family == 0x0fu) ?
            base_model | (ext_model << 4) : base_model;
        info->stepping = signature & 0x0fu;
        logical_from_cpuid = (registers[1] >> 16) & 0xffu;

        if (registers[3] & (1u << 26)) info->feature_flags |= OCC_CPU_FEATURE_SSE2;
        if (registers[2] & (1u << 0)) info->feature_flags |= OCC_CPU_FEATURE_SSE3;
        if (registers[2] & (1u << 9)) info->feature_flags |= OCC_CPU_FEATURE_SSSE3;
        if (registers[2] & (1u << 19)) info->feature_flags |= OCC_CPU_FEATURE_SSE41;
        if (registers[2] & (1u << 20)) info->feature_flags |= OCC_CPU_FEATURE_SSE42;
        if (registers[2] & (1u << 25)) info->feature_flags |= OCC_CPU_FEATURE_AES;

        osxsave = (registers[2] & (1u << 27)) != 0;
        avx_hardware = (registers[2] & (1u << 28)) != 0;
        if (osxsave && avx_hardware) {
            xcr0 = xgetbv0();
            if ((xcr0 & 0x06u) == 0x06u) {
                info->feature_flags |= OCC_CPU_FEATURE_AVX;
                if (registers[2] & (1u << 12))
                    info->feature_flags |= OCC_CPU_FEATURE_FMA;
            }
        }
        if ((registers[1] >> 8) & 0xffu)
            info->cache_line_bytes = ((registers[1] >> 8) & 0xffu) * 8u;
        info->feature_data_available = 1u;
    }

    if (info->max_basic_leaf >= 7u && cpuid_ex(7u, 0u, registers)) {
        if (registers[1] & (1u << 3)) info->feature_flags |= OCC_CPU_FEATURE_BMI1;
        if (registers[1] & (1u << 8)) info->feature_flags |= OCC_CPU_FEATURE_BMI2;
        if (info->feature_flags & OCC_CPU_FEATURE_AVX) {
            if (registers[1] & (1u << 5))
                info->feature_flags |= OCC_CPU_FEATURE_AVX2;
            if ((registers[1] & (1u << 16)) &&
                (xcr0 & 0xe6u) == 0xe6u)
                info->feature_flags |= OCC_CPU_FEATURE_AVX512F;
        }
    }

    if (strcmp(info->vendor, "GenuineIntel") == 0 &&
        info->max_basic_leaf >= 4u) {
        cache_leaf = 4u;
    } else if (strcmp(info->vendor, "AuthenticAMD") == 0 &&
               max_extended >= 0x8000001du) {
        cache_leaf = 0x8000001du;
    }

    if (cache_leaf != 0u) {
        for (i = 0u; i < 8u; ++i) {
            uint32_t type, level, size;
            if (!cpuid_ex(cache_leaf, i, registers)) break;
            type = registers[0] & 0x1fu;
            if (type == 0u) break;
            level = (registers[0] >> 5) & 0x07u;
            size = cache_size_bytes(registers[1], registers[2]);
            if (size == 0u) continue;
            have_cache = 1;
            if (level == 1u && type == 1u) info->cache_l1_data_bytes = size;
            else if (level == 1u && type == 2u) info->cache_l1_instruction_bytes = size;
            else if (level == 2u) info->cache_l2_bytes = size;
            else if (level == 3u) info->cache_l3_bytes = size;
            if (cache_leaf == 4u && i == 0u)
                info->physical_core_count = ((registers[0] >> 26) & 0x3fu) + 1u;
        }
    }
    if (strcmp(info->vendor, "AuthenticAMD") == 0 &&
        max_extended >= 0x80000008u && cpuid_ex(0x80000008u, 0u, registers))
        info->physical_core_count = (registers[2] & 0xffu) + 1u;

    info->cache_data_available = have_cache ? 1u : 0u;
    if (logical_from_cpuid != 0u)
        info->logical_processor_count = logical_from_cpuid;
    return 1;
}
#endif

static void detect_logical_processor_count(OccCpuInfo* info) {
#if defined(_WIN32)
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    if (system_info.dwNumberOfProcessors != 0u)
        info->logical_processor_count = system_info.dwNumberOfProcessors;
#elif !defined(__wasi__)
    long count = sysconf(_SC_NPROCESSORS_ONLN);
    if (count > 0 && (unsigned long)count <= UINT32_MAX)
        info->logical_processor_count = (uint32_t)count;
#endif
    if (info->logical_processor_count != 0u)
        info->topology_available = 1u;
}

#if OCC_CPU_ARM64
static void detect_arm64(OccCpuInfo* info) {
    copy_text(info->vendor, sizeof(info->vendor), "ARM");
    copy_text(info->brand, sizeof(info->brand), "AArch64 processor");
    info->architecture = OCC_CPU_ARCH_ARM64;
    info->identity_available = 1u;
    info->feature_flags |= OCC_CPU_FEATURE_NEON;
#if defined(__linux__)
    {
        unsigned long hwcap = getauxval(AT_HWCAP);
#ifdef HWCAP_ASIMD
        if (hwcap & HWCAP_ASIMD) info->feature_flags |= OCC_CPU_FEATURE_NEON;
#endif
#ifdef HWCAP_AES
        if (hwcap & HWCAP_AES) info->feature_flags |= OCC_CPU_FEATURE_ARM_AES;
#endif
#ifdef HWCAP_SHA1
        if (hwcap & HWCAP_SHA1) info->feature_flags |= OCC_CPU_FEATURE_ARM_SHA1;
#endif
#ifdef HWCAP_SHA2
        if (hwcap & HWCAP_SHA2) info->feature_flags |= OCC_CPU_FEATURE_ARM_SHA2;
#endif
#ifdef HWCAP_CRC32
        if (hwcap & HWCAP_CRC32) info->feature_flags |= OCC_CPU_FEATURE_ARM_CRC32;
#endif
    }
#endif
    info->feature_data_available = 1u;
}
#endif

OccCpuStatus occ_cpu_detect(OccCpuInfo* out_info) {
    if (!out_info) return OCC_CPU_STATUS_INVALID_ARGUMENT;
    memset(out_info, 0, sizeof(*out_info));
#if OCC_CPU_X86
#if defined(__x86_64__) || defined(_M_X64)
    out_info->architecture = OCC_CPU_ARCH_X86_64;
#else
    out_info->architecture = OCC_CPU_ARCH_X86;
#endif
    if (!detect_x86(out_info)) return OCC_CPU_STATUS_DETECTION_FAILED;
#elif OCC_CPU_ARM64
    detect_arm64(out_info);
#else
    out_info->architecture = OCC_CPU_ARCH_UNKNOWN;
    return OCC_CPU_STATUS_UNSUPPORTED_ARCH;
#endif
    detect_logical_processor_count(out_info);
    return out_info->identity_available ? OCC_CPU_STATUS_OK : OCC_CPU_STATUS_PARTIAL;
}

int occ_cpu_supports(const OccCpuInfo* info, uint64_t feature_mask) {
    if (!info || feature_mask == 0u || !info->feature_data_available) return 0;
    return (info->feature_flags & feature_mask) == feature_mask;
}
