#ifndef OCC_OIR_OPTIMIZER_LICM_H
#define OCC_OIR_OPTIMIZER_LICM_H

#include "oir_optimizer_scalar.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Pass 10: conservative LICM. Returns an immutable rewritten payload and a
 * complete old-instruction-ID -> new-instruction-ID map when changed.
 * No-change returns NULL payload/map and zero counts. Caller owns outputs.
 */
OirOptimizerPassStatus oir_optimizer_licm(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t** out_old_to_new_instruction_ids,
    uint32_t* out_id_map_count,
    uint32_t* out_moved_instruction_count
);

#ifdef __cplusplus
}
#endif

#endif
