#ifndef OMNICORE_OIR_RUNTIME_CHECK_REGISTRY_H
#define OMNICORE_OIR_RUNTIME_CHECK_REGISTRY_H

#include "oir_module_opcode.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_RUNTIME_CHECK_REGISTRY_MAJOR 1u
#define OIR_RUNTIME_CHECK_REGISTRY_MINOR 0u
#define OIR_RUNTIME_FAULT_REGISTRY_MAJOR 1u
#define OIR_RUNTIME_FAULT_REGISTRY_MINOR 0u
#define OIR_RUNTIME_CHECK_MAX_OPERANDS 8u
#define OIR_RUNTIME_FAULT_MAX_PAYLOAD_VALUES 4u
#define OIR_RUNTIME_CHECK_NO_OPERAND 0xffu

typedef enum OirRuntimeCheckKindId {
    OIR_RUNTIME_CHECK_INVALID = 0u,
    OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE = 1u,
    OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS = 2u
} OirRuntimeCheckKindId;

typedef enum OirRuntimeFaultId {
    OIR_RUNTIME_FAULT_INVALID = 0u,
    OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE = 1u,
    OIR_RUNTIME_FAULT_STRING_INDEX_OUT_OF_BOUNDS = 2u
} OirRuntimeFaultId;

typedef enum OirRuntimeCheckFlag {
    OIR_RUNTIME_CHECK_FLAG_NON_TRAPPING_PREDICATE = 1u << 0,
    OIR_RUNTIME_CHECK_FLAG_READS_RUNTIME_METADATA = 1u << 1
} OirRuntimeCheckFlag;

typedef struct OirRuntimeCheckKindDescriptor {
    uint32_t check_kind_id;
    const char* name;
    uint8_t operand_count;
    uint8_t checked_value_operand;
    uint8_t constraint_type_operand;
    uint8_t constraint_type_value_operand;
    uint8_t fault_id;
    uint32_t operand_kind_mask[OIR_RUNTIME_CHECK_MAX_OPERANDS];
    uint32_t flags;
} OirRuntimeCheckKindDescriptor;

typedef struct OirRuntimeFaultDescriptor {
    uint32_t fault_id;
    const char* name;
    uint32_t check_kind_id;
    uint8_t payload_value_count;
    uint8_t payload_source_operand[OIR_RUNTIME_FAULT_MAX_PAYLOAD_VALUES];
} OirRuntimeFaultDescriptor;

/* Immutable built-in descriptors. IDs are stable wire identifiers, not enum ordinals. */
const OirRuntimeCheckKindDescriptor* oir_runtime_check_kind_lookup(uint32_t check_kind_id);
const OirRuntimeFaultDescriptor* oir_runtime_fault_lookup(uint32_t fault_id);
uint32_t oir_runtime_check_kind_count(void);
uint32_t oir_runtime_fault_count(void);

/* Structural validation only; semantic value/type relationships remain Verifier duties. */
int oir_runtime_check_validate_shape(
    uint32_t check_kind_id,
    const uint32_t* operand_kinds,
    uint32_t operand_count
);
int oir_runtime_fault_validate_shape(
    uint32_t fault_id,
    uint32_t check_kind_id,
    uint32_t payload_value_count
);

#ifdef __cplusplus
}
#endif

#endif
