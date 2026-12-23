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
#define OIR_OPTIMIZER_PASS_LOCAL_SSA_VALUE_FORWARDING 3u
#define OIR_OPTIMIZER_PASS_LOCAL_CFG_CLEANUP 4u
#define OIR_OPTIMIZER_PASS_DEAD_PURE_VALUE_ELIMINATION 5u
#define OIR_OPTIMIZER_PASS_LOCAL_COMMON_SUBEXPRESSION_ELIMINATION 6u
#define OIR_OPTIMIZER_PASS_BLOCK_PARAMETER_COPY_PROPAGATION 7u
#define OIR_OPTIMIZER_PASS_SPARSE_CONDITIONAL_CONSTANT_PROPAGATION 8u
#define OIR_OPTIMIZER_PASS_REDUNDANT_BRANCH_SIMPLIFICATION 9u
#define OIR_OPTIMIZER_PASS_LOOP_INVARIANT_CODE_MOTION 10u
#define OIR_OPTIMIZER_PASS_LOOP_STRENGTH_REDUCTION 11u
#define OIR_OPTIMIZER_PASS_LOOP_UNROLLING 12u
#define OIR_OPTIMIZER_PASS_TARGET_AWARE_BASIC_BLOCK_SCHEDULING 13u

typedef enum OirOptimizerPassStatus {
    OIR_OPTIMIZER_PASS_CHANGED = 0,
    OIR_OPTIMIZER_PASS_NO_CHANGE = 1,
    OIR_OPTIMIZER_PASS_INVALID_ARGUMENT = 2,
    OIR_OPTIMIZER_PASS_INVALID_MODULE = 3,
    OIR_OPTIMIZER_PASS_OUT_OF_MEMORY = 4
} OirOptimizerPassStatus;

/*
 * Pass 1: folds eligible same-block unsigned integer binary operations when
 * both operands are earlier constants, plus unary BIT_NOT and unsigned
 * comparisons. Comparisons of an identical SSA integer value are folded to
 * canonical bool constants for signed and unsigned integer types. Same-block
 * unsigned constant BIT_SHL/BIT_SHR are also folded;
 * the count may use a different unsigned width and counts >= the left width
 * produce zero. Signed/dynamic counts and unsupported widths are unchanged.
 * Arithmetic results must be exactly representable.
 *
 * Pass 2: applies the registered local absorbing identities when exactly one
 * operand is a same-block constant. The other SSA definition is preserved.
 * It folds identical unsigned SSA operands for x - x and x XOR x to zero; identical signed integer SSA operands are also folded for x XOR x (bitwise identity only).
 *
 * Both passes fail closed for unsupported types, cross-block facts, runtime
 * obligations and operations whose semantics are not proven safe. A changed
 * payload is returned in a newly allocated caller-owned buffer; no-change
 * returns NULL and leaves the input bytes untouched.
 */
OirOptimizerPassStatus oir_optimizer_fold_unsigned_integer_constants(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_folded_instruction_count
);

/* Removes unused PURE, non-trapping result definitions and remaps all
 * OIR_MODULE instruction/value references. Unknown opcode effects are roots.
 * Artifact sidecars with opaque OIR IDs are rejected by the stage wrapper.
 */
OirOptimizerPassStatus oir_optimizer_cleanup_local_cfg(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_collapsed_branch_count
);

OirOptimizerPassStatus oir_optimizer_eliminate_dead_pure_values(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_removed_instruction_count
);

/* Pass 4 collapses identical-destination conditional branches and resolves
 * same-block canonical const.bool (0/1) conditions, only when block parameters,
 * edge arguments and runtime-check obligations are absent. IDs remain stable. */

/* Local unsigned SSA forwarding. Preserves IDs and rewrites VALUE uses only.
 * The initial implementation rejects auxiliary SSA-reference tables and
 * requires canonical same-block instruction/operand ranges.
 */
OirOptimizerPassStatus oir_optimizer_forward_local_ssa_values(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_forwarded_use_count
);

/* Applies only local, same-block unsigned absorbing identities. */
OirOptimizerPassStatus oir_optimizer_simplify_unsigned_integer_identities(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_simplified_instruction_count
);

/* Pass 6: conservative same-block unsigned bitwise CSE; preserves all IDs. */
OirOptimizerPassStatus oir_optimizer_eliminate_local_common_subexpressions(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_rewritten_use_count
);

/* Pass 7: forwards a non-entry block parameter only when every incoming CFG
 * edge supplies the same SSA value and that value dominates every rewritten
 * instruction use. Only instruction VALUE operands are redirected; block
 * parameter and edge-argument records remain unchanged. IDs are preserved. */
OirOptimizerPassStatus oir_optimizer_forward_block_parameter_aliases(
    const uint8_t* module_payload,
    size_t module_payload_length,
    uint8_t** out_payload,
    size_t* out_payload_length,
    uint32_t* out_forwarded_use_count
);

#ifdef __cplusplus
}
#endif

#endif
