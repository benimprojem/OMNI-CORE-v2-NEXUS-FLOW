# O2 Sparse Conditional Constant Propagation — Design Gate

**Document ID:** OC2-OIR-OPTIMIZER-O2-SCCP-001  
**Version:** 1.0.00  
**Status:** Pass 8 SCCP is implemented and integrated for its documented conservative scalar allow-list. Analysis, deterministic fixed point, stable-ID OIR_MODULE rewrite, O2-gated stage DLL dispatch and independent Verifier acceptance are complete. Host `--o2` is enabled after Pass 9 and the full host verifier chain closed; exact cumulative Pass 1–9 CI run `50515013428` passed 5/5.  
**Branch:** `refactor/c-core-roadmap`  
**Pass ID:** 8

## 1. Purpose and placement

Pass 8 is the first global scalar data-flow pass in O2. It combines constant propagation with conditional CFG reachability. Unlike a simple block-order constant scan, it must account for loops, branch-dependent executable edges, block parameters and edge arguments.

The O2 order remains:

1. O1 passes 1–5, each followed by the independent OIR Verifier.
2. Pass 6 — conservative same-block CSE, followed by the Verifier.
3. Pass 7 — conservative block-parameter copy propagation, followed by the Verifier.
4. Pass 8 — SCCP, followed by the Verifier.
5. Pass 9 — redundant comparison/branch simplification, followed by the Verifier.

Registering Pass 8 alone does not enable the host `--o2` profile. The host now owns the cumulative Pass 1–9 sequence and independently verifies every pass output; exact CI run `50515013428` passed 5/5.

## 2. Abstract value lattice

Each OIR SSA value has one invocation-local lattice state:

| State | Meaning | Transfer / merge behavior |
|---|---|---|
| UNDEFINED | No executable definition has contributed a fact yet | Bottom element; does not mean a runtime value is zero |
| CONSTANT | One exact, typed scalar constant is proven on all currently executable definitions/edges | Retained only when type identity and constant payload are exactly equal |
| OVERDEFINED | The value is not one compile-time constant, or its semantics cannot be proven by this pass | Top element; absorbs further merges |

The lattice order is `UNDEFINED < CONSTANT(c) < OVERDEFINED`. Two different constants merge to OVERDEFINED. Constants with different canonical OIR type IDs also merge to OVERDEFINED, even if their bit patterns match.

The constant payload is not interpreted without its exact OIR type. The first implementation is limited to canonical boolean constants and unsigned integer constants with supported 8/16/32/64-bit widths. Signed integer, CHAR, RUNE, BIT/BYTE special forms, pointer, float/binary-float/decimal-float and unknown type forms are OVERDEFINED for propagation. No host-C signed overflow or floating-point behavior is used.

## 3. Executable-edge model

Maintain one executable bit per CFG edge, identified by the source terminator and successor index. Entry block(s) of each function are seeded executable; no other block is initially executable.

- An executable unconditional BRANCH marks its sole successor edge executable.
- An executable COND_BRANCH with a proven canonical bool condition marks only the selected successor edge executable.
- An OVERDEFINED condition marks both successor edges executable.
- An UNDEFINED condition does not justify pruning either edge. If it remains unresolved when the worklist reaches a fixed point, conservatively promote that condition to OVERDEFINED, mark both successors executable, and continue until the graph stabilizes.
- RETURN and UNREACHABLE have no successors.
- Unknown terminators, unsupported successor forms, exceptional edges not represented by the CFG, or inconsistent edge identities abort the transformation with NO_CHANGE.

Edge identity must retain successor index: two successor slots may legally name the same destination but carry distinct edge-argument records.

## 4. Block parameters and edge arguments

A block parameter is an SSA merge point. Its lattice state is recomputed from the values supplied by executable incoming edges only.

For every executable incoming edge:
- Locate the exact edge-argument record by terminator instruction ID, successor index and parameter index.
- Require complete, unique, canonically ordered argument coverage for the destination block's parameter list.
- Read the incoming SSA value's current lattice state.
- Merge using the lattice rules above and require exact parameter/source type-ID equality before retaining CONSTANT.

