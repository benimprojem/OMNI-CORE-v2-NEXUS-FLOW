#include "oir_runtime_check_registry.h"

#include <stddef.h>

#define VALUE OIR_OPERAND_VALUE
#define TYPE OIR_OPERAND_TYPE

static const OirRuntimeCheckKindDescriptor g_check_kinds[] = {
    {
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE,
        "scalar.target.range",
        2u,
        0u,
        1u,
        OIR_RUNTIME_CHECK_NO_OPERAND,
        OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE,
        { VALUE, TYPE, 0u, 0u, 0u, 0u, 0u, 0u },
        OIR_RUNTIME_CHECK_FLAG_NON_TRAPPING_PREDICATE
    },
    {
        OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS,
        "string.byte.index.bounds",
        2u,
        1u,
        OIR_RUNTIME_CHECK_NO_OPERAND,
        0u,
        OIR_RUNTIME_FAULT_STRING_INDEX_OUT_OF_BOUNDS,
        { VALUE, VALUE, 0u, 0u, 0u, 0u, 0u, 0u },
        OIR_RUNTIME_CHECK_FLAG_NON_TRAPPING_PREDICATE |
            OIR_RUNTIME_CHECK_FLAG_READS_RUNTIME_METADATA
    }
};

static const OirRuntimeFaultDescriptor g_faults[] = {
    {
        OIR_RUNTIME_FAULT_INVALID_SCALAR_VALUE,
        "invalid.scalar.value",
        OIR_RUNTIME_CHECK_SCALAR_TARGET_RANGE,
        1u,
        { 0u, 0u, 0u, 0u }
    },
    {
        OIR_RUNTIME_FAULT_STRING_INDEX_OUT_OF_BOUNDS,
        "string.index.out.of.bounds",
        OIR_RUNTIME_CHECK_STRING_BYTE_INDEX_BOUNDS,
        1u,
        { 1u, 0u, 0u, 0u }
    }
};

const OirRuntimeCheckKindDescriptor* oir_runtime_check_kind_lookup(uint32_t id) {
    size_t i;
    for (i = 0u; i < sizeof(g_check_kinds) / sizeof(g_check_kinds[0]); ++i) {
        if (g_check_kinds[i].check_kind_id == id) return &g_check_kinds[i];
    }
    return NULL;
}

const OirRuntimeFaultDescriptor* oir_runtime_fault_lookup(uint32_t id) {
    size_t i;
    for (i = 0u; i < sizeof(g_faults) / sizeof(g_faults[0]); ++i) {
        if (g_faults[i].fault_id == id) return &g_faults[i];
    }
    return NULL;
}

uint32_t oir_runtime_check_kind_count(void) {
    return (uint32_t)(sizeof(g_check_kinds) / sizeof(g_check_kinds[0]));
}

uint32_t oir_runtime_fault_count(void) {
    return (uint32_t)(sizeof(g_faults) / sizeof(g_faults[0]));
}

int oir_runtime_check_validate_shape(
    uint32_t id,
    const uint32_t* kinds,
    uint32_t count
) {
    const OirRuntimeCheckKindDescriptor* d = oir_runtime_check_kind_lookup(id);
    uint32_t i;
    if (!d || count != d->operand_count || !kinds) return 0;
    for (i = 0u; i < count; ++i) {
        uint32_t kind = kinds[i];
        if (!kind || (kind & (kind - 1u)) != 0u ||
            (d->operand_kind_mask[i] & kind) == 0u) return 0;
    }
    return 1;
}

int oir_runtime_fault_validate_shape(
    uint32_t fault_id,
    uint32_t check_kind_id,
    uint32_t payload_count
) {
    const OirRuntimeFaultDescriptor* d = oir_runtime_fault_lookup(fault_id);
    return d && d->check_kind_id == check_kind_id &&
        d->payload_value_count == payload_count;
}

#undef VALUE
#undef TYPE
