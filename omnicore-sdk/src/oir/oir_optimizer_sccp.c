#include "oir_optimizer_sccp.h"

#include <string.h>

static int lattice_value_valid(const OirOptimizerSccpLatticeValue* value) {
    size_t i;
    if (!value) return 0;
    for (i = 0u; i < sizeof(value->reserved); ++i)
        if (value->reserved[i] != 0u) return 0;
    switch ((OirOptimizerSccpLatticeState)value->state) {
        case OIR_OPTIMIZER_SCCP_UNDEFINED:
        case OIR_OPTIMIZER_SCCP_OVERDEFINED:
            return value->type_id == 0u && value->bits == 0u;
        case OIR_OPTIMIZER_SCCP_CONSTANT:
            return value->type_id != 0u;
        default:
            return 0;
    }
}

void oir_optimizer_sccp_lattice_undefined(
    OirOptimizerSccpLatticeValue* out_value
) {
    if (!out_value) return;
    memset(out_value, 0, sizeof(*out_value));
    out_value->state = (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED;
}

void oir_optimizer_sccp_lattice_overdefined(
    OirOptimizerSccpLatticeValue* out_value
) {
    if (!out_value) return;
    memset(out_value, 0, sizeof(*out_value));
    out_value->state = (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED;
}

int oir_optimizer_sccp_lattice_constant(
    uint32_t type_id,
    uint64_t bits,
    OirOptimizerSccpLatticeValue* out_value
) {
    OirOptimizerSccpLatticeValue value;
    if (!out_value || type_id == 0u) return 0;
    memset(&value, 0, sizeof(value));
    value.type_id = type_id;
    value.bits = bits;
    value.state = (uint8_t)OIR_OPTIMIZER_SCCP_CONSTANT;
    *out_value = value;
    return 1;
}

int oir_optimizer_sccp_lattice_merge(
    const OirOptimizerSccpLatticeValue* left,
    const OirOptimizerSccpLatticeValue* right,
    OirOptimizerSccpLatticeValue* out_value
) {
    OirOptimizerSccpLatticeValue merged;
    if (!out_value || !lattice_value_valid(left) ||
        !lattice_value_valid(right)) return 0;

    if (left->state == (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED) {
        merged = *right;
    } else if (right->state ==
        (uint8_t)OIR_OPTIMIZER_SCCP_UNDEFINED) {
        merged = *left;
    } else if (left->state ==
            (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED ||
        right->state ==
            (uint8_t)OIR_OPTIMIZER_SCCP_OVERDEFINED) {
        oir_optimizer_sccp_lattice_overdefined(&merged);
    } else if (left->type_id == right->type_id &&
        left->bits == right->bits) {
        merged = *left;
    } else {
        oir_optimizer_sccp_lattice_overdefined(&merged);
    }

    *out_value = merged;
    return 1;
}