No executable incoming edges means the block parameter remains UNDEFINED. Missing, duplicate, reordered, out-of-range or ambiguous edge arguments are structural uncertainty and force NO_CHANGE rather than a guessed merge. Entry parameters and function parameters have no implicit constant; they start OVERDEFINED unless a separately verified constant contract exists (none is defined in this pass).

The algorithm must support loops by monotone iteration: newly executable backedges can only move a parameter from UNDEFINED to CONSTANT or OVERDEFINED; a changed constant can only move it to OVERDEFINED. Lattice states never move upward to a different constant.

## 5. Instruction transfer functions

The implementation must be table-driven and fail closed. An instruction can produce CONSTANT only if:
- its block is executable;
- every required VALUE operand has a known lattice state;
- all operand and result types have exact canonical identities;
- the opcode descriptor is known, PURE and not MAY_TRAP, not memory-affecting and not a terminator;
- the operation is in an explicit Pass 8 evaluator allow-list whose integer width, signedness, overflow and result semantics are already frozen;
- its result is exactly representable and does not change trap behavior.

Initial implementation scope:
- CONST_BOOL and supported unsigned CONST_INT producers.
- Unsigned BIT_AND, BIT_OR, BIT_XOR, BIT_NOT and supported unsigned comparisons, but only where the registry descriptor and exact type contract prove the operation non-trapping.
- Additional arithmetic or shift operations are excluded until the transfer evaluator can reuse the established Pass 1 semantics without widening its accepted semantic domain.

If an operand is OVERDEFINED, the result is OVERDEFINED. If an operand is UNDEFINED, defer evaluation until the worklist changes; unresolved values at the final fixed point are conservatively promoted to OVERDEFINED. Unsupported instructions with results produce OVERDEFINED. Instructions without results do not create lattice entries.

No speculative evaluation is permitted. In particular, DIV/REM by zero, overflow/underflow, MAY_TRAP operations, CAST, CALL, LOAD/STORE, CHECK/TRAP and unknown opcodes are never evaluated by SCCP. The first rewrite subset only replaces supported pure scalar result definitions with constants; branch rewriting and edge pruning are deliberately deferred to Pass 9 so that edge-argument tables are not left stale.

## 6. Runtime checks, effects and observable behavior

The initial implementation returns NO_CHANGE for any module carrying runtime-check obligations or payload, memory-access records, or unsupported function-effect metadata. It does not rewrite or remove CHECK, COND_BRANCH guard edges, TRAP, CALL, LOAD, STORE, volatile or atomic operations.

Even where a branch appears constant, SCCP may not erase a required guard or alter trap reachability. No instruction deletion, block deletion, block merging, edge-argument rewriting or ID compaction is part of Pass 8. The first implementation changes only an eligible, proven constant-producing instruction into its matching CONST_INT or CONST_BOOL form while preserving the instruction ID, result value ID, block membership and definition identity. Its operand range is rebuilt canonically. It does not rewrite block-parameter records, edge arguments, branch terminators, or arbitrary VALUE operands; constant block-parameter facts may still feed the lattice and enable downstream supported instructions to fold. It does not delete unreachable blocks or instructions. If the rewrite cannot preserve every reference and sidecar, return NO_CHANGE.

## 7. Artifact and sidecar policy

The input artifact is immutable. Analysis state is invocation-local and bounded by validated OIR table counts. Allocation arithmetic must be overflow-checked and every failure path must release all temporary storage.

The initial stage wrapper returns NO_CHANGE when external SOURCE_MAP, CONVERSION_MAP, METADATA or unknown optional sections are present, unless a section-specific preservation/remapping contract is implemented and tested. Unknown required sections fail closed. The pass must not silently drop or stale any source, conversion, runtime-check or metadata reference.

