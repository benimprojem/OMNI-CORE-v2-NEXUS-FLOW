# OCC OIR Optimizer — Pass Inventory and Safety Contract

**Document ID:** OC2-OIR-OPTIMIZER-001  
**Status:** O1, O2 and O3 are implemented and enabled. O1 executes Pass 1–5; cumulative O2 executes Pass 1–9. The host verifies every pass output with the independent Verifier. O3 Pass 10 is code-complete for its conservative subset, including payload rewrite, OIR_MODULE reference remapping, SOURCE_MAP/CONVERSION_MAP remapping and O3-gated Optimizer DLL dispatch. Static audit fixes are recorded in `O3_LICM_DESIGN.md`. Pass 11 now has a C strength-reduction transformation and O3 stage dispatch for one proven canonical loop: two preheader constants, a latch recurrence ADD, a header parameter, edge/use rewrites, dense instruction-ID remapping, and SOURCE_MAP/CONVERSION_MAP handling. Pass 12 now has a bounded C unroller and O3 stage dispatch for one canonical single-block loop, with per-iteration SSA cloning, final-iteration branch normalization, self-edge removal, and synthetic SOURCE_MAP cloning. Direct and stage fixtures are registered but not run. The host driver now contains a cumulative Pass 1→12 O3 sequence and routes each pass output through the same independent-Verifier loop used by O1/O2. The public `--o3` option now selects the cumulative Pass 1→12 host sequence. The CMake host-pipeline fixture invokes the same public option and checks numeric pass order, independent-Verifier acceptance after every pass, persisted verified OIR_MODULE output and Codegen suppression under `--stop-after-verify`. The fixtures are authored but not run; consolidated build/test/CI remains pending. A shared `OirModuleOwnedInput` snapshot/rebuild layer now copies every OIR_MODULE table (including runtime-check, memory/effect, block-parameter and edge-argument tables) into owned mutable storage and serializes through the validating `oir_module_write` path; its direct round-trip/edit fixture is authored but not run. Pass 12's zero-trip boundary is explicitly rejected for post-tested loops. Test execution and CI are deferred to the consolidated test window. O3 is enabled. O4 code is integrated as Pass 1→13 with explicit resolved family/CPU input; release eligibility remains gated on a source-backed concrete CPU profile and consolidated tests. O2 profile integration passed exact CI run `50515013428` with 89 CTests and Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
**Branch:** `refactor/c-core-roadmap`  
**Scope:** Architecture-independent OIR transformations before target-specific Codegen.

## O4 prerequisite — Target Profile handoff

O4 code is integrated, but release eligibility remains gated on source-backed concrete CPU data and consolidated tests. OIR artifact kind 13 supports legacy family schema 2.0 input and resolved family/CPU schema 2.2 input. The host selects a family with --target (or native host default) and a CPU implementation from the fixed targets/ registry. Cross-target O4 requires --cpu; native O4 performs runtime identity lookup when --cpu is omitted and admits it only when the database mapping points to an evidence-complete schema 2.2 scheduling profile. It binds both exact profile byte sequences into a job-scoped resolved artifact; the Optimizer independently verifies the composition fingerprint, reparses both profiles and reruns compatibility validation. CPU schema 2.2 requires per-fact evidence for issue width, every shared execution-resource capacity, separate opcode latency/initiation interval and every opcode eligibility alternative.

The five checked-in profiles (Linux64, Win64, BareMetal64, macOS_AArch64 and RV32IMC) are platform/ISA **family** profiles with generic CPU identities, not concrete microarchitectures. ISA compatibility does not determine issue width, execution-unit capacity or opcode latency. Do not insert representative or guessed hardware values into them. Keep them at schema 2.0 and preserve their O1–O3 compatibility. A separate CPU implementation .target must be selected with --cpu for O4.

**O4 release gate:** the resolved family/CPU artifact, --cpu CLI, Optimizer-side independent validation, Pass 13 deterministic basic-block scheduler and Pass 1→13 host/Verifier pipeline are implemented. The remaining data gate is at least one concrete CPU implementation profile with independently traceable per-fact evidence for the eight-opcode Pass 13 subset. The canonical machine forms and comparison exclusion are defined in [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md). See [O4 Target Profile Handoff](O4_TARGET_PROFILE_HANDOFF_DESIGN.md), §§4.4–4.6.

See [O4 Native Target and Optimization Independence](O4_NATIVE_TARGET_AND_OPTIMIZATION.md) for the normative CLI contract separating native target selection from optimization level.

## 1. Purpose and stage boundary

