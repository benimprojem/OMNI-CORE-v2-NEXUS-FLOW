#ifndef OMNICORE_OIR_LICM_ELIGIBILITY_H
#define OMNICORE_OIR_LICM_ELIGIBILITY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * First LICM gate only: classify opcodes whose descriptor proves a
 * side-effect-free, non-trapping result-producing opcode. This does not establish
 * operand invariance, dominance, runtime-check safety, or metadata remapping.
 * Unknown opcodes are rejected.
 */
int oir_licm_opcode_has_safe_effects(uint16_t opcode_id);

#ifdef __cplusplus
}
#endif

#endif
