#ifndef OCC_OIR_OPTIMIZER_STRENGTH_REDUCTION_H
#define OCC_OIR_OPTIMIZER_STRENGTH_REDUCTION_H

#include "oir_optimizer_scalar.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pass 11: replace one proven loop-local MUL(induction, constant_stride)
 * with a header recurrence parameter. Outputs are owned by the caller.
 * A no-change result leaves all outputs empty.
 */
OirOptimizerPassStatus oir_optimizer_loop_strength_reduction(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids,
    uint32_t* out_id_map_count,
    uint32_t out_generated_instruction_ids[3],
    uint32_t* out_replaced_multiply_instruction_id
);

#ifdef __cplusplus
}
#endif
#endif
