# O3 Pass 10 — Conservative Loop-Invariant Code Motion

**Document ID:** OC2-OIR-O3-LICM-001  
**Version:** 1.0.01  
**Status:** Pass 10 implementation and O3-gated Optimizer DLL dispatch are complete for the documented conservative subset. The host now runs Pass 1→12 cumulatively under public `--o3`, with independent Verifier acceptance after every pass. Direct/stage fixtures are registered but not run; consolidated tests and CI remain pending.  
**Branch:** `refactor/c-core-roadmap`  
**Scope:** Architecture-independent OIR transformation. The public host `--o3` profile is enabled; this document specifies Pass 10 semantics only.

## 1. Purpose and order

O3 is cumulative. The host runs the eligible O1 and O2 sequence first, with the independent Verifier after every changed pass. O3 then runs:

1. O1/O2 passes in their established dependency order.
2. **Pass 10 — conservative Loop-Invariant Code Motion (LICM).**
3. Pass 11 — Loop Strength Reduction.
4. Pass 12 — conservative Loop Unrolling.

Pass IDs are append-only. IDs 10–12 are reserved for this O3 sequence; no existing pass ID or O1/O2 ordering is changed.

## 2. Existing analysis reuse

The implementation must reuse the existing `oir_cfg_analysis` reachability and block-dominance API. It must not add a second dominator implementation or move verification logic into the Optimizer.

A separate optimizer-owned loop analysis may derive natural loops from the verified module's CFG:

- A backedge is an edge `latch -> header` for which `header` dominates `latch`.
- A natural loop is the header plus the reverse-predecessor closure of its latch/latches, restricted to blocks dominated by the header and belonging to the same function.
- Multiple latches for one header are merged deterministically.
- Unreachable blocks are not loop members.
- Malformed CFG facts, cross-function edges, unsupported terminators or analysis allocation failure disable the pass; they are never repaired by LICM.

The loop analysis is invocation-local and bound to the exact immutable input module. Any CFG change invalidates it.

### 2.1 Preheader analysis implementation

The optimizer-owned loop analysis exposes a preheader query bound to the exact CFG-analysis object used to build the loops. It accepts a preheader only when there is exactly one outside predecessor of the header, that predecessor is reachable and dominates the header, and its only distinct CFG successor is the header. The query returns block ID zero for an ineligible loop. The transformation must additionally confirm that the preheader terminator is an unconditional branch; the CFG-only query does not infer terminator semantics.

The CFG predecessor matrix is scanned through bounded row-copy queries rather than repeated per-edge enumeration. This keeps successor validation proportional to the graph matrix size and avoids an avoidable cubic scan.

## 3. Initial transformation boundary

The first implementation is deliberately narrower than general LICM:

- Only a loop with an already-existing **single preheader** is eligible. The preheader must be outside the natural loop, have the same function owner, be the only outside predecessor of the header, and have the header as its sole successor.
- Do not create, split, merge or delete blocks.
- A candidate must produce one scalar SSA value and have a registered opcode descriptor proving it is PURE and non-trapping.
- All VALUE operands must be defined outside the loop and their definitions must dominate the preheader. Immediate operands are allowed only when the opcode descriptor defines their exact interpretation.
- The candidate must not be a terminator, CALL, LOAD, STORE, CHECK, TRAP, volatile/atomic operation, allocation/lifetime operation, or an instruction referenced by a runtime-check obligation.
- Unknown opcodes, type forms, effects, operands or metadata are rejected.
- No speculation: an instruction that can trap or has an unknown effect is never moved.
- The first implementation does not hoist expressions that depend on another instruction inside the loop. Such invariant chains may be considered only in a later design increment with a deterministic dependency worklist and cycle handling. The initial arithmetic allow-list is further restricted to unsigned integer operations; signed arithmetic and floating-point arithmetic/comparisons remain in place until overflow and FP exception semantics are explicit.

The pass does not use host CPU facts and does not alter target profiles.

## 4. Instruction identity and artifact layout constraint

OIR_MODULE stores instructions in block-contiguous ranges, and the validated analysis path requires instruction IDs to match their canonical table positions. Moving an instruction between blocks therefore cannot be implemented by changing only `block_id`: the instruction table must be rebuilt in canonical block order and instruction IDs remapped.