The Optimizer consumes only an OIR artifact accepted by the independent OIR Verifier. It emits a new OIR artifact and never emits machine code. The host must run the independent Verifier again after every pass that changes the artifact. A failed pass or failed post-pass verification prevents the artifact from reaching Codegen.

Pipeline:

```text
Semantic AST -> OIR Lowering -> Independent Verifier
                                  |
                                  v
                            OIR Optimizer
                                  |
                         verify after each pass
                                  |
                                  v
                               Codegen
```

No optimization is requested by default; the Optimizer is skipped. `--o1`, `--o2` and `--o3` are supported. The host runs O3 Pass 1→12 cumulatively with per-pass independent verification. The CMake fixture exercises it and verifies each pass in order; build/test/CI remains pending. `--o4` selects Pass 1→13 for the resolved target; native target selection is independent (`--native`, or native by default), and cross-target selection uses `--target <family>`. Cross-target O4 requires explicit `--cpu <cpu_implementation_profile>`. Native O4 performs runtime identity lookup when `--cpu` is omitted and fails closed unless that identity maps to an evidence-complete CPU schema 2.2 scheduling profile. `--native` alone does not enable optimization; without `--o1`…`--o4`, the Optimizer is skipped while independent OIR verification remains mandatory. The optimizer stage is optional, but its verification boundary is not.

## 2. Non-negotiable safety rules

1. **Verified input only.** Accept only OIR_MODULE artifacts whose producer stage is the registered Lowering stage or a registered Optimizer stage and whose validity/job identity is accepted by the host. Never accept an arbitrary producer ID.
2. **Verifier remains independent.** Optimizer checks are not a substitute for the Verifier. The Optimizer does not repair malformed input.
3. **Verify each changed output.** Each pass produces a complete artifact; the host invokes the independent Verifier before another pass or Codegen consumes it. A pass that makes no change may return the original artifact identity without fabricating a new producer.
4. **Fail closed.** Unknown required sections, opcodes, type forms, effects, or analysis states disable the affected transformation or fail the pass. Never guess language semantics.
5. **Determinism.** Given identical verified OIR, target capability input, profile and pass versions, pass order, IDs, output bytes (apart from documented envelope provenance), and diagnostics must be deterministic. No wall-clock, random, thread-scheduling or hash-iteration ordering may affect results.
6. **Semantic preservation.** Preserve observable results, traps, control-flow behavior, memory effects, atomic/volatile operations, calling convention and source/provenance obligations.
7. **Metadata is part of the artifact.** SOURCE_MAP, CONVERSION_MAP, runtime-check obligations and all unknown optional sections must be preserved or rewritten by a section-specific, versioned rule. Dropping a sidecar is not an acceptable optimization.
8. **Target facts are explicit.** Target-dependent transformations require a normalized target capability/profile input. Host CPU properties must not be substituted for target facts.
9. **No unproven memory reasoning.** Until Semantic ownership/lifetime and alias provenance are represented and verified, memory-affecting operations are ordering barriers. No load/store motion, dead-store elimination, alias-based CSE, allocation coalescing or memory promotion.
10. **No cache-placement claims.** Alignment is an address guarantee, not an L2/L3 placement or residency guarantee.

## 3. Pass catalogue by optimization level

Levels are cumulative. A pass is enabled only when every prerequisite below is present in the verified artifact and the target profile, if needed, is known.

### `--o1` — conservative scalar cleanup

| Order | Pass | Required facts | Allowed initial scope | Explicit exclusions |
|---:|---|---|---|---|
| 1 | Constant evaluation / folding | Exact OIR type, width, signedness, float family and opcode semantics | Fold scalar integer/boolean operations only when the result is exactly representable and no runtime trap/overflow behavior changes | No host-C overflow assumptions; no unsupported 128-bit immediate; no NaN/FP reassociation; no uncertain signed division |
| 2 | Local algebraic simplification | Exact scalar type and operation semantics | Registered unsigned absorbing identities; identical unsigned `x - x` and `x XOR x` fold to zero | No reassociation, distributivity, fast-math or bit-width assumptions |
| 3 (pass ID 3) | Local SSA value forwarding | Same-block order, exact canonical type identity, unsigned integer type, PURE/non-trapping opcode descriptor, and a known earlier source | Rewrite later VALUE uses for `x & x -> x`, `x | x -> x`, `x XOR 0 -> x`, `x + 0 -> x`, and `x * 1 -> x`; preserve all instruction/value/block IDs and definitions | No signed arithmetic, cross-block propagation, commutative reordering, conversions, shifts, block parameters, edge arguments, runtime obligations, memory-access references, or external sidecars without a section remapper |
| 4 (pass ID 4) | Local CFG cleanup | Verified CFG, exact boolean type/value facts, and edge-argument/block-parameter consistency | Collapse identical-destination conditional branches; also select a destination when the condition is a preceding same-block `const.bool` with immediate 0 or 1. The selected destination must belong to the same function. The module must have no block parameters, edge arguments or runtime-check obligations. | No cross-block constant propagation, block merging or unreachable-block deletion until dominance and sidecar/provenance remapping are specified |
| 5 (pass ID 5) | Dead pure value elimination | Complete SSA use graph (instruction operands + edge arguments), opcode effect descriptor, result/use validity, exact unsigned scalar type facts, dense instruction/value ID remap, and section-specific metadata rewrite rules | Initial implementation removes only unused unsigned integer constants, boolean constants, unsigned bitwise operations and unsigned comparisons when their opcode is PURE and non-trapping; all surviving IDs/references and block ranges are rewritten and independently verified | Never remove MAY_TRAP, CHECK/TRAP, CALL, LOAD/STORE, volatile/atomic, terminators, metadata-referenced instructions without a rewrite rule, or anything when an unknown optional section may contain opaque ID references |

