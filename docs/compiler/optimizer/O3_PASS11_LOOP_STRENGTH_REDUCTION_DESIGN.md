# O3 Pass 11 — Loop Strength Reduction

**Document ID:** OC2-OIR-O3-LSR-001  
**Version:** 1.0.00  
**Status:** Normative implementation contract. The C analysis helper recognizes the restricted post-tested unsigned induction form, validates one header MUL candidate and proves conservative no-overflow bounds. The SSA/CFG rewrite is not implemented. A shared `OirModuleOwnedInput` utility now provides an owned mutable snapshot of every OIR_MODULE table and validates the input view before copying; the rewrite must use this snapshot and `oir_module_write()` for transactional payload reconstruction. Append-only owned-table APIs now grow VALUE, OPERAND, INSTRUCTION, BLOCK_PARAMETER and EDGE_ARGUMENT tables while synchronizing the public `OirModuleInput` view; dense IDs, schema gates and fail-closed allocation behavior are enforced. The APIs are construction primitives only: no strength-reduction rewrite is registered yet. Analysis fixtures are authored but not run.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

Replace repeated loop-invariant multiplication of an induction variable by a constant stride with an equivalent additive recurrence. This pass follows Pass 10 LICM and consumes only independently verified OIR.

The first implementation is deliberately narrower than general strength reduction. It does not rewrite pointer arithmetic, address calculations, floating-point expressions, signed arithmetic, 128-bit immediates (the current OIR immediate record is 64-bit), or arbitrary multiply expressions.

## 2. Required loop form

A candidate loop must have all of the following:

- One reachable natural-loop header, one existing preheader and exactly one latch.
- The preheader has one unconditional edge to the header; the latch has one backedge to the header.
- The induction value is a header block parameter with exactly two incoming edge arguments: one from the preheader and one from the latch.
- The latch incoming value is defined by one canonical unsigned integer `ADD(induction, step)` or `ADD(step, induction)`.
- `step` and the preheader initial value are loop-invariant and have the exact same OIR type as the induction parameter.
- The induction update dominates the latch backedge and no other incoming edge writes the induction parameter.
- No irreducible, nested, multi-latch, multi-entry or unreachable loop is transformed.

If any condition is not proven from the verified CFG, block-parameter and edge-argument tables, the candidate is rejected.

## 3. Strength-reduction candidate

The first supported candidate is a scalar unsigned integer multiplication:

`MUL(induction, stride)` or `MUL(stride, induction)`

where `stride` is a loop-invariant constant SSA value and has the exact same unsigned integer type. The candidate's uses must be dominated by the loop header and remain within the natural loop. Uses in exit blocks, external sidecars with unsupported clone/remap semantics, or unsupported edge-argument positions reject the candidate.

## 4. Recurrence construction

For induction recurrence

`i_next = i + step`

and multiplication

`m = i * stride`

construct:

`m_initial = i_initial * stride`  
`m_delta = step * stride`  
`m_next = m + m_delta`

Because the accepted initial value, step and stride are compile-time constants and both products have already passed exact-width range proofs, materialize `m_initial` and `m_delta` as two new `CONST_INT` instructions in the preheader; do not emit runtime MUL instructions. Emit one new `ADD(m_parameter, m_delta)` in the latch. Append a new header block parameter for `m`; the preheader edge supplies the initial-product constant and the latch edge supplies the recurrence ADD result. Rewrite candidate-result VALUE operands and internal edge arguments to the new header parameter. Keep the original MUL and its result/value ID intact for later DCE. This yields exactly three generated instructions and four generated SSA values (two constants, the header parameter, and the latch ADD result).

**Overflow is not defined as modular wraparound by the current NEXUS Flow language contract.** The Semantic completion record explicitly leaves runtime arithmetic overflow undefined, and the OIR module contract says the promotion/overflow lattice is not frozen. Therefore Pass 11 MUST NOT infer unsigned modulo-2^w behavior from the type's unsigned flag, the host C implementation, or the opcode's PURE descriptor.

For the initial implementation, the recurrence is eligible only when a static range proof establishes that every original and replacement arithmetic operation is representable in the exact OIR result type for every executed iteration. In particular, prove all of the following with checked, width-aware arithmetic:

- the induction initial value, every induction update, and the final compared value are in range;
- the original per-iteration product `i * stride` is in range;
- `m_initial = i_initial * stride` and `m_delta = step * stride` are in range;
- every recurrence update `m + m_delta` is in range and equals the corresponding original product;
- the loop's exact finite trip count and comparison direction are known, with no induction wraparound before loop exit.

If the loop bound, comparison, trip count, or any range endpoint cannot be proven from verified OIR facts, return no-change. A future versioned OIR arithmetic contract may explicitly define wrapping or checked arithmetic; this pass must not pre-empt that decision.

The initial product and delta may be materialized as preheader constants only after exact-width evaluation. A runtime preheader multiply is allowed only when it is itself proven non-trapping, representable and dominating the header. No arithmetic is speculated across a trap or effect boundary.

## 5. SSA and artifact rewrite requirements

