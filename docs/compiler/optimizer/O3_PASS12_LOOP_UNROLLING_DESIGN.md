# O3 Pass 12 — Conservative Loop Unrolling

**Document ID:** OC2-OIR-O3-UNROLL-001  
**Version:** 1.0.00  
**Status:** C transformation and O3 Optimizer DLL dispatch are implemented for the bounded single-block subset documented below. The public host `--o3` profile now runs Pass 1→12 cumulatively and independently verifies every pass output. Direct and stage/provenance fixtures are registered but not run; consolidated build/test/CI remains pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

Unroll only small loops whose exact trip count and complete control-flow behavior are statically proven. This is a code-size/performance trade-off, not a heuristic based on source appearance.

Pass 12 runs after Pass 10 LICM and Pass 11 Loop Strength Reduction. It consumes only independently verified OIR and must not rely on target facts that are absent from the explicit compilation profile.

## 2. Initial supported loop form

The first implementation supports only a canonical single-block **post-tested** counted loop (a do-while-shaped OIR loop). The header is also the latch, so the body executes before its terminating condition is evaluated. The comparison must consume the updated induction value, not the incoming header parameter; this distinction is mandatory for exact trip-count calculation:

- One reachable header block and one existing preheader.
- The header is also the sole latch; its only backedge is a self-edge.
- Exactly one exit edge leaves the loop.
- The loop has one unsigned integer induction block parameter with one preheader initial argument and one self-edge update argument.
- The update is a canonical constant-step ADD.
- The loop condition is an exact supported unsigned integer comparison between the latch update value and a loop-invariant constant bound; the true successor is the self-backedge and the false successor is the sole exit.
- The comparison predicate, initial value, step direction and bound yield one exact finite trip count without relying on signed overflow or host arithmetic.
- The trip count accounts for post-tested execution (at least one body execution), is proven without wraparound, and is within the fixed implementation limit and projected code-size budget.

Multi-block loops, multiple latches, early exits, nested loops, irreducible CFGs and unknown trip counts remain unchanged.

## 3. Body restrictions

The initial body allow-list is limited to deterministic PURE, non-trapping scalar instructions with explicit result types and supported operands. Reject:

- CALL, LOAD, STORE, allocation/lifetime, volatile/atomic and memory-effect operations.
- CHECK/TRAP obligations, MAY_TRAP instructions and unknown opcode effects.
- Runtime-check guards or branch-associated fault protocols.
- Unsupported block parameters, edge arguments, cross-iteration aliasing or values live outside the loop.
- Any instruction whose source/conversion provenance cannot be cloned exactly.
- Any loop with observable side effects or a condition whose value cannot be statically evaluated for each iteration.

No instruction may be speculated beyond the exact iterations proven by the trip-count analysis.

## 4. Unroll algorithm contract

For trip count `N`:

1. Validate the loop and compute `N` using checked integer arithmetic and the exact OIR comparison/update semantics.
2. Compute projected instruction count and serialized payload growth before allocating output.
3. Build an iteration-local SSA remap for every cloned result. The induction parameter for iteration `k+1` maps to the checked update result from iteration `k`.
4. Clone the loop body in execution order for exactly `N` iterations, rewriting each VALUE operand through the current iteration map.
5. Replace the final loop condition/backedge with the original exit edge and preserve its destination/edge arguments.
6. Rebuild dense instruction/value IDs, block ranges, edge arguments and every OIR_MODULE-owned instruction/value reference.
7. Clone SOURCE_MAP origins for each emitted instruction and clone/update CONVERSION_MAP records for each cloned CAST; if either codec cannot express the required one-to-many mapping without losing provenance, return no-change.
8. Reopen the complete payload and publish only after all structural and metadata checks succeed.

The original module is immutable. The pass is transactional: no partial output escapes on failure.

## 5. Budgets and deterministic policy

- Maximum full-unroll trip count: 8 iterations.
- Maximum added instructions: 256.
- Maximum serialized payload growth: 64 KiB.
- All limits are checked before output construction and are constants in the pass contract, not user-tunable hidden heuristics.
- If any budget is exceeded, return no-change.
- Identical verified input and profile produce identical output bytes.
- No randomized ordering, hash iteration, wall-clock timing or host CPU inspection is permitted.

These initial limits may be changed only by a versioned design update with corresponding boundary tests.

## 6. Required metadata and identity behavior

The pass must remap all OIR_MODULE-owned instruction/value references and preserve block/function/type identity. SOURCE_MAP must retain the same source/AST origin for every cloned instruction while assigning a unique new instruction ID. CONVERSION_MAP must preserve semantic conversion identity and exact source/result type/value provenance for each cloned CAST. Runtime-check obligations cannot be cloned in this initial scope; their presence causes no-change. Unknown optional sections cause no-change unless a versioned remapper proves their references are unaffected.

