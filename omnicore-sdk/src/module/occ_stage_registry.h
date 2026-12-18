#ifndef OCC_STAGE_REGISTRY_H
#define OCC_STAGE_REGISTRY_H

#include "../core/diagnostics.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Only these stages are authorized to produce OIR_MODULE input for the
 * independent OIR Verifier. Keep this allow-list explicit and append-only.
 * Verifier output itself is a validated handoff, not a transformation
 * producer; Codegen and arbitrary stages are never accepted here.
 */
static inline int occ_stage_is_registered_oir_module_producer(
    uint32_t stage_id
) {
    return stage_id == (uint32_t)OCC_STAGE_OIR_LOWERING ||
        stage_id == (uint32_t)OCC_STAGE_OIR_OPTIMIZER;
}

/* The optimizer consumes only artifacts emitted by the independent Verifier. */
static inline int occ_stage_is_verified_oir_producer(uint32_t stage_id) {
    return stage_id == (uint32_t)OCC_STAGE_OIR_VERIFY;
}

#ifdef __cplusplus
}
#endif

#endif