A correct rewrite must update every owned reference, including:

- value `defining_instruction_id`;
- instruction VALUE operands;
- memory-access instruction references;
- runtime-check obligation instruction references;
- block instruction ranges;
- any additional schema-owned instruction-ID references.

SOURCE_MAP and CONVERSION_MAP are container sidecars and must be remapped by their versioned codecs. Unknown optional sections must remain byte-for-byte unchanged; if they may contain opaque instruction IDs, the pass must return no-change. The pass must never drop a sidecar to make the rewrite appear valid.

**Artifact integration:** SOURCE_MAP v1 remaps instruction entities and restores canonical ordering; CONVERSION_MAP v1 remaps CAST instruction references while preserving value/type provenance. The OIR_MODULE rewrite remaps value definitions, runtime-check subject/check/branch/trap references, edge terminator references and memory-access instruction references. The Optimizer DLL composes these remappers with the payload transformation. Duplicate or unknown sidecar sections cause no-change; supported sidecars are preserved at their original lengths. The host already owns the generic per-pass independent-Verifier loop for O1/O2; its O3 pass sequence is intentionally not enabled until Passes 11–12 are ready.

## 5. Deterministic rewrite

- The input artifact is immutable.
- Loops are visited by ascending function ID, header block ID and latch block ID.
- Candidates are considered in ascending original instruction ID.
- The pass moves only candidates satisfying every prerequisite; it does not reorder candidates based on hash/container iteration.
- Existing block IDs remain stable. No block is created or deleted.
- Instruction IDs are rebuilt densely in canonical block order; all references are remapped through one checked old-to-new table.
- New or rewritten output is published only after bounded serialization succeeds.
- A no-change result returns the original artifact identity; it must not fabricate a new Optimizer producer artifact.

## 6. Required tests


### 2.2 Opcode effect eligibility gate

The first instruction-eligibility gate is implemented in `omnicore-sdk/src/oir/oir_licm_eligibility.c`. It consumes the canonical OIR opcode descriptor and accepts an opcode only when it has `PURE`, has no `MAY_TRAP`, `READS_MEMORY`, `WRITES_MEMORY`, or `TERMINATOR` flag, and requires a result. This gate does not inspect the result's OIR type. Unknown opcodes are rejected. This deliberately excludes division/remainder, shifts, calls, memory operations, control-flow operations, and the CHECK/TRAP protocol.

This is only the opcode-effects gate. It does not establish scalar type eligibility, operand invariance, operand-definition dominance, runtime-check sidecar safety, or instruction-ID remapping. The operand-analysis module also exposes `oir_licm_instruction_has_runtime_check_reference`, which checks subject/check/branch/trap instruction references in every runtime-check obligation. Tests cover both an unreferenced instruction and an instruction participating in an obligation. Candidate selection must combine this query with the other gates.

The OIR_MODULE codec exposes `oir_module_rewrite_instruction_order`. It accepts a complete new-to-old ordering, inverse old-to-new map and new block ownership list; rebuilds canonical block instruction ranges; and remaps value definitions, runtime-check subject/check/branch/trap references, edge-argument terminator references and memory-access instruction references. It validates the rewritten payload through `oir_module_open` before returning. Pass 10's payload-level implementation in `oir_optimizer_licm.c` now combines loop/preheader analysis, opcode effects, scalar types, operand dominance and runtime-check reference exclusion; it deterministically moves eligible independent scalar candidates immediately before the preheader branch and returns the complete old-to-new ID map. Direct fixtures cover one moved ADD, remapped definitions/runtime-check references and invalid permutations. SOURCE_MAP and CONVERSION_MAP remappers are separate bounded codec APIs. Pass 10 is now registered in the Optimizer DLL at O3 and composes the payload ID map with SOURCE_MAP/CONVERSION_MAP remapping. Artifacts carrying duplicate or unknown sidecar sections return no-change rather than risking opaque references. The stage test includes O3-gated dispatch and a loop-free no-change case; the direct LICM fixture covers the changed payload path. Neither test has been executed. The public host `--o3` profile now runs Pass 1→12 cumulatively and invokes the independent Verifier after every pass; the consolidated test window remains pending.

### 2.3 Operand invariance and preheader dominance gate

