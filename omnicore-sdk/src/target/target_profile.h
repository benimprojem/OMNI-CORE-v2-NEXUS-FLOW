#ifndef OCC_TARGET_PROFILE_H
#define OCC_TARGET_PROFILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OCC_TARGET_PROFILE_SCHEMA_MAJOR 2u
#define OCC_TARGET_PROFILE_SCHEMA_MINOR 2u

#define OCC_TARGET_MAX_DEVICES 32u
#define OCC_TARGET_MAX_MEMORIES 64u
#define OCC_TARGET_MAX_INTERCONNECTS 64u
#define OCC_TARGET_MAX_DEVICE_CAPABILITIES 24u
#define OCC_TARGET_MAX_ISA_EXTENSIONS 32u
#define OCC_TARGET_MAX_EXECUTION_RESOURCES 64u
#define OCC_TARGET_MAX_OPCODE_ALTERNATIVES 8u
#define OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE 8u
#define OCC_TARGET_MAX_OPCODE_COSTS 128u
#define OCC_TARGET_MAX_ISSUE_WIDTH 64u
#define OCC_TARGET_MAX_RESOURCE_CAPACITY 64u
#define OCC_TARGET_MAX_OPCODE_CYCLES 1000000u
#define OCC_TARGET_MAX_EVIDENCE_RECORDS (1u + OCC_TARGET_MAX_EXECUTION_RESOURCES + (3u * OCC_TARGET_MAX_OPCODE_COSTS))
#define OCC_TARGET_EVIDENCE_POOL_SIZE (160u * 1024u)
#define OCC_TARGET_ISA_EXTENSION_SIZE 32u
#define OCC_TARGET_ID_SIZE 32u
#define OCC_TARGET_NAME_SIZE 64u
#define OCC_TARGET_ARCH_SIZE 64u
#define OCC_TARGET_PROTOCOL_SIZE 48u
#define OCC_TARGET_OPERATION_ID_SIZE 32u

typedef enum OccTargetProfileKind {
    OCC_TARGET_PROFILE_FAMILY = 1,
    OCC_TARGET_PROFILE_EXACT_MACHINE = 2,
    OCC_TARGET_PROFILE_CPU_IMPLEMENTATION = 3
} OccTargetProfileKind;

typedef enum OccTargetDeviceKind {
    OCC_TARGET_DEVICE_CPU = 1,
    OCC_TARGET_DEVICE_GPU = 2,
    OCC_TARGET_DEVICE_NPU = 3,
    OCC_TARGET_DEVICE_FAPU = 4,
    OCC_TARGET_DEVICE_DSP = 5,
    OCC_TARGET_DEVICE_FPGA = 6,
    OCC_TARGET_DEVICE_MEMORY_CONTROLLER = 7,
    OCC_TARGET_DEVICE_STORAGE_CONTROLLER = 8,
    OCC_TARGET_DEVICE_OTHER = 255
} OccTargetDeviceKind;

typedef enum OccTargetEndian {
    OCC_TARGET_ENDIAN_UNSPECIFIED = 0,
    OCC_TARGET_ENDIAN_LITTLE = 1,
    OCC_TARGET_ENDIAN_BIG = 2
} OccTargetEndian;

typedef enum OccTargetCpuFeatureFlags {
    OCC_TARGET_CPU_FEATURE_ATOMICS = 1u << 0,
    OCC_TARGET_CPU_FEATURE_UNALIGNED_ACCESS = 1u << 1,
    OCC_TARGET_CPU_FEATURE_HARDWARE_FLOAT = 1u << 2,
    OCC_TARGET_CPU_FEATURE_HARDWARE_DIVIDE = 1u << 3,
    OCC_TARGET_CPU_FEATURE_PRIVILEGE_LEVELS = 1u << 4,
    OCC_TARGET_CPU_FEATURE_VECTOR = 1u << 5
} OccTargetCpuFeatureFlags;

typedef enum OccTargetAtomicWidthFlags {
    OCC_TARGET_ATOMIC_WIDTH_8 = 1u << 0,
    OCC_TARGET_ATOMIC_WIDTH_16 = 1u << 1,
    OCC_TARGET_ATOMIC_WIDTH_32 = 1u << 2,
    OCC_TARGET_ATOMIC_WIDTH_64 = 1u << 3,
    OCC_TARGET_ATOMIC_WIDTH_128 = 1u << 4
} OccTargetAtomicWidthFlags;

typedef enum OccTargetFpFormatFlags {
    OCC_TARGET_FP_FORMAT_FP16 = 1u << 0,
    OCC_TARGET_FP_FORMAT_BF16 = 1u << 1,
    OCC_TARGET_FP_FORMAT_FP32 = 1u << 2,
    OCC_TARGET_FP_FORMAT_FP64 = 1u << 3,
    OCC_TARGET_FP_FORMAT_FP128 = 1u << 4
} OccTargetFpFormatFlags;