**Implemented O1 subset (five independent pass IDs; Pass 4's identical-target and constant-boolean cases are covered by direct and independent-Verifier tests and validated by CI run `50464706068`; Pass 1's constant-shift extension is validated by CI run `50468396861`; both runs passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind):**

- **Pass 1 — constant folding:** unsigned integer ADD/SUB/MUL/DIV/REM/BIT_AND/BIT_OR/BIT_XOR, unary BIT_NOT, unsigned constant CMP_EQ/CMP_NE/CMP_LT/CMP_LE/CMP_GT/CMP_GE, same-SSA-value integer comparisons (signed or unsigned, 8/16/32/64/128-bit; `char`/`rune` excluded), and BIT_SHL/BIT_SHR for 8/16/32/64-bit supported left/result types. Shift folding requires same-block unsigned constants; the count may have a different supported unsigned integer width, and counts greater than or equal to the left width fold to zero. Signed/dynamic counts remain unchanged. Binary operations require both constants to be earlier in the same block; results must be exactly representable. Division/remainder by zero and overflow/underflow remain unchanged. All signed arithmetic folding remains disabled because the OIR language contract has not yet frozen signed overflow and promotion behavior.
- **Pass 2 — local algebraic simplification:** `x * 0 -> 0`, `x & 0 -> 0`, `x | MAX -> MAX`, `x % 1 -> 0`, `x - x -> 0`, and `x XOR x -> 0` for supported unsigned integer widths; identical signed integer SSA operands are also folded for `x XOR x` because the bitwise identity is independent of signed overflow. Exactly one operand must be a known same-block constant for the absorbing identities; the other SSA definition is preserved. Both-constant cases are left to pass 1.

Passes 1 and 2 preserve instruction IDs, result SSA IDs and sidecar sections; only the operand table is compacted. Pass 5 currently removes unused result-producing instructions only from a narrower proven-safe subset: unsigned integer constants, boolean constants, unsigned bitwise operations and unsigned comparisons, with opcode descriptors explicitly marking them PURE and non-trapping. Arithmetic ADD/SUB/MUL, signed operations, floating-point operations and CAST remain roots until type-dependent overflow/conversion effects have an explicit verified contract. Unknown opcodes, calls, memory operations, traps, terminators, runtime-check references, memory-access references, block parameters and edge arguments are treated conservatively as roots. It deterministically compacts instruction/value/operand tables and rewrites defining-instruction IDs, operand value references, block ranges, runtime-check references, block-parameter values, edge-argument values and memory-access instruction IDs. The independent Verifier remains the final acceptance gate. The stage wrapper currently runs DCE only for payload-only artifacts; if any external sidecar is present, it returns the unchanged payload until a section-specific ID remapper is registered. Pass 4 collapses identical-destination conditional branches and selects the true/false destination when the condition is a `const.bool` defined earlier in the same block. It requires a canonical CFG, a valid boolean type and 0/1 immediate, a same-function target, and a terminator at the end of the source block. It preserves instruction/value/block IDs and rebuilds the operand table. It returns no-change whenever block parameters, edge arguments or runtime-check obligations exist; cross-block propagation, CFG merging and unreachable-block deletion remain out of scope until dominance, edge and provenance rewrites are fully specified.