The first SSA operand gate is implemented in `omnicore-sdk/src/oir/oir_licm_operands.c`. A candidate must be inside the selected natural loop, have a valid result definition, and use only SSA values or integer/float immediates. Each SSA value must resolve to exactly one defining instruction or block parameter; its definition must be outside the loop, belong to the same function, and dominate the preheader. Unresolved definitions, unsupported operand kinds, cross-function definitions, loop-local values, and non-dominating values fail closed.

The query is analysis-only: it does not move instructions, inspect result scalar types, or remap runtime-check/source-map/conversion-map references. Callers must pass the same validated module view from which the CFG and loop analyses were built. The dedicated regression target covers an outside-loop definition accepted, a loop-local definition rejected, and a candidate outside the loop rejected.

### 2.4 Conservative scalar type eligibility

The scalar type gate is implemented in `oir_licm_types.c`. It is a separate, optimizer-owned eligibility query and does not replace the independent Verifier. It accepts only the initial explicitly checked set: integer/float scalar ADD, SUB, MUL and NEG; integer/bit/byte scalar bitwise operations; scalar comparisons with a boolean result; and well-formed integer, float and boolean constants. Arithmetic operands must have the exact result type ID. Bitwise operands must have the exact result type ID and use integer, BIT or BYTE types; BIT_VECTOR and BYTE_BLOCK are rejected. Comparisons require identical operand type IDs and a boolean result; relational comparisons are limited to numeric scalars. CAST, shifts, pointers, function values, aggregate/vector forms and unknown opcodes are rejected.

The gate assumes the input module has already passed independent type-record and opcode-type verification. It still resolves every referenced value/type through bounded module accessors and fails closed on missing IDs, inconsistent result ownership, unsupported type kinds, operand shape errors or mismatched types. Dedicated cases cover an accepted scalar arithmetic candidate and immediate constant, an aggregate/vector result rejection and an operand-type mismatch rejection. The gate performs no rewrite; public `--o3` activation is controlled by the host pipeline, not by this type check.

### Loop analysis

- Single natural loop with one backedge.
- Natural loop with multiple latches.
- Nested loops and deterministic innermost/outermost membership.
- Header-dominates-latch positive and non-dominating edge negative.
- Unreachable backedge ignored.
- Multiple outside predecessors / missing preheader rejected.
- Cross-function edge and malformed terminator rejected.
- Maximum block count, allocation failure and cleanup.

### LICM

- Pure non-trapping invariant scalar expression hoisted to an existing preheader.
- Loop-defined operand is not hoisted.
- Operand not dominating the preheader is not hoisted.
- MAY_TRAP, CALL, LOAD/STORE, CHECK/TRAP, volatile/atomic and unknown opcode remain in place.
- Runtime-check-referenced instruction remains in place.
- No-preheader and multi-entry loop return no-change.
- Instruction/value IDs and all internal references remain valid after remapping.
- SOURCE_MAP/CONVERSION_MAP remapping preserves origin identity; unsupported/unknown sections cause no-change.
- Input immutability, deterministic bytes, idempotence and independent Verifier acceptance.

Tests must distinguish pass API, stage-DLL dispatch, host orchestration and independent Verifier acceptance. Direct transformation and stage dispatch/no-change fixtures plus codec remap fixtures are authored. They have not been executed by request; test and CI status remains **deferred**, not passed. Static code review tightened the LICM scan-work bound to include instruction, runtime-obligation and block-parameter rescans, restricted arithmetic to unsigned integer semantics, and fixed sidecar allocation cleanup on SOURCE_MAP remap failure.

## 7. Exit criteria

**Code completion:** Pass 10 is complete for the conservative subset when implementation, direct/stage fixtures, OIR_MODULE and sidecar remappers, bounded-work behavior, cleanup paths and documentation are present. This code-only milestone is now reached. **Verification completion remains pending:** direct/stage tests, independent Verifier acceptance of a changed LICM artifact, cross-platform builds, sanitizers and Valgrind are deferred to the planned consolidated test window. The host `--o3` profile is enabled. Passes 10–12 and cumulative per-pass Verifier orchestration are implemented; execution of their fixtures remains pending.

Pass 11 and Pass 12 must not begin until Pass 10's exit criteria are met and the required induction-variable/overflow and static-trip-count/code-size contracts are separately accepted.