## 7. Required tests

- A computed trip count of 0 is a mandatory no-change rejection. Valid post-tested loops execute at least once, so the direct fixture cannot produce zero from a valid canonical module. Positive trip counts 1, 2 and 8 exercise the supported range; 9 must no-change.
- Positive canonical counted loop with exact body clone ordering.
- Ascending and descending forms only if their OIR predicates/updates are explicitly supported.
- Off-by-one boundaries for every supported comparison predicate.
- Zero step, wrong direction, overflow and non-finite/unknown count rejection.
- Multi-block, multiple-latch, nested, early-exit and irreducible CFG rejection.
- Side-effect, MAY_TRAP, CHECK/TRAP, runtime-obligation and unknown-opcode rejection.
- SSA value/operand/edge argument remapping and live-out rejection.
- SOURCE_MAP and CONVERSION_MAP one-to-many provenance cloning.
- Code-size/payload budget boundaries.
- Deterministic output, input immutability and second-run no-change.
- Optimizer DLL dispatch and independent Verifier acceptance of changed artifacts.

**Boundary interpretation:** a computed zero-trip result is not a valid post-tested loop execution count. It indicates a predicate/direction mismatch or an invalid canonical form and MUST be rejected before cloning; it must never be normalized to one iteration.

The direct fixture currently covers trip counts 1, 2, 8 and 9, zero-step rejection, clone order/SSA remapping, input immutability and resulting CFG closure. The full negative matrix above (including nested/multi-latch/early-exit/body-effect/budget and malformed-form cases) remains to be expanded. Test execution is deferred to the consolidated test window; no unrun test is reported as passed.

## 8. Exit criteria

Pass 12 code completion requires exact trip-count proof, bounded cloning, complete SSA/CFG/metadata remapping, direct and stage fixtures, documentation and static review. Verification completion additionally requires the independent Verifier path and cross-platform/sanitizer/Valgrind results. The host `--o3` profile remains disabled until Passes 10–12 are code-complete and the host runs O1→O2→O3 cumulatively with independent verification after every pass.


## Shared rewrite-construction increment

The owned OIR snapshot and append-only table helpers are shared construction infrastructure used by the Pass 11/12 transactional builders. Pass 12's bounded clone builder and SOURCE_MAP one-to-many provenance reconstruction are now implemented in the C pass and Optimizer DLL stage; see Section 10.


## 10. C implementation and stage integration

Implemented in omnicore-sdk/src/oir/oir_optimizer_loop_unroll.c/.h and registered as occ_oir_optimizer_loop_unroll. The first implementation is narrower than the full design contract:

- Exactly one natural loop in the module; the loop header is also its sole latch.
- One preheader, one header induction block parameter, exactly two incoming edge arguments (preheader and self-edge), one false/exit edge, and no exit block parameters or loop live-outs.
- Exact unsigned post-tested trip count from the shared induction analysis; only 1–8 iterations are accepted.
- Body instructions must have fixed operand shape, a result, PURE/non-trapping descriptor flags, and VALUE or integer-immediate operands. CAST, floating immediates, calls, memory, runtime checks, traps, unsupported CFG, runtime-check obligations and memory-access records are rejected; function-level effect metadata is preserved because the rewrite does not move or introduce effectful operations.
- The first N-1 body iterations are cloned in order with per-iteration SSA value maps. The original body is retained as the final iteration; its induction input is rewritten to the previous clone's update result.
- The final comparison remains, but the conditional terminator becomes an unconditional branch to the proven exit. The self-edge argument is removed; the preheader argument and induction parameter remain valid.
- Instruction/value/operand tables and block ranges are rebuilt transactionally. The output is serialized and reopened before publication.
- The stage remaps original SOURCE_MAP entities and appends synthetic entities for every clone. CONVERSION_MAP instruction IDs are remapped; CAST instructions in the loop body are rejected, so no one-to-many conversion record cloning is needed for this subset. Unknown/duplicate sidecars force no-change.
- Budgets are enforced before allocation: at most 8 iterations, 256 added instructions, and 64 KiB OIR payload growth.

Direct fixture: test_oir_loop_unroll.c covers 1, 2 and 8 iterations, rejects 9 iterations and zero step, checks clone order/IDs, removes the backedge, verifies input immutability and confirms the resulting CFG has no loop. Stage fixture: test_oir_optimizer_stage_module.c exercises the 8-iteration rewrite and synthetic SOURCE_MAP entities. Fixtures are registered but not executed.

The current implementation processes one canonical loop per module and fails closed outside this subset. It is not yet a claim of general-purpose loop unrolling or host --o3 readiness.