A changed output is serialized into a distinct buffer. The host must independently verify it before any subsequent pass. Determinism is mandatory: identical verified input and profile produce identical output bytes and diagnostics.

## 8. Required test matrix

### Lattice and transfer
- UNDEFINED + CONSTANT, equal CONSTANT + CONSTANT, differing constants, type-ID mismatch, and OVERDEFINED absorption.
- Boolean and unsigned 8/16/32/64-bit boundaries.
- Unsupported signed, float, CHAR/RUNE, pointer and unknown type forms remain unpropagated.
- Unknown opcode, MAY_TRAP, memory and side-effecting descriptors never fold.
- Division/remainder by zero and overflow-sensitive operations remain unchanged.

### CFG and edge execution
- Constant true/false conditional branch selects exactly one successor edge.
- OVERDEFINED and unresolved conditions retain both successors.
- Identical destination in two successor slots retains distinct edge identities and argument records.
- Diamond with equal constants merges to CONSTANT; differing constants merge to OVERDEFINED.
- Unreachable predecessor edges do not contribute to a block parameter.
- Forward branches, loops, backedges and nested diamonds reach a deterministic fixed point.
- Unknown terminator, cross-function edge and malformed successor fail closed.

### Block parameters and safety
- Complete multi-parameter edge arguments map by exact parameter index.
- Missing, duplicate, reordered and mismatched edge arguments produce NO_CHANGE.
- Entry parameters are OVERDEFINED.
- Runtime-check-associated or memory-access-associated instructions are not rewritten. All corresponding OIR_MODULE tables are preserved byte-semantically through decode/encode; external artifact sidecars are copied unchanged because SCCP preserves every instruction/value ID. Any unknown or malformed sidecar remains fail-closed.
- Input bytes remain immutable; repeated execution is deterministic and idempotent.
- Independent Verifier accepts every changed output.
- Windows, Ubuntu, macOS, ASan/UBSan and Valgrind pass on the exact implementation commit.

## 9. Implementation sequence

1. [Implemented] Add the typed lattice representation and exact typed-constant merge helpers in `oir_optimizer_sccp.h/.c`; no OIR wire schema change.
2. [Implemented] Extract a validated edge table after shared CFG analysis, preserving source terminator + successor index identity. Parallel successor slots remain separate.
3. [Implemented infrastructure] Add bounded deterministic FIFO block/value worklists with duplicate suppression and safe requeue after dequeue.
4. [Implemented helper] Merge one block parameter from complete, unique edge-argument coverage on executable incoming edges only; entry parameters are OVERDEFINED and no executable incoming edge leaves a non-entry parameter UNDEFINED.
5. [Implemented] Connect edge transitions, block scheduling, value updates and instruction transfer in the deterministic SCCP fixed-point driver. All function entries are conservatively treated as externally callable.
6. [Implemented evaluator subset] Add only the initial safe transfer allow-list; unsupported known forms become OVERDEFINED and unknown/malformed records fail closed.
7. [Implemented tests] Add direct tests for constant branch selection, diamond merge, loop/backedge reprocessing and scalar constant operand-table rewrite.
8. [Implemented rewrite] Rebuild the OIR_MODULE payload, replacing only eligible proven scalar result instructions with CONST_BOOL/CONST_INT while preserving IDs and all non-operand tables. Runtime-check-associated or memory-metadata-associated instructions are not rewritten.
9. [Implemented] Register stable Pass ID 8 in the optimizer stage DLL; reject requests below O2.
10. [Implemented integration] Pass the rewritten artifact to the independent Verifier stage and require acceptance before any subsequent pass.
11. Complete the remaining malformed-input, sidecar-preservation and no-change tests.
12. [Complete] Host O2 profile is enabled only after the complete O2 pass set and host verifier chain closed; exact CI run `50515013428` passed 5/5.


## 9.1. Current implementation increment

The first C11 increment is present in `omnicore-sdk/src/oir/oir_optimizer_sccp.h/.c`:

