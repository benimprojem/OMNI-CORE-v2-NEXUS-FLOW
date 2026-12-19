#include "oir_optimizer_sccp.h"

#include <assert.h>
#include <string.h>

static void expect_state(
    const OirOptimizerSccpLatticeValue* value,
    OirOptimizerSccpLatticeState state
) {
    assert(value->state == (uint8_t)state);
    if (state != OIR_OPTIMIZER_SCCP_CONSTANT) {
        assert(value->type_id == 0u);
        assert(value->bits == 0u);
    }
}

int main(void) {
    OirOptimizerSccpLatticeValue undefined_value;
    OirOptimizerSccpLatticeValue overdefined_value;
    OirOptimizerSccpLatticeValue constant_a;
    OirOptimizerSccpLatticeValue constant_a_copy;
    OirOptimizerSccpLatticeValue constant_b;
    OirOptimizerSccpLatticeValue type_mismatch;
    OirOptimizerSccpLatticeValue merged;
    OirOptimizerSccpLatticeValue invalid;

    oir_optimizer_sccp_lattice_undefined(&undefined_value);
    oir_optimizer_sccp_lattice_overdefined(&overdefined_value);
    assert(oir_optimizer_sccp_lattice_constant(3u, UINT64_C(0x1234),
        &constant_a));
    assert(oir_optimizer_sccp_lattice_constant(3u, UINT64_C(0x1234),
        &constant_a_copy));
    assert(oir_optimizer_sccp_lattice_constant(3u, UINT64_C(0x1235),
        &constant_b));
    assert(oir_optimizer_sccp_lattice_constant(4u, UINT64_C(0x1234),
        &type_mismatch));

    /* UNDEFINED is the identity element. */
    assert(oir_optimizer_sccp_lattice_merge(&undefined_value, &constant_a,
        &merged));
    assert(memcmp(&merged, &constant_a, sizeof(merged)) == 0);
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &undefined_value,
        &merged));
    assert(memcmp(&merged, &constant_a, sizeof(merged)) == 0);

    /* Equal exact typed constants remain constant. */
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &constant_a_copy,
        &merged));
    assert(memcmp(&merged, &constant_a, sizeof(merged)) == 0);

    /* Different bits or different OIR type identities become OVERDEFINED. */
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &constant_b,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &type_mismatch,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);

    /* OVERDEFINED absorbs all further merges. */
    assert(oir_optimizer_sccp_lattice_merge(&constant_a, &overdefined_value,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);
    assert(oir_optimizer_sccp_lattice_merge(&overdefined_value, &undefined_value,
        &merged));
    expect_state(&merged, OIR_OPTIMIZER_SCCP_OVERDEFINED);

    /* Invalid states and non-canonical bottom/top values fail closed. */
    invalid = constant_a;
    invalid.reserved[2] = 1u;
    merged = constant_b;
    assert(!oir_optimizer_sccp_lattice_merge(&invalid, &constant_a, &merged));
    assert(memcmp(&merged, &constant_b, sizeof(merged)) == 0);
    invalid = undefined_value;
    invalid.bits = 1u;
    assert(!oir_optimizer_sccp_lattice_merge(&invalid, &constant_a, &merged));
    invalid = constant_a;
    invalid.state = 99u;
    assert(!oir_optimizer_sccp_lattice_merge(&invalid, &constant_a, &merged));

    assert(!oir_optimizer_sccp_lattice_constant(0u, 0u, &merged));
    return 0;
}
