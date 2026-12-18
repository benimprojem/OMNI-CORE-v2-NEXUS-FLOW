#ifndef OCC_OIR_OPTIMIZER_SCALAR_H
#define OCC_OIR_OPTIMIZER_SCALAR_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OIR_OPTIMIZER_PASS_NOOP 0u
#define OIR_OPTIMIZER_PASS_CONSTANT_FOLD_UNSIGNED_INTEGER 1u
#define OIR_OPTIMIZER_PASS_LOCAL_ALGEBRAIC_SIMPLIFICATION_UNSIGNED_INTEGER 2u

typedef enum OirOptimizerPassStatus {
    OIR_OPTIMIZER_PASS_CHANGED = 0,
    OIR_OPTIMIZER_PASS_NO_CHANGE = 1,
    OIR_OPTIMIZER_PASS_INVALID_ARGUMENT = 2,
    OIR_OPTIMIZER_PASS_INVALID_MODULE = 3,
    OIR_OPTIMIZER_PASS_OUT_OF_MEMORY = 4
} OirOptimizerPassStatus;

/*
 * Conservatively folds same-block unsigned integer ADD/SUB/MUL operations
 * whose operands are known constants and whose result is exactly representable.
 * Signed, CHAR/RUNE, floating, trapping and cross-block cases are left intact.
 *
 * A changed payload is returned in a newly allocated buffer owned by the
 * caller. No-change returns NULL and leaves the input bytes untouched.
 */
OirOptimizerPassStatus oir_optimizer_fold_unsigned_integer_constants(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_folded_instruction_count
);

/* Applies only local, same-block unsigned absorbing identities. */
OirOptimizerPassStatus oir_optimizer_simplify_unsigned_integer_identities(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_simplified_instruction_count
);

#ifdef __cplusplus
}
#endif

#endif
