# O2 Pass 9 — Redundant Comparison and Conditional Branch Simplification

**Document ID:** OC2-OIR-OPTIMIZER-O2-BRANCH-001  
**Version:** 1.0.00  
**Status:** Design gate — implementation not yet enabled  
**Language scope:** C11 implementation; OIR is the input contract

## 1. Purpose

Pass 9 consumes the typed executable-edge and value facts produced by Pass 8 SCCP. It converts a conditional branch into an unconditional branch only when SCCP proves the condition to be a canonical boolean constant and the selected CFG successor is unambiguous.

SCCP already rewrites supported constant comparisons to `CONST_BOOL`. Pass 9 does not independently reinterpret comparison operators, signed arithmetic, or integer conditions. It uses the exact typed SCCP result and the validated branch structure.

## 2. Pipeline and verification

The O2 sequence is:

1. Pass 6 — same-block conservative CSE.
2. Pass 7 — conservative block-parameter copy propagation.
3. Pass 8 — SCCP analysis and eligible scalar constant rewrite.
4. Independent OIR Verifier.
5. Pass 9 — constant conditional-branch simplification.
6. Independent OIR Verifier.

The stage DLL must reject Pass 9 requests below O2. Host `--o2` remains disabled until the complete O2 pass set and host-controlled verification loop are implemented.

## 3. Eligibility

A conditional branch is eligible only when all conditions hold:

- Its instruction shape is accepted by the shared CFG analysis and independent Verifier.
- Its condition operand is a VALUE reference with a valid one-based value ID.
- The condition value has exact BOOLEAN type identity (not integer-like or pointer).
- SCCP reports CONSTANT with the same exact type ID and canonical payload 0 or 1.
- The condition is defined and available according to validated OIR semantics.
- The branch instruction and its related check/trap instructions are not referenced by any runtime-check obligation.
- The branch has no unknown flags, metadata, sidecar, or extension semantics that the pass cannot preserve.

OVERDEFINED, UNDEFINED, non-boolean, malformed, or unknown facts are never simplified. The pass does not infer a condition from opcode names or immediate bit patterns alone.

## 4. Branch and edge rewrite

For an eligible `COND_BRANCH(condition, true_target, false_target)`:

- Select successor slot 0 for canonical true and slot 1 for canonical false, matching the OIR conditional-branch contract.
- Change the terminator opcode to `BRANCH`.
- Rebuild its operand range with exactly the selected BLOCK target operand.
- Keep the terminator instruction ID, block ID, position, and all non-terminator instruction IDs unchanged.
- Preserve the selected successor's edge arguments, changing their successor index to 0 because the rewritten unconditional branch has one successor slot.
- Remove edge-argument records belonging only to the unselected successor.
- Preserve argument indices and value IDs on the selected edge exactly; do not synthesize, delete, or reorder destination block parameters.
- Rebuild the edge-argument table deterministically in original canonical order.

Parallel successor slots targeting the same block remain distinct before selection. The selected slot, not destination block identity, determines which edge arguments survive.

## 5. Runtime and metadata safety

The pass must not rewrite a branch if it is named by any runtime-check obligation as a subject, check, branch, or trap instruction. It must preserve runtime-check payloads and all obligation records. It must preserve block parameters, function signatures, type/value tables, address-space/pointer/memory/effect tables, strings, registries, and external artifact sidecars.

Unknown metadata or sidecars fail closed. No block deletion, instruction deletion, ID compaction, block merging, edge redirection, or arbitrary value substitution is permitted.

## 6. Determinism and failure behavior

- Traverse instructions and edge-argument records in ascending canonical OIR order.
- Produce identical bytes for identical input and SCCP facts.
- Validate all referenced IDs, operand ranges, successor slots, edge argument uniqueness/completeness, and exact condition type before writing.
- On malformed input, return an error and leave output bytes and output counters unchanged/zero.
- If no branch is eligible, return a valid unchanged OIR_MODULE representation or the documented NO_CHANGE result; never partially mutate caller input.
- Check all allocation-size arithmetic and clean up every temporary allocation on all failure paths.

## 7. Explicit non-goals

Pass 9 does not perform general comparison algebra, signed comparison evaluation, integer truthiness conversion, CFG block deletion, unreachable-block pruning, branch threading, phi/block-parameter elimination, DCE, memory/alias analysis, load/store motion, vectorization, instruction scheduling, or Codegen.

## 8. Required tests

- True and false constant conditions select the corresponding successor slot.
- Parallel edges to the same destination retain only the selected slot's argument vector.
- Distinct selected/unselected edge argument vectors are preserved exactly.
- Block parameter records and all stable IDs remain unchanged.
- Runtime-check-referenced branch is skipped with obligation/payload preservation.
- Non-boolean condition, UNDEFINED, OVERDEFINED, malformed lattice, invalid IDs, incomplete/duplicate edge arguments, and unknown sidecars fail closed or remain unchanged as specified.
- No-eligible-branch and repeated-pass idempotence.
- Independent Verifier accepts every rewritten artifact.
- Windows, Linux, macOS, ASan/UBSan, and Valgrind CI.

## 9. Completion gate

Pass 9 is complete only after the C11 implementation, direct tests, stage-DLL dispatch, independent Verifier integration, all required CI jobs, and this document's status are updated. Until then, host `--o2` stays disabled.
