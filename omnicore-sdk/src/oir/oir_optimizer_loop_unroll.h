#ifndef OCC_OIR_OPTIMIZER_LOOP_UNROLL_H
#define OCC_OIR_OPTIMIZER_LOOP_UNROLL_H

#include "oir_optimizer_scalar.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pass 12: bounded unrolling of one canonical single-block post-tested loop.
 * Clone arrays are parallel and caller-owned; clone_origin_ids[i] identifies
 * the original instruction represented by clone_instruction_ids[i].
 */
OirOptimizerPassStatus oir_optimizer_loop_unroll(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids,
    uint32_t* out_id_map_count,
    uint32_t** out_clone_instruction_ids,
    uint32_t** out_clone_origin_ids,
    uint32_t* out_clone_count,
    uint32_t* out_unrolled_iteration_count
);

#ifdef __cplusplus
}
#endif
#endif
