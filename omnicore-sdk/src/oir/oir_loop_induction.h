#ifndef OCC_OIR_LOOP_INDUCTION_H
#define OCC_OIR_LOOP_INDUCTION_H

#include "oir_loop_analysis.h"
#include "oir_module.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OirLoopInductionInfo {
    uint32_t header_block_id;
    uint32_t preheader_block_id;
    uint32_t latch_block_id;
    uint32_t induction_value_id;
    uint32_t initial_value_id;
    uint32_t update_value_id;
    uint32_t update_instruction_id;
    uint32_t step_value_id;
    uint32_t bound_value_id;
    uint32_t condition_instruction_id;
    uint32_t multiply_instruction_id;
    uint32_t multiply_result_value_id;
    uint32_t stride_value_id;
    uint64_t initial_immediate;
    uint64_t step_immediate;
    uint64_t bound_immediate;
    uint64_t trip_count;
    uint64_t stride_immediate;
    uint64_t initial_product;
    uint64_t recurrence_delta;
    uint64_t final_product;
    uint16_t integer_bit_width;
    uint16_t reserved;
} OirLoopInductionInfo;

/* Recognizes one canonical unsigned integer induction parameter in a
 * single-latch, post-tested CMP_LT loop with one preheader and exactly two
 * incoming CFG edges. Initial, step and bound must be representable constants;
 * the exact trip count and induction no-overflow range must be proven.
 * Current support is 8/16/32/64-bit only. A single loop-local MUL of the
 * induction value by an invariant constant stride is recognized only when
 * the initial product, recurrence delta and final product are representable.
 * This is analysis only: no IR mutation or overflow assumption is made.
 * Unsupported forms return no-change.
 */
OirStatus oir_loop_induction_analyze(
    const OirModuleView* module,
    const OirCfgAnalysis* cfg,
    const OirLoopAnalysis* loops,
    uint32_t loop_index,
    OirLoopInductionInfo* out_info,
    uint32_t* out_eligible
);

#ifdef __cplusplus
}
#endif
#endif