The transformation introduces a block parameter, one or more SSA values and a latch update instruction. It therefore requires a transactional OIR_MODULE and artifact-sidecar builder capable of:

- Copying every OIR_MODULE table into bounded temporary arrays, then appending the two preheader constants, latch ADD, four SSA values, one header block parameter and the two corresponding incoming edge arguments. Insert generated instructions before the preheader/latch terminators and rebuild every block's contiguous instruction range.
- Extending the header block-parameter table and both incoming edge-argument lists using the next canonical parameter index.
- Rewriting candidate VALUE operands and loop-internal edge arguments to the new header parameter without changing unrelated references. Candidate references in runtime-check obligations are rejected.
- Reassigning dense instruction/value IDs and updating every OIR_MODULE-owned reference, including runtime-check instruction references, memory-access instruction IDs and edge-argument terminator IDs.
- Rebuilding SOURCE_MAP rather than using its existing ID-only remapper: each generated instruction receives a distinct instruction entity marked `OIR_SOURCE_MAP_ENTITY_FLAG_SYNTHETIC`, associated with the original multiplication's source/span. SOURCE_MAP requires unique entity IDs but permits multiple instruction entities to refer to the same source node.
- Remapping existing CONVERSION_MAP CAST instruction IDs. Before rewriting, reject the candidate if any conversion record's `source_value_id` or `result_value_id` references the candidate result: the sidecar's semantic source/result identity must not silently diverge from the rewritten CAST operand. Generated CONST_INT/ADD instructions receive no conversion records; all original conversion records and value IDs remain intact.
- Preserving runtime-check obligations and all unknown sections; any opaque section forces no-change. Reject candidate values referenced by any runtime-check obligation field whose semantics would be altered.
- Reopening the complete payload and validating every rebuilt sidecar before returning it. The OIR_MODULE writer validates the rebuilt module; SOURCE_MAP and CONVERSION_MAP writers/openers validate their respective sidecars. The stage must reject opaque or unknown sidecars because it cannot prove their reference semantics.

Do not mutate the input buffer. On allocation, bounds, arithmetic, CFG or serialization failure, discard all temporary output and return no-change or a distinct error status as appropriate.

## 6. Explicit exclusions

- Any recurrence that relies on unsigned modular wraparound; runtime arithmetic overflow is undefined by the current language contract, not specified as wrapping.
- Any loop for which a complete finite trip-count and per-iteration no-overflow range proof cannot be established.

- Signed integer arithmetic until overflow/promotion semantics are explicit.
- Floating-point arithmetic, reassociation and reciprocal multiplication.
- Pointer/index address arithmetic and memory operations.
- Multiple latches, multiple induction variables, nested-loop recurrence fusion.
- Non-constant or zero/unknown stride.
- Loop-carried candidate uses outside the loop.
- Runtime-check-associated instructions or unsupported sidecar provenance.
- Any case where the transformed recurrence changes overflow, trap, exception or source-obligation behavior.

## 7. Required tests

- Canonical single-latch unsigned induction loop, positive recurrence rewrite.
- Both operand orders for MUL.
- Exact-width initial product and delta boundaries.
- Signed, float, pointer and mismatched-type rejection.
- Multiple latches, multiple outside entries, nested loops and irreducible CFG rejection.
- Missing/duplicate edge arguments and malformed block parameters rejection.
- Candidate use outside the loop rejection.
- Runtime-check and unsupported-sidecar no-change.
- Instruction/value/block-parameter/edge-argument remap integrity.
- Deterministic output, input immutability and second-run no-change.
- Optimizer DLL dispatch and independent Verifier acceptance of changed artifacts.

Tests are authored before the implementation is declared complete. Test execution is deferred to the consolidated test window; no unrun test is reported as passed.

## 8. Current implementation slice

`oir_loop_induction.h/.c` implements the fail-closed canonical induction recognizer and is registered as `occ_oir_loop_induction`. It now requires same-width representable `CONST_INT` initial, nonzero step and loop-bound values; recognizes only a post-tested `CMP_LT(update, bound)` whose true edge is the unique backedge; computes an exact finite trip count; and proves that every induction update through the final exit check remains within the unsigned type range. It exposes initial, step, bound and trip-count facts, and rejects 128-bit induction because the current OIR immediate encoding cannot represent its full range. The fixture `test_oir_loop_induction.c` covers a valid self-latch loop, signed-type rejection, exact-boundary acceptance, induction-overflow rejection and zero-step rejection. Tests are added but not run. The helper also rejects a candidate loop when either its header is nested inside another natural loop or it contains another natural-loop header. A discovered MUL candidate is additionally restricted to the loop header block, ensuring the source multiplication executes once on every loop iteration; conditional/secondary loop blocks are rejected because a latch recurrence would otherwise advance on iterations where the original multiplication might not execute. This is a conservative code-level gate; a dedicated nested-loop regression fixture remains pending. The helper now scans the selected loop for a single `MUL(induction, stride)` candidate. When found, the stride must be a same-width invariant `CONST_INT` dominating the preheader; the initial product, `step * stride` recurrence delta, and final product after the last latch update must all fit the unsigned type. Multiple matching candidates are rejected. No matching MUL leaves a valid induction-only analysis result, but the caller must not transform it. Candidate MUL facts now have dedicated fixtures for a valid header recurrence, initial-product overflow rejection, and a candidate result exported as a loop live-out. The analysis also rejects candidate results used by instructions outside the loop, edge arguments that leave the loop, or runtime-check obligations that reference the candidate result/instruction. Unrelated MUL instructions in non-header loop blocks do not by themselves invalidate a candidate; only an induction-dependent MUL is subject to the per-iteration header restriction. The helper remains analysis-only: it does not append a header block parameter, rewrite edge arguments/uses, or remap provenance. The tests are intentionally not executed until the consolidated test window.