typedef enum OccTargetMemoryKind {
    OCC_TARGET_MEMORY_RAM = 1,
    OCC_TARGET_MEMORY_VRAM = 2,
    OCC_TARGET_MEMORY_SRAM = 3,
    OCC_TARGET_MEMORY_FLASH = 4,
    OCC_TARGET_MEMORY_ROM = 5,
    OCC_TARGET_MEMORY_PERSISTENT = 6
} OccTargetMemoryKind;

typedef enum OccTargetBindingMode {
    OCC_TARGET_BINDING_NONE = 0,
    OCC_TARGET_BINDING_SECURE_ELEMENT_KEY = 1,
    OCC_TARGET_BINDING_TPM_KEY = 2
} OccTargetBindingMode;

typedef struct OccTargetExecutionResource {
    char id[OCC_TARGET_OPERATION_ID_SIZE];
    uint32_t capacity_per_cycle;
} OccTargetExecutionResource;

typedef struct OccTargetResourceAlternative {
    uint8_t resource_count;
    uint8_t resource_indices[OCC_TARGET_MAX_RESOURCES_PER_ALTERNATIVE];
} OccTargetResourceAlternative;

typedef struct OccTargetOpcodeCost {
    uint32_t opcode_id; /* Stable OIR_OPCODE registry wire ID. */
    uint32_t latency_cycles;
    uint32_t initiation_interval_cycles;
    uint8_t alternative_count;
    OccTargetResourceAlternative alternatives[OCC_TARGET_MAX_OPCODE_ALTERNATIVES];
} OccTargetOpcodeCost;

typedef enum OccTargetEvidenceFactKind {
    OCC_TARGET_EVIDENCE_ISSUE_WIDTH = 1,
    OCC_TARGET_EVIDENCE_EXECUTION_RESOURCE_CAPACITY = 2,
    OCC_TARGET_EVIDENCE_OPCODE_LATENCY = 3,
    OCC_TARGET_EVIDENCE_OPCODE_INITIATION_INTERVAL = 4,
    OCC_TARGET_EVIDENCE_OPCODE_ELIGIBILITY = 5
} OccTargetEvidenceFactKind;

typedef enum OccTargetEvidenceSourceClass {
    OCC_TARGET_EVIDENCE_SOURCE_VENDOR_PUBLISHED = 1,
    OCC_TARGET_EVIDENCE_SOURCE_INDEPENDENTLY_MEASURED = 2
} OccTargetEvidenceSourceClass;

/* All text members are offsets into OccTargetProfile.evidence_text_pool.
 * No parser scratch-buffer or heap pointers survive normalization. */
typedef struct OccTargetEvidenceRecord {
    OccTargetEvidenceFactKind fact_kind;
    OccTargetEvidenceSourceClass source_class;
    uint32_t fact_key_offset;
    uint32_t document_offset;
    uint32_t revision_offset;
    uint32_t locator_offset;
    uint32_t metric_definition_offset;
    uint32_t units_offset;
    uint32_t execution_domain_offset;
    uint32_t caveats_offset;
} OccTargetEvidenceRecord;

typedef struct OccTargetDevice {
    char id[OCC_TARGET_ID_SIZE];
    OccTargetDeviceKind kind;
    char vendor[OCC_TARGET_NAME_SIZE];
    char model[OCC_TARGET_NAME_SIZE];
    char architecture[OCC_TARGET_ARCH_SIZE];
    char revision[OCC_TARGET_NAME_SIZE];
    char isa_profile[OCC_TARGET_NAME_SIZE];
    uint32_t core_count;
    uint32_t execution_unit_count;
    uint32_t issue_width; /* Backend single-µop dispatch ceiling per cycle; not front-end decode width. */
    uint32_t lane_count;
    uint32_t group_width;
    uint64_t local_memory_bytes;
    uint64_t cache_bytes;
    uint64_t vram_bytes;
    /* CPU-specific fields; must be populated when kind == OCC_TARGET_DEVICE_CPU. */
    uint32_t word_size_bits;
    uint32_t address_size_bits;
    OccTargetEndian endian;
    uint32_t general_register_count;
    uint32_t vector_register_count;
    uint32_t predicate_register_count;
    uint32_t vector_width_bits;
    uint32_t atomic_width_mask; /* OccTargetAtomicWidthFlags bitmask. */
    uint32_t fp_format_mask; /* OccTargetFpFormatFlags bitmask. */
    uint32_t cpu_feature_flags; /* OccTargetCpuFeatureFlags bitmask. */
    char isa_extensions[OCC_TARGET_MAX_ISA_EXTENSIONS][OCC_TARGET_ISA_EXTENSION_SIZE];
    uint32_t isa_extension_count;
    OccTargetExecutionResource execution_resources[OCC_TARGET_MAX_EXECUTION_RESOURCES];
    uint32_t execution_resource_count;
    OccTargetOpcodeCost opcode_costs[OCC_TARGET_MAX_OPCODE_COSTS];
    uint32_t opcode_cost_count;
    uint8_t scheduling_complete; /* Explicit profile assertion; validated by the O4 scheduler. */
    char capabilities[OCC_TARGET_MAX_DEVICE_CAPABILITIES][OCC_TARGET_NAME_SIZE];
    uint32_t capability_count;
} OccTargetDevice;

