#include "oir_runtime_check_registry.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void) {
    const OirRuntimeCheckKindDescriptor* scalar;
    const OirRuntimeCheckKindDescriptor* bounds;
    const OirRuntimeFaultDescriptor* scalar_fault;
    const OirRuntimeFaultDescriptor* bounds_fault;
    const uint32_t scalar_operands[] = { OIR_OPERAND_VALUE, OIR_OPERAND_TYPE };
    const uint32_t bounds_operands[] = { OIR_OPERAND_VALUE, OIR_OPERAND_VALUE };
    const uint32_t invalid_operands[] = { OIR_OPERAND_TYPE, OIR_OPERAND_VALUE };

    const uint32_t check_shape[] = {
        OIR_OPERAND_INTEGER_IMMEDIATE, OIR_OPERAND_VALUE, OIR_OPERAND_TYPE
    };
    const uint32_t bounds_check_shape[] = {
        OIR_OPERAND_INTEGER_IMMEDIATE, OIR_OPERAND_VALUE, OIR_OPERAND_VALUE
    };
    const uint32_t trap_shape[] = {
        OIR_OPERAND_INTEGER_IMMEDIATE, OIR_OPERAND_INTEGER_IMMEDIATE,
        OIR_OPERAND_VALUE
    };
    const uint32_t invalid_check_shape[] = {
        OIR_OPERAND_INTEGER_IMMEDIATE, OIR_OPERAND_TYPE, OIR_OPERAND_VALUE
    };

    assert(oir_opcode_lookup(OIR_OP_CHECK) != NULL);
    assert(oir_opcode_lookup(OIR_OP_TRAP) != NULL);
    assert(oir_opcode_lookup_name("check") != NULL);
    assert(oir_opcode_lookup_name("trap") != NULL);
    assert(oir_opcode_validate_shape(OIR_OP_CHECK, check_shape, 3u, 1));
    assert(oir_opcode_validate_shape(OIR_OP_CHECK, bounds_check_shape, 3u, 1));
    /* The opcode layer accepts the generic VALUE/TYPE envelope; the
       selected check-kind descriptor rejects this reversed scalar shape. */
    assert(oir_opcode_validate_shape(OIR_OP_CHECK, invalid_check_shape, 3u, 1));
    assert(!oir_runtime_check_validate_shape(OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE,
        &invalid_check_shape[1], 2u));
    assert(!oir_opcode_validate_shape(OIR_OP_CHECK, check_shape, 3u, 0));
    assert(oir_opcode_validate_shape(OIR_OP_TRAP, trap_shape, 3u, 0));
    assert(!oir_opcode_validate_shape(OIR_OP_TRAP, trap_shape, 3u, 1));
    assert((oir_opcode_lookup(OIR_OP_CHECK)->flags & OIR_OPCODE_FLAG_PURE) == 0u);
    assert((oir_opcode_lookup(OIR_OP_TRAP)->flags & OIR_OPCODE_FLAG_TERMINATOR) != 0u);
    assert((oir_opcode_lookup(OIR_OP_TRAP)->flags & OIR_OPCODE_FLAG_MAY_TRAP) != 0u);

    assert(OIR_OPCODE_REGISTRY_MAJOR == 1u);
    assert(OIR_OPCODE_REGISTRY_MINOR == 3u);
    assert(OIR_RUNTIME_CHECK_REGISTRY_MAJOR == 1u);
    assert(OIR_RUNTIME_CHECK_REGISTRY_MINOR == 0u);
    assert(OIR_RUNTIME_FAULT_REGISTRY_MAJOR == 1u);
    assert(OIR_RUNTIME_FAULT_REGISTRY_MINOR == 0u);
    assert(oir_runtime_check_kind_count() == 2u);
    assert(oir_runtime_fault_count() == 2u);

    scalar = oir_runtime_check_kind_lookup(OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE);
    bounds = oir_runtime_check_kind_lookup(OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS);
    assert(scalar && strcmp(scalar->name, "scalar.target.range") == 0);
    assert(bounds && strcmp(bounds->name, "string.byte.index.bounds") == 0);
    assert(scalar->operand_count == 2u && scalar->checked_value_operand == 0u);
    assert(scalar->constraint_type_operand == 1u);
    assert(scalar->constraint_type_value_operand == OIR_RUNTIME_CHECK_NO_OPERAND);
    assert(bounds->operand_count == 2u && bounds->checked_value_operand == 1u);
    assert(bounds->constraint_type_operand == OIR_RUNTIME_CHECK_NO_OPERAND);
    assert(bounds->constraint_type_value_operand == 0u);
    assert((bounds->flags & OIR_RUNTIME_CHECK_FLAG_READS_RUNTIME_METADATA) != 0u);

    assert(oir_runtime_check_validate_shape(
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE, scalar_operands, 2u));
    assert(oir_runtime_check_validate_shape(
        OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS, bounds_operands, 2u));
    assert(!oir_runtime_check_validate_shape(
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE, invalid_operands, 2u));
    assert(!oir_runtime_check_validate_shape(
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE, scalar_operands, 1u));
    assert(!oir_runtime_check_validate_shape(999u, scalar_operands, 2u));

    scalar_fault = oir_runtime_fault_lookup(OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE);
    bounds_fault = oir_runtime_fault_lookup(OIR_RUNTIME_FAULT_STRING_INDEX_OUT_OF_BOUNDS);
    assert(scalar_fault && strcmp(scalar_fault->name, "invalid.scalar.value") == 0);
    assert(bounds_fault && strcmp(bounds_fault->name, "string.index.out.of.bounds") == 0);
    assert(scalar_fault->payload_value_count == 1u &&
        scalar_fault->payload_source_operand[0] == 0u);
    assert(bounds_fault->payload_value_count == 1u &&
        bounds_fault->payload_source_operand[0] == 1u);
    assert(oir_runtime_fault_validate_shape(
        OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE,
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 1u));
    assert(oir_runtime_fault_validate_shape(
        OIR_RUNTIME_FAULT_STRING_INDEX_OUT_OF_BOUNDS,
        OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS, 1u));
    assert(!oir_runtime_fault_validate_shape(
        OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE,
        OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS, 1u));
    assert(!oir_runtime_fault_validate_shape(
        OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE,
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE, 2u));
    assert(!oir_runtime_fault_lookup(999u));
    assert(!oir_runtime_check_kind_lookup(OIR_RUNTIME_CHECK_INVALID));
    return 0;
}