**DCE sidecar boundary:** the payload remapper covers all ID-bearing tables in OIR_MODULE schema 1.7. The stage wrapper nevertheless refuses to transform an artifact that carries any external section besides the module payload. This intentionally protects SOURCE_MAP, CONVERSION_MAP, METADATA and unknown optional sections from stale references. Such artifacts are passed through unchanged until a versioned section-specific remapping rule is implemented.

### `--o2` — standard scalar data-flow optimization

| Order | Pass | Required facts | Scope | Exclusions |
|---:|---|---|---|---|
| 1 | All eligible O1 passes | O1 prerequisites | As above | As above |
| 2 (pass ID 6) | Same-block common subexpression elimination | Verified block order, exact canonical type and operand identity, unsigned integer semantics, exact PURE opcode descriptor | Redirect later same-block uses for identical `BIT_AND`, `BIT_OR`, and `BIT_XOR` expressions; preserve all instruction/value/block IDs and definitions | No cross-block CSE, signed/float/arithmetic/shift/comparison/cast operations, sidecars, block parameters, edge arguments, runtime obligations or memory-access records |
| 3 (pass ID 7) | Block-parameter copy propagation | Shared validated CFG/dominator API, complete incoming edge coverage, identical incoming SSA values, exact canonical type identity and per-use dominance | For non-entry block parameters, redirect instruction VALUE operands only when every incoming CFG edge supplies the same dominating value; preserve edge arguments, all IDs and definitions | No identity-CAST inference, conversion erasure, edge-argument rewriting, alias chains, entry parameters, sidecars, runtime obligations, memory-access records or unproven dominance; see [O2 Copy Propagation Design](O2_COPY_PROPAGATION_DESIGN.md) |
| 4 (pass ID 8) | Sparse conditional constant propagation | CFG, block parameters, edge arguments, typed constant lattice and exact branch predicate semantics | Propagate constants and mark edges executable without changing observable trap behavior | No speculative evaluation; no unsupported arithmetic/float cases; see [O2 SCCP Design](O2_SCCP_DESIGN.md) |
| 5 (pass ID 9) | Redundant comparison/branch simplification | SCCP result, exact boolean/branch semantics and complete edge arguments | Rewrite a proven constant COND_BRANCH to BRANCH; keep selected edge arguments and normalize successor index to zero | Do not remove required runtime guards, alter trap reachability, delete unreachable blocks or renumber IDs; see [O2 Pass 9 Design](O2_PASS9_BRANCH_SIMPLIFICATION_DESIGN.md) |

**O2 CSE implementation status:** Pass ID 6 is implemented and registered in the stage DLL. Its allow-list is currently limited to unsigned 8/16/32/64-bit `BIT_AND`, `BIT_OR`, and `BIT_XOR` with exact PURE descriptor flags and exact operand/type identity. The pass redirects later same-block VALUE uses to the earliest matching result while preserving instruction/value/block IDs and retaining the redundant instruction for DCE. Direct C API tests and stage-DLL dispatch tests cover the positive case, input immutability and idempotence. The independent Verifier acceptance fixture passes; CI run `50492878964` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). The pass rejects external sidecars and block-parameter/edge-argument/runtime-obligation/memory-access/runtime-payload records. The shared validated dominator/reachability API now exists and is consumed by the independent Verifier. Pass 6 itself remains same-block only; cross-block CSE still requires a separate equivalence/use-dominance implementation and tests. The O2 CLI profile is enabled after the cumulative Pass 1–9 host sequence and per-pass Verifier loop passed exact CI run `50515013428` (5/5).

**O2 Pass 8 implementation status:** Pass ID 8 is registered in the stage DLL and O2-gated. The conservative allow-list covers canonical boolean/unsigned constants, unsigned bitwise operations and unsigned comparisons. The C11 fixed-point driver handles executable edges, block parameters, diamonds and loops; the payload rewrite preserves stable IDs and all non-operand tables. Stage output is independently verified. Tests cover unsigned 8/16/32/64-bit boundaries, signed/MAY_TRAP exclusions, true/false branches, equal/different diamonds, loop backedges, deterministic analysis, rewrite idempotence, runtime-check/memory/effect tables and external sidecars. Exact CI runs 50511036136 through 50512353507 passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Pass 8 is closed for this documented conservative subset. Host `--o2` is enabled: the host runs cumulative Pass 1–9 and independently verifies every output; exact CI run `50515013428` passed 5/5.

