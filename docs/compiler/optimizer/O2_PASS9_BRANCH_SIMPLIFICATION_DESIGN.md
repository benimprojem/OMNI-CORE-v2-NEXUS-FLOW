# O2 Pass 9 — Redundant Comparison and Conditional Branch Simplification

**Document ID:** OC2-OIR-OPTIMIZER-O2-PASS9-001  
**Version:** 1.0.00  
**Status:** COMPLETE for the documented conservative boolean-branch subset. C11 API, O2 stage dispatch, direct tests, runtime-check branch preservation and independent Verifier integration passed exact CI run `50514375049` (5/5). Host `--o2` is enabled after host-controlled per-pass Verifier orchestration passed exact cumulative CI run `50515013428` (5/5).  
**Scope:** C11 OIR optimizer pass; no Codegen dependency

## 1. Purpose

Pass 9 consumes the scalar facts established by Pass 8 SCCP and simplifies a conditional branch only when its condition is proven to be an exact boolean constant. Pass 8 already rewrites supported constant comparison results to typed `CONST_BOOL` producers; Pass 9 uses those results to replace `COND_BRANCH` with `BRANCH`.

The first implementation deliberately does not invent new comparison semantics, perform speculative comparison identities, delete unreachable blocks, merge blocks, compact IDs or schedule instructions. Its job is to make the selected control-flow edge explicit while keeping the OIR graph structurally valid.

## 2. Pipeline contract

1. Input is an OIR_MODULE artifact produced by the independent Verifier.
2. Pass 8 SCCP analysis runs on the input and supplies the typed lattice.
3. Only a `CONSTANT` value whose OIR type is BOOLEAN, whose lattice type ID exactly matches the value type ID, and whose payload is 0 or 1 may select a branch.
4. `OVERDEFINED` and `UNDEFINED` conditions are unchanged.
5. A changed module is serialized to a distinct output buffer and must be accepted by the independent Verifier before another pass consumes it.
6. Pass ID 9 is available only at optimization level O2 or higher. Host `--o2` is enabled after the complete O2 pass set and host verification chain closed; exact CI run `50515013428` passed 5/5.

## 3. Branch transformation

OIR conditional branch operand order is:

- operand 0: condition VALUE
- operand 1: true successor BLOCK (successor index 0)
- operand 2: false successor BLOCK (successor index 1)

When the condition is constant:

- true (1): select successor index 0;
- false (0): select successor index 1.

The instruction is rewritten in place:

- opcode: `OIR_OP_COND_BRANCH` → `OIR_OP_BRANCH`;
- result value ID remains 0;
- instruction ID, block ID and instruction position remain unchanged;
- the operand range becomes exactly one BLOCK operand containing the selected target;
- all unrelated instructions and operands retain their semantic identity.

No instruction ID, value ID, block ID or function ID is renumbered.

## 4. Edge-argument table reconstruction

Schema 1.5+ edge arguments are keyed by terminator instruction ID and successor index. The branch rewrite must rebuild this table together with the operand table.

For the rewritten terminator:

- discard every edge-argument record belonging to the unselected successor slot;
- retain every record belonging to the selected successor slot;
- normalize the selected successor index to 0 because `OIR_OP_BRANCH` has one successor;
- preserve argument indices and value IDs exactly;
- retain the canonical sort order by terminator ID, successor index and argument index.

For every other terminator, copy all edge-argument records unchanged.

The selected edge's argument list must remain complete and type-correct for the target block parameters. The independent Verifier remains the final authority for this property. Missing, duplicate, reordered, out-of-range or type-incompatible records fail closed; they are never repaired by guessing.

The unselected destination block and its instructions remain in the module. Pass 9 does not delete unreachable blocks or rewrite other predecessors.

## 5. Runtime checks and sidecars

A conditional branch is not rewritten when a runtime-check obligation references its instruction ID as the subject, check, branch or trap instruction. Such a branch remains unchanged.

The pass preserves:

- runtime-check obligations and payload;
- source maps and conversion maps;
- metadata and unknown optional artifact sections;
- function/type tables, block parameters and all non-selected edge arguments;
- address-space, pointer, memory-access and function-effect tables.