typedef struct OccTargetMemory {
    char id[OCC_TARGET_ID_SIZE];
    OccTargetMemoryKind kind;
    char owner_device_id[OCC_TARGET_ID_SIZE]; /* Empty means platform-owned/shared. */
    char address_space[OCC_TARGET_NAME_SIZE];
    uint64_t base_address;
    uint64_t capacity_bytes;
    uint32_t bank_count;
    uint32_t cache_line_bytes;
    uint32_t page_size_bytes;
    uint32_t flags; /* Reserved for coherency, ECC, persistence and access policy bits. */
} OccTargetMemory;

typedef struct OccTargetInterconnect {
    char id[OCC_TARGET_ID_SIZE];
    char from_device_id[OCC_TARGET_ID_SIZE];
    char to_device_id[OCC_TARGET_ID_SIZE];
    char protocol[OCC_TARGET_PROTOCOL_SIZE];
    uint32_t width_bits;
    uint32_t lane_count;
    uint64_t bandwidth_bytes_per_second;
    uint64_t latency_nanoseconds;
    uint8_t bidirectional;
    uint8_t coherent;
    uint8_t dma_capable;
    uint8_t reserved;
} OccTargetInterconnect;

typedef struct OccTargetMachineBinding {
    OccTargetBindingMode mode;
    uint8_t manifest_signature_required;
    uint8_t runtime_verification_required;
    uint8_t require_exact_topology;
    uint8_t reserved;
} OccTargetMachineBinding;

typedef struct OccTargetProfile {
    uint32_t schema_major;
    uint32_t schema_minor;
    char profile_id[OCC_TARGET_NAME_SIZE];
    OccTargetProfileKind profile_kind;
    char os[OCC_TARGET_NAME_SIZE];
    char runtime[OCC_TARGET_NAME_SIZE];
    char package_format[OCC_TARGET_NAME_SIZE];
    char abi[OCC_TARGET_NAME_SIZE];
    char binary_format[OCC_TARGET_NAME_SIZE];
    char entry_point[OCC_TARGET_NAME_SIZE];
    uint32_t stack_alignment_bytes;
    uint32_t page_size_bytes;
    OccTargetDevice devices[OCC_TARGET_MAX_DEVICES];
    uint32_t device_count;
    OccTargetMemory memories[OCC_TARGET_MAX_MEMORIES];
    uint32_t memory_count;
    OccTargetInterconnect interconnects[OCC_TARGET_MAX_INTERCONNECTS];
    uint32_t interconnect_count;
    OccTargetMachineBinding machine_binding;
    uint32_t evidence_record_count;
    uint32_t evidence_text_pool_size;
    OccTargetEvidenceRecord evidence_records[OCC_TARGET_MAX_EVIDENCE_RECORDS];
    char evidence_text_pool[OCC_TARGET_EVIDENCE_POOL_SIZE];
} OccTargetProfile;

typedef enum OccTargetProfileStatus {
    OCC_TARGET_PROFILE_OK = 0,
    OCC_TARGET_PROFILE_INVALID_ARGUMENT,
    OCC_TARGET_PROFILE_UNSUPPORTED_SCHEMA,
    OCC_TARGET_PROFILE_INVALID_ID,
    OCC_TARGET_PROFILE_DUPLICATE_ID,
    OCC_TARGET_PROFILE_INVALID_COUNT,
    OCC_TARGET_PROFILE_INVALID_DEVICE,
    OCC_TARGET_PROFILE_INVALID_MEMORY,
    OCC_TARGET_PROFILE_INVALID_INTERCONNECT,
    OCC_TARGET_PROFILE_DANGLING_REFERENCE,
    OCC_TARGET_PROFILE_INCOMPATIBLE
} OccTargetProfileStatus;

/* Structural validation only; backend support and physical identity are separate gates. */
OccTargetProfileStatus occ_target_profile_validate(
    const OccTargetProfile* profile,
    char* error_message,
    size_t error_message_size
);

/* Validates an explicit platform-family + CPU-implementation pairing.
 * No host detection or implicit ISA/ABI fallback is performed. */
OccTargetProfileStatus occ_target_profile_validate_compatibility(
    const OccTargetProfile* family_profile,
    const OccTargetProfile* cpu_profile,
    char* error_message,
    size_t error_message_size
);

#ifdef __cplusplus
}
#endif

#endif