**O2 Pass 9 implementation status:** Normative gate [O2 Pass 9 Branch Simplification Design](O2_PASS9_BRANCH_SIMPLIFICATION_DESIGN.md) version 1.0.00 is written. The C11 API now consumes Pass 8 facts, rewrites only exact typed boolean constant branches, rebuilds the selected edge-argument set and preserves stable IDs. Pass ID 9 is registered and O2-gated in the stage DLL. Direct tests cover true/false selection, parallel-edge argument filtering, malformed edge facts, OVERDEFINED/UNDEFINED no-change and idempotence. The stage fixture is independently verified and preserves metadata/backedge arguments. Exact CI run `50513945504` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Runtime-check-obligation branch skip and obligation preservation are covered; exact CI run `50514375049` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Final exact CI run `50515013428` passed all 89 CTests and Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5), including stage output verification and second-run idempotence. Pass 9 is closed for this conservative subset. Host `--o2` is enabled: cumulative Pass 1–9 and host-controlled per-pass Verifier orchestration passed exact CI run `50515013428` (5/5).

**O2 Pass 7 implementation status:** Pass ID 7 is registered in the stage DLL and requires optimization level O2. It forwards only non-entry block parameters whose complete incoming edge-argument set carries one identical SSA value of the exact same OIR type, and whose source dominates the target and every rewritten instruction use. Only instruction VALUE operands are redirected; edge-argument records, block parameters and all IDs remain unchanged. Alias chains, entry parameters, runtime obligations, memory-access records and artifacts with external sidecars are excluded. Direct positive/mismatch, immutability and idempotence tests, stage-DLL dispatch and independent Verifier acceptance are present. CI run `50496777834` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). `--o2` is enabled after cumulative Pass 1–9 host orchestration and independent Verifier after every pass passed exact CI run `50515013428` (5/5).

### `--o3` — advanced control-flow and scalar optimization

| Order | Pass | Required facts | Scope | Exclusions |
|---:|---|---|---|---|
| 1 | All eligible O1/O2 passes | Prior-level prerequisites | As above | As above |
| 2 (Pass ID 10) | Loop-invariant code motion | Natural-loop/preheader/dominance analysis, descriptor effects, scalar type and metadata remapping | Independent unsigned integer scalar arithmetic, integer comparisons, bitwise operations and constants with operands dominating an existing preheader | No signed/FP arithmetic, memory operations, calls, MAY_TRAP operations, allocation/lifetime changes, runtime-check-associated candidates or speculation |
| 3 (Pass ID 11) | Loop strength reduction | Canonical single-latch induction recurrence, invariant stride, exact unsigned arithmetic semantics, transactional SSA/edge rewrite | Replace loop-local `induction * constant` with a new additive recurrence and header block parameter | No signed/FP/pointer arithmetic, multi-latch/nested loops, unknown overflow semantics, live-outs or unsupported provenance |
| 4 (Pass ID 12) | Conservative loop unrolling | Exact finite trip count, canonical single-block loop, pure/non-trapping body, checked code-size and metadata cloning | Fully unroll a small bounded counted loop only when all iterations and exit behavior are proven | No unknown trip count, early/multiple exits, multi-block/nested loops, memory/call/trap behavior, unsupported sidecars or code-size blowup |

**O3 implementation gate:** Pass 10 LICM, Pass 11 strength reduction and Pass 12 bounded loop unrolling now have C implementations and O3-gated Optimizer DLL dispatch. Pass 11 rebuilds its recurrence parameter/edge arguments and instruction-ID map, with SOURCE_MAP synthetic records and CONVERSION_MAP remapping. Pass 12 clones a bounded single-block loop with per-iteration SSA maps, removes its self-edge and clones SOURCE_MAP provenance; loop-body CAST is rejected and existing CONVERSION_MAP IDs are remapped. Direct fixtures and stage/provenance fixtures are registered but have not been run. The implementations intentionally support only their documented conservative subsets. The host --o3 profile is enabled. It executes Pass 1→12 cumulatively and independently verifies every pass output; the consolidated test window is still pending.
### `--o4` — aggressive, target-aware optimization

| Order | Pass | Required facts | Scope | Exclusions |
|---:|---|---|---|---|
| 1 | All eligible O1–O3 passes | Prior-level prerequisites | As above | As above |
| 2 | Target-aware instruction selection hints / scalar scheduling | Explicit target ISA, latency/throughput and register-file descriptors | Reorder only independent pure non-trapping scalar instructions where dependency and observable order are preserved | No target guessing; no reordering across effects or traps |
| 3 | Register-pressure-aware scheduling | Verified liveness, target register classes/counts and ABI reserved-register set | Prefer schedules that reduce peak live ranges | Register assignment/spilling is a backend concern unless a future target-independent virtual-register contract is defined |
| 4 | Profile-guided transforms (future) | Versioned, validated profile data and deterministic policy | Only after profile format and reproducibility contract exist | Not part of the first optimizer implementation |