## 9. Exit criteria

Pass 11 code completion requires the recurrence transformation, transactional SSA/CFG rewrite, metadata handling, direct and stage fixtures, documentation and static review. Verification completion additionally requires the independent Verifier path and cross-platform/sanitizer/Valgrind results. `--o3` remains disabled until Passes 10–12 are code-complete and the host executes them cumulatively with independent verification after every pass.


## 10. Transactional construction strategy

The implementation must use `OirModuleInput` plus `oir_module_write()` as the canonical serializer, not patch the original payload in place. Allocate owned copies for all tables exposed by `OirModuleView` (types, functions, blocks, values, instructions, operands, strings, function signatures, parameter types, runtime-check obligations/payload, block parameters, edge arguments, address spaces, pointer descriptors, memory accesses and function effects). Preserve schema minor and registry revisions exactly. The writer's completed output is reopened by `oir_module_open()` before it can be published.

The only supported source arithmetic is compile-time constant arithmetic already range-proven by the analysis. Therefore the generated instructions are two `CONST_INT` definitions in the preheader and one `ADD` in the latch; no new runtime multiplication or speculative arithmetic is introduced. Allocate the four new SSA value IDs after the old value maximum. Instruction IDs are different: OIR_MODULE requires instruction records to have dense IDs equal to their canonical table positions, so inserting instructions before terminators necessarily renumbers existing instructions. Build the complete canonical block-order instruction stream first, assign each instruction its final position-based ID, and construct a total old-instruction-ID → new-instruction-ID map. Apply that map to every OIR_MODULE instruction reference and to supported sidecars before serialization. Never append instruction IDs above the old maximum while leaving the table in canonical block order. The new block parameter is appended at the next parameter index for the header, and matching preheader/latch edge arguments are added for that index. The original candidate MUL remains in the module and its source entity remains valid.

For SOURCE_MAP, copy source and span registries and all existing entities, then append one synthetic instruction entity for each generated instruction, each with a unique new instruction ID and the original candidate's source/span identity. Sort entities by the codec's canonical `(entity_kind, entity_id)` order and validate. For CONVERSION_MAP, preserve records and remap only existing CAST instruction IDs through the new instruction ID map; reject if the candidate result participates as a conversion source/result. Unknown sidecars or unsupported container sections force no-change. All allocations and writes occur in temporary storage; output pointers are assigned only after OIR_MODULE and every supported sidecar validate successfully. On every failure, free all temporary buffers and leave caller output empty.


## 11. C implementation and stage integration

Implemented in omnicore-sdk/src/oir/oir_optimizer_strength_reduction.c/.h and registered as occ_oir_optimizer_strength_reduction. The implementation:

- Selects exactly one eligible loop in the module; multiple eligible candidate loops cause no-change.
- Requires schema 1.5+, canonical contiguous block instruction ranges, one header MUL candidate, no runtime-check obligations or memory-access records, and the range proofs produced by oir_loop_induction_analyze.
- Appends two preheader CONST_INT values (initial product and recurrence delta), one latch ADD, one header block parameter, and the corresponding preheader/latch edge arguments.
- Rewrites all proven loop-local candidate-result VALUE operands and edge arguments to the new header parameter. The original MUL remains for later DCE.
- Rebuilds canonical block instruction ranges, densely renumbers instruction IDs, remaps value definitions and edge terminator references, and sorts block parameters/edge arguments canonically.
- Serializes to a temporary payload with oir_module_write() and reopens it before publishing. Failure leaves all caller outputs empty.
- The Optimizer DLL remaps existing SOURCE_MAP instruction entities and adds three synthetic entities inheriting the replaced MUL's source/span. CONVERSION_MAP CAST IDs are remapped; candidate values referenced by conversion provenance force no-change. Unknown or duplicate sidecars force no-change.

Direct fixture: test_oir_loop_induction.c now exercises a loop-local MUL consumer and checks the inserted recurrence, remapped instruction IDs, new parameter and edge arguments. Stage fixture: test_oir_optimizer_stage_module.c exercises Pass 11 with SOURCE_MAP cloning. Both are authored and registered in CMake; neither has been executed.

The implementation is intentionally conservative: one candidate loop per module, no runtime-check obligations or memory-access records, no unsupported sidecars, and no signed/FP/pointer arithmetic. This is a code implementation milestone, not test/verification closure.
