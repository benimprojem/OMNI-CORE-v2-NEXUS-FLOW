#ifndef OCC_OIR_OPTIMIZER_SCHEDULE_H
#define OCC_OIR_OPTIMIZER_SCHEDULE_H

#include "oir_optimizer_scalar.h"
#include "../target/target_profile.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_OPTIMIZER_SCHEDULE_MAX_BLOCK_INSTRUCTIONS 256u

int oir_optimizer_schedule_validate_cpu_profile(
    const OccTargetDevice* cpu
);

/* Pass 13: deterministic target-aware list scheduling of safe scalar
 * instructions inside one basic block. The caller supplies an already
 * validated, evidence-complete CPU implementation record. The returned
 * old-to-new map is indexed by old instruction ID minus one.
 */
OirOptimizerPassStatus oir_optimizer_schedule_basic_blocks(
    const uint8_t* module_payload,
    size_t module_payload_length,
    const OccTargetDevice* cpu,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids,
    uint32_t* out_id_map_count,
    uint32_t* out_reordered_block_count,
    uint32_t* out_moved_instruction_count
);

#ifdef __cplusplus
}
#endif
#endif