O4 does not mean “unsafe by default.” Every transformation remains subject to the same semantic-preservation and independent-verification gates.

## 4. Analysis dependency and invalidation model

Analyses are invocation-local and keyed to the exact immutable input artifact identity plus schema/registry versions. A pass must declare the analyses it reads and invalidates.

| Analysis | Depends on | Invalidated by |
|---|---|---|
| Type/effect facts | Verified OIR type, opcode and memory/effect tables | Any type, opcode, effect or memory metadata rewrite |
| Use-def chains | Instruction/value/operand tables | Instruction, operand, result or block-parameter rewrite |
| CFG / predecessor graph | Blocks, terminators, branch operands | Terminator, block or edge-argument rewrite |
| Dominators / reachability | Verified CFG | Any CFG rewrite |
| Liveness | CFG + use-def | Any instruction, operand, CFG or edge-argument rewrite |
| Loop forest | CFG + dominators | Any CFG rewrite |
| Constant lattice | Type/effect facts + use-def + CFG | Any relevant instruction, operand, type or CFG rewrite |
| Alias / memory dependence | Not available in current contract | Must not be consumed until explicit provenance analysis exists |

After an invalidating pass, dependent analyses are recomputed before reuse. A pass may not mutate the input artifact while an analysis still references it.

## 5. Ordering constraints

- Input Verifier precedes all passes.
- Constant evaluation precedes branch simplification; branch simplification precedes DCE so newly unused conditions/constants can be removed in the same O1 run.
- CFG simplification precedes recomputation of dominators, liveness and loop information.
- Copy propagation precedes CSE when it can canonicalize operands; CSE precedes DCE.
- SCCP must not make speculative evaluations of trapping operations.
- Loop transforms run only after CFG, dominator and loop analyses are valid.
- Any pass changing instruction IDs, blocks, edges, types or metadata must update SOURCE_MAP, CONVERSION_MAP, runtime-check obligations and every section it owns; otherwise the pass is rejected.
- Independent Verifier runs after every artifact-changing pass, not only at the end of the selected level.

## 6. ZONE alignment policy — candidate, not a cache guarantee

ZONE's proposed minimum alignment is **64 bytes** for eligible allocations/objects, subject to target capability validation. This is not yet an OIR 1.6 memory-access rule and must not be silently applied to existing memory metadata.

The design must distinguish:

- **requested alignment**: what the allocation/producer asks for;
- **guaranteed alignment**: what the allocator/target contract proves;
- **object alignment**: alignment of an individual object;
- **stride alignment**: alignment between adjacent elements/records;
- **base alignment**: alignment of the allocation region itself.

Rules for the eventual implementation:

1. A 64-byte guarantee is emitted only when the target allocator/ABI guarantees it or the runtime performs a validated over-allocation-and-adjustment scheme.
2. Existing stronger explicit alignment is preserved; weaker explicit alignment is not silently upgraded unless the allocation contract permits the added padding and cost.
3. The optimizer must not infer alignment from a variable name, address-space ID, cache topology or source-level `zone` keyword alone. It requires verified Semantic allocation provenance.
4. False-sharing reduction is evaluated against padding, memory footprint, allocator fragmentation and stride effects.
5. If the target cache-line size is unknown or differs, use the target's explicit alignment capability or keep the optimization disabled.
6. Alignment does not choose a cache level, map an object to L2/L3, pin it, or guarantee residency. Cache placement is hardware-controlled.

**Current decision:** retain 64 bytes as a ZONE optimization candidate. Do not emit a 64-byte memory-access guarantee or claim L2/L3 targeting until Semantic provenance, target allocator guarantees and tests are present.

## 7. Memory, effects and trap barriers

Under the current OIR schema 1.6 contract:
- LOAD and STORE carry typed pointer/address-space/access metadata.
- Function effects are conservative upper bounds and CALL effects are transitively verified.
- The verifier does not yet prove allocation identity, liveness, bounds, exclusive borrow or alias disjointness.
- Therefore LOAD, STORE, CALL, CHECK, TRAP, volatile and atomic operations are barriers for the initial optimizer.
- No memory-sensitive optimization is enabled by this document.

A future memory optimizer requires a separate accepted design increment for Semantic ownership/lifetime provenance, alias analysis, memory dependence, allocation identity and target/runtime behavior.

## 8. Artifact, provenance and deterministic ID rules

