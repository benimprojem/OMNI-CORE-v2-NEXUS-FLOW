#ifndef OMNICORE_OIR_LICM_TYPES_H
#define OMNICORE_OIR_LICM_TYPES_H

#include "oir_module.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Conservative O3 LICM type gate. This is not a replacement for the
 * independent OIR Verifier: callers must supply an already verified module.
 * Unknown, aggregate, pointer, function, vector and unsupported opcode forms
 * are rejected without modifying the module.
 */
OirStatus oir_licm_instruction_has_safe_types(
    const OirModuleView* module,
    uint32_t instruction_id,
    uint32_t* out_eligible
);

#ifdef __cplusplus
}
#endif

#endif
