#ifndef OMNICORE_OIR_LICM_OPERANDS_H
#define OMNICORE_OIR_LICM_OPERANDS_H

#include "oir_loop_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Checks the conservative LICM operand gate for one instruction.
 * The CFG and loop analysis must have been built from this exact validated
 * module view. The candidate must belong to loop_index; every SSA operand
 * must be defined outside that loop and dominate the preheader. Immediate
 * operands are accepted. Other operand kinds and unresolved definitions fail
 * closed. This does not validate result types or move instructions.
 */
/* Reports whether an instruction participates in any runtime-check obligation.
 * All four instruction references in each obligation are examined. */
OirStatus oir_licm_instruction_has_runtime_check_reference(
    const OirModuleView* module,
    uint32_t instruction_id,
    uint32_t* out_referenced
);

OirStatus oir_licm_instruction_operands_dominate_preheader(
    const OirModuleView* module,
    const OirCfgAnalysis* cfg,
    const OirLoopAnalysis* loops,
    uint32_t loop_index,
    uint32_t instruction_id,
    uint32_t preheader_block_id,
    uint32_t* out_eligible
);

#ifdef __cplusplus
}
#endif

#endif