- The original OIR artifact is immutable during each pass.
- A pass writes to a distinct output buffer and publishes it only after successful serialization.
- IDs are stable where an in-place semantic replacement is possible; new IDs are allocated monotonically after the current maximum in deterministic traversal order.
- Removed IDs are not reused within an optimization pipeline.
- Every rewritten or removed instruction's source/conversion/runtime-check provenance is handled by an explicit mapping rule. If no rule exists, the transformation is not legal.
- Unknown optional sections are copied byte-for-byte and in original canonical order. Unknown required sections fail closed.
- Pass diagnostics use stable pass ID + diagnostic code + affected OIR identifiers; iteration order is deterministic.

## 9. Pass ABI and module boundary

The Optimizer is a separate shared-library stage using the existing `OccStageModuleV1` ABI. It must not expose a parallel optimizer-specific ABI.

The stage descriptor must identify:
- stable optimizer module/stage IDs;
- accepted input artifact kind/schema range;
- registered input producer stages (Lowering and Optimizer only);
- supported optimization levels and pass IDs;
- target/profile requirements;
- determinism and reentrancy flags.

The host owns input/output artifact buffers and invokes the Verifier between passes. The optimizer owns only invocation-local temporary memory and releases it before returning. It must not retain host pointers or mutate the input artifact.

Stage identities, the config artifact kind and pass request encoding are specified in [Optimizer Stage Integration](OPTIMIZER_STAGE_INTEGRATION.md) and [OIR Optimizer Configuration](../../oir/OIR_OPTIMIZER_CONFIG.md). Do not allocate IDs or modify the common ABI until the inventory and module resolver/driver integration points have been checked.

## 10. Existing draft reconciliation

The existing documents under this directory contain useful candidate topics but also claims that are not established by the current OIR or C implementation:

- AST desugaring, HLO, SIMD/multithreaded tokenization and target pruning belong to frontend/parser/lexer/semantic design, not this OIR Optimizer.
- Runtime format-string conversion is a lowering/runtime contract, not a generic OIR optimization pass.
- “DAG prevents deadlocks/races”, fixed-size memory gives deterministic latency, O(1) ready maps/timing wheels, cache-line isolation and zero-CPU wait behavior are runtime/scheduler or target/runtime topics; they are not proven by current OIR.
- Graph-coloring allocation, register mapping, spill insertion and inline-assembly register protection are not implemented by the current OIR Optimizer and should not be described as existing behavior.
- Claims that 64-byte alignment eliminates false sharing or targets L2/L3 are too strong. Alignment can help isolate objects only under a verified allocation/stride contract and still has padding costs.
- Compile-time format conversion is a candidate frontend/lowering/runtime optimization and needs a concrete format-string AST/ABI contract before implementation.

These documents remain historical/design notes until individually reconciled with an implemented and tested pass. This inventory is the controlling optimizer safety and sequencing document.

## 11. Implementation exit criteria

The Optimizer is not complete until all of the following are true:

- Pass inventory and dependencies are accepted and reflected in the driver/CLI profile.
- Separate C shared-library module uses the common stage ABI.
- Only registered verified OIR producer stages are accepted.
- Each pass has positive, negative, boundary, determinism and semantic-equivalence tests.
- Every changed pass output is independently verified before the next pass.
- Sidecar and unknown optional-section preservation is tested.
- Windows, Ubuntu, macOS, ASan/UBSan and Valgrind CI pass on the exact commit.
- Target-dependent passes have target capability fixtures; unsupported targets fail closed.
- Documentation and project status describe only implemented/tested passes.


### Pass 3 — local SSA value forwarding (implemented)

This pass is separate from Pass 2 because it redirects uses from one SSA result to another rather than replacing an operation with a constant. The implementation is registered as stable pass ID 3 and runs after Pass 2, before Pass 4 CFG cleanup and Pass 5 DCE. It supports `x & x -> x`, `x | x -> x`, `x XOR 0 -> x`, `x + 0 -> x`, and `x * 1 -> x` for supported unsigned integer types when the opcode descriptor is PURE and non-trapping. Only same-block, earlier-defined values with identical canonical type IDs are eligible. Alias chains are resolved deterministically; only VALUE operand references are rewritten. Instruction, value and block IDs, definitions, metadata and payload length remain unchanged.

The pass rejects malformed/non-canonical instruction or operand ranges, unknown opcodes/shapes, non-dominating or cross-block sources, type mismatches, block parameters, edge arguments, runtime-check obligations, memory-access records and external sidecar sections. It does not compact or delete instructions; DCE remains a separate later pass. Direct tests cover all five identities in a chained fixture, signed-type refusal, byte-for-byte input immutability and idempotence. The stage dispatch and O1 driver sequence invoke the independent Verifier immediately after this pass. The pass is included in CI run validation before it is marked complete.

