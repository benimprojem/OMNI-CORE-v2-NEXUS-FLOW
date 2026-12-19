#ifndef OCC_OIR_OPTIMIZER_SCCP_H
#define OCC_OIR_OPTIMIZER_SCCP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum OirOptimizerSccpLatticeState {
    OIR_OPTIMIZER_SCCP_UNDEFINED = 0,
    OIR_OPTIMIZER_SCCP_CONSTANT = 1,
    OIR_OPTIMIZER_SCCP_OVERDEFINED = 2
} OirOptimizerSccpLatticeState;

/*
 * Invocation-local abstract value. CONSTANT is meaningful only together
 * with its exact OIR type ID; bits are an uninterpreted canonical payload.
 * Non-CONSTANT states must have zero type_id and bits.
 */
typedef struct OirOptimizerSccpLatticeValue {
    uint32_t type_id;
    uint64_t bits;
    uint8_t state;
    uint8_t reserved[11];
} OirOptimizerSccpLatticeValue;

void oir_optimizer_sccp_lattice_undefined(
    OirOptimizerSccpLatticeValue* out_value
);
void oir_optimizer_sccp_lattice_overdefined(
    OirOptimizerSccpLatticeValue* out_value
);
int oir_optimizer_sccp_lattice_constant(
    uint32_t type_id,
    uint64_t bits,
    OirOptimizerSccpLatticeValue* out_value
);

/*
 * Computes the least upper bound in UNDEFINED < CONSTANT < OVERDEFINED.
 * Different type IDs or different constant payloads merge to OVERDEFINED.
 * Returns zero for malformed input and leaves out_value unchanged.
 */
int oir_optimizer_sccp_lattice_merge(
    const OirOptimizerSccpLatticeValue* left,
    const OirOptimizerSccpLatticeValue* right,
    OirOptimizerSccpLatticeValue* out_value
);

#ifdef __cplusplus
}
#endif

#endif