Because instruction, value and block IDs remain stable, external ID-based sidecars are copied unchanged. Unknown required sections or malformed sidecars fail closed. The pass must never silently drop or stale a sidecar.

## 6. Non-goals for version 1

- No new `CMP_EQ`/ordering identity folds such as `x == x`; comparison constant production belongs to the existing Pass 8 allow-list.
- No floating-point comparison identities or assumptions about NaN.
- No signed-overflow, division, remainder, shift or other MAY_TRAP evaluation.
- No block deletion, unreachable-code elimination, block merging, edge redirection, ID compaction or arbitrary SSA operand forwarding.
- No memory/alias optimization.
- No target-specific lowering or Codegen.

## 7. Failure and no-change policy

Return NO_CHANGE for a well-formed input when no reachable conditional branch has a proven boolean constant or when every candidate is protected by a runtime-check obligation.

Fail closed on:

- malformed branch operand count or kinds;
- invalid condition value/type/lattice state;
- a constant boolean payload outside 0/1;
- missing selected edge identity;
- malformed edge-argument ordering or incomplete selected arguments;
- unsupported schema/section forms that cannot be preserved;
- allocation, size arithmetic or serialization failure.

The input artifact is immutable. Output is always built in a distinct buffer. Repeated execution on an already simplified artifact must be idempotent and deterministic.

## 8. Required tests

- Constant true and constant false select the expected target.
- Successor index 1 is normalized to 0 after false-branch rewrite.
- Only selected edge arguments survive; argument indices and value IDs remain unchanged.
- Multi-parameter target blocks preserve complete argument ordering.
- OVERDEFINED and UNDEFINED conditions do not rewrite.
- Runtime-check-associated branches do not rewrite.
- Other branches and unrelated edge-argument records remain unchanged.
- Source/conversion maps, metadata and unknown optional sections survive the optimizer and verifier round trip.
- Input bytes remain unchanged; repeated execution is deterministic and idempotent.
- Independent Verifier accepts every changed artifact.
- Exact-commit CI passes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.

## 9. Current implementation record

The C11 rewrite API and O2-gated stage dispatch are present. Direct tests cover true/false branch selection, same-destination parallel edges, selected edge-argument retention and successor-index normalization, malformed SCCP edge facts, OVERDEFINED/UNDEFINED no-change behavior, and byte-stable idempotence. The stage integration fixture passes a false-constant branch with distinct block parameters and edge arguments through the Optimizer DLL and independent Verifier DLL; it checks metadata preservation and the unrelated backedge argument. Exact CI run `50513945504` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Runtime-check-linked branch skip, malformed edge facts, OVERDEFINED/UNDEFINED no-change, selected-edge argument reconstruction, metadata preservation and idempotence are all covered. Exact CI run `50514375049` passed runtime-check branch protection; final exact CI run `50515013428` passed 89 CTests plus Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5), including stage output acceptance, edge-argument normalization, metadata preservation and second-run idempotence. Pass 9 is closed for this conservative subset.

## 10. Implementation sequence

1. [x] C11 API consumes an OIR_MODULE view and SCCP result.
2. [x] Validate branch shape, exact boolean type identity, block terminator position, selected CFG edge identity and runtime-check references.
3. [x] Rebuild instruction operand ranges and edge-argument records without renumbering IDs; normalize selected successor slot 1 to slot 0.
4. [x] Preserve all other OIR_MODULE tables and artifact sidecars.
5. [x] Register Pass ID 9 in the Optimizer stage DLL with an O2 gate.
6. [x] Integration test runs the rewritten artifact through the independent Verifier DLL.
7. [x] Tests cover true/false, selected/unselected edge arguments, OVERDEFINED/UNDEFINED no-change, runtime-check guard preservation and rewrite idempotence. Exact CI run `50515013428` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5; 89 CTests, including `sccp_output_accepted_by_independent_verifier`).
8. [x] Host profile runner executes cumulative Pass 1–9 and invokes the independent Verifier after every changed pass; exact CI run `50515013428` passed 89 CTests and all five platform/sanitizer jobs. `--o2` is enabled; `--o3` and `--o4` remain disabled.