## 12. O2 first-pass closure and remaining gates

The initial same-basic-block CSE subset is implemented and registered as Pass ID 6. Its allow-list is unsigned `BIT_AND`, `BIT_OR`, and `BIT_XOR`; it preserves IDs and redirects only later same-block VALUE uses. Direct C API, stage-DLL, input-immutability, idempotence, and independent Verifier acceptance tests are present. CI run `50492878964` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).

The shared bounded C11 CFG/reachability/dominator API is implemented and consumed by both Verifier and Optimizer. Its direct tests and Verifier integration passed CI run `50495927386` (5/5). Pass 7's initial block-parameter alias subset is implemented and independently verified; CI run `50496777834` passed all five jobs. Pass 7 rewrites instruction VALUE operands only and deliberately preserves edge-argument records and all IDs.

O2 is enabled: Passes 6–9, cumulative host Pass 1–9 ordering and independent Verifier acceptance after every changed pass passed exact CI run `50515013428`. Cross-block CSE remains a separate future implementation; the existence of shared CFG analysis does not itself enable it. Memory/alias transformations remain prohibited until Semantic ownership/lifetime provenance is complete. O3 is enabled; O4 code is integrated and data/test gated.


## O4 target-aware scheduling implementation

Pass 13 is implemented as a bounded deterministic basic-block list scheduler for pure, non-trapping scalar instructions. O4 CPU eligibility requires complete evidence-backed costs for eight single-instruction 64-bit integer operations: ADD, SUB, MUL, NEG and bitwise AND/OR/XOR/NOT. Comparisons are excluded until a multi-instruction boolean-lowering bundle model exists. CONST_INT/FLOAT/BOOL are compile-time values placed before runtime operations. The scheduler builds same-block SSA dependencies, prioritizes critical paths deterministically and respects issue width, globally shared per-cycle execution-resource capacity, opcode latency and integer-cycle initiation interval. Sub-cycle reciprocal throughput is represented through evidenced eligible ports/resource capacity; it is not rounded into a fractional schema 2.2 initiation interval. OIR internal instruction references are rewritten transactionally; SOURCE_MAP and CONVERSION_MAP are remapped by the Optimizer DLL; the host independently Verifies each pass output. Blocks outside the supported subset remain unchanged. O4 requires the resolved family/CPU schema 2.2 artifact; Codegen remains family-bound. A concrete source-backed CPU profile and end-to-end test evidence remain release gates. See [O4_TARGET_PROFILE_HANDOFF_DESIGN.md](O4_TARGET_PROFILE_HANDOFF_DESIGN.md), §§4.4–4.6, and [O4_OIR_MACHINE_LOWERING_CONTRACT.md](O4_OIR_MACHINE_LOWERING_CONTRACT.md).

## O3 shared rewrite infrastructure status — 2026-12-22

- `oir_module_owned_copy()` provides a deep owned snapshot of all OIR_MODULE tables.
- Append-only helpers now support VALUE, OPERAND, INSTRUCTION, BLOCK_PARAMETER and EDGE_ARGUMENT records, keeping `OirModuleInput` pointers/counts synchronized and rejecting invalid dense IDs/references and unsupported legacy schema use.
- `test_oir_module_owned` now covers append synchronization and legacy CFG-table rejection. The fixture is authored but has not been run.
- Pass 11 and Pass 12 C transformations, instruction-ID remapping, SOURCE_MAP/CONVERSION_MAP handling and O3-gated stage dispatch are implemented for their documented subsets. Direct and stage fixtures are authored but not run. The cumulative host Pass 1→12 pipeline now invokes the independent Verifier after every pass; public `--o3` is enabled and `--o4` remains unavailable.


### O3 Pass 11/12 code implementation increment — 2026-12-22

- Pass 11 transformation: oir_optimizer_strength_reduction.c/.h; direct test extension in test_oir_loop_induction.c.
- Pass 12 transformation: oir_optimizer_loop_unroll.c/.h; new direct fixture test_oir_loop_unroll.c.
- Optimizer DLL dispatch now recognizes Pass IDs 11 and 12 at O3 only. Both paths rebuild SOURCE_MAP provenance; CONVERSION_MAP instruction references are remapped; unsupported/duplicate sidecars fail closed.
- test_oir_optimizer_stage_module.c contains Pass 11 and Pass 12 end-to-end stage fixtures with source-map synthetic-entity assertions.
- CMake registers both libraries and the direct Pass 12 fixture.
- No build, tests, Verifier execution or CI was run. O3 host profile is enabled; its fixtures await the consolidated test window.