- `OirOptimizerSccpLatticeValue` represents canonical UNDEFINED, exact typed CONSTANT and OVERDEFINED states. Non-constant states require zero type/payload and zero reserved bytes.
- `oir_optimizer_sccp_lattice_merge()` implements the least upper bound; invalid states are rejected without modifying the output.
- `oir_optimizer_sccp_edges_create()` first validates CFG facts through the shared `oir_cfg_analysis_create_from_module()`, then extracts branch edges keyed by terminator instruction ID and successor index.
- `oir_optimizer_sccp_edge_mark_executable()` marks one exact edge once; repeated marking is idempotent.
- `oir_optimizer_sccp_typed_lattice` tests lattice identities, equal/different typed constants, OVERDEFINED absorption, malformed records, parallel successor slots and edge-marking idempotence.

The C11 SCCP analysis driver is now implemented. It treats every function entry as externally callable, processes only executable blocks, merges block parameters from executable incoming edges, evaluates the conservative scalar allow-list, tracks changed-value users and repeats blocks until a deterministic fixed point. Constant boolean conditions activate only the selected successor; OVERDEFINED conditions activate both. A condition still UNDEFINED after worklist exhaustion is promoted to OVERDEFINED and both successors are explored. The result owns one-based lattice values and successor-indexed executable-edge records; the input OIR view is not modified. The current allow-list is canonical CONST_BOOL/unsigned CONST_INT, unsigned BIT_AND/BIT_OR/BIT_XOR/BIT_NOT and unsigned comparisons. Known unsupported/MAY_TRAP operations become OVERDEFINED; unknown/malformed records fail closed. Tests cover typed lattice, parallel edges, deterministic worklists, literal and BIT_AND evaluation, constant branch selection, diamond merge of distinct constants, and loop/backedge parameter widening that reopens the alternate branch. Exact CI run `50508504209` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). A conservative payload rewrite API is also implemented. It materializes every OIR_MODULE table through the public getters, rebuilds instruction operand ranges, and replaces only supported constant-producing BIT_AND/BIT_OR/BIT_XOR/BIT_NOT and unsigned comparison instructions with CONST_INT/CONST_BOOL. Instruction IDs, result IDs, block ownership, block parameters, edge arguments, function/type tables, runtime-check obligations/payload, address-space and memory/effect tables are preserved. Instructions associated with runtime-check obligations or memory-access records are skipped. Rewrites do not alter branch terminators, delete blocks, compact IDs or change arbitrary VALUE operands. A direct test verifies the BIT_AND-to-CONST_INT rewrite, operand-count reduction and preservation of CFG side tables. Exact CI run `50508923259` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). The rewrite API requires the analysis result returned by `oir_optimizer_sccp_run`; the caller must provide an OIR_MODULE already accepted by the independent Verifier. Pass ID 8 is registered in the optimizer DLL and gated to O2. The integration test sends its output through the separate Verifier DLL; `sccp_output_accepted_by_independent_verifier` passed in CI run `50509750210`. Further hardening tests verify external METADATA preservation (`50510206536`), runtime-check obligation/payload preservation and conservative skip (`50511036136`), memory/effect table preservation (`50511036136`), signed and MAY_TRAP exclusion (`50511354026`), deterministic/equal-diamond results (`50511709045`), constant-false branch selection (`50511992077`), rewrite idempotence (`50512014518`), and 8/16/32/64-bit boundaries plus unsigned comparison rewrite (`50512353507`). All cited exact CI runs passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Pass 8 is closed for this conservative allow-list. Unsupported scalar kinds and trapping/side-effecting operations remain OVERDEFINED or fail closed; adding new transfer families requires separate semantic proofs and tests. Host `--o2` is enabled after Pass 9 and the complete host verifier chain closed; exact CI run `50515013428` passed 5/5.

## 10. Explicit non-goals

Pass 8 does not implement cross-block CSE, memory/alias analysis, load/store motion, DSE, allocation promotion, vectorization, instruction scheduling, register allocation, code generation or target-specific optimization. Those remain separate designs and later pipeline stages.
