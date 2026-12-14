# OCC — Post-SEM open items and deferred topics

> Tracking-only inventory. This document records gaps that have been identified but are not part of the current SEM-009 implementation slice. They are not silently considered complete, and they are not being expanded into implementation tasks until the Semantic sequence is finished and the backlog is prioritized. Detailed normative design belongs to the relevant future phase/specification.

## Current gate

- **SEM-008:** VERIFIED for the supported Semantic subset. First-class callable lambda values, ownership capture and runtime closure lowering remain explicitly deferred; do not reopen the verified subset unless a new contract is scheduled.
- **SEM-009:** VERIFIED/CLOSED for the supported static Semantic contract by coordinator final acceptance on 2026-12-06. Exact latest plan/register CI [47606668840](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47606668840) passed all five jobs. No independent reviewer sign-off was available; this process limitation is explicitly recorded and is not misrepresented as independent review. Deferred runtime/ABI topics below remain open.
- **SEM-010:** VERIFIED for the current C Semantic contract on 2026-12-10. Exact source/test head `1f0d629e2aefd94d63c23e410b51b83a75a519d1`; CI [48482008645](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48482008645) passed all five jobs. No further select/scan/control-transfer permutations are planned absent a reproduced defect.
- **SEM-011:** VERIFIED on 2026-12-15 for the current C Semantic contract. Exact source/test head `1061a6785a646e9a51a4fd53167fa7afc38dd30a`; CI [49376883255](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49376883255), attempt 2 passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Catch-local `e`, rules/apply/on, unroll/loop, Handler/flow, Thread module calls/blocks, OS/hardware-facing intrinsics and malformed AST paths are audited. Runtime error ABI, Thread race-freedom and OS/hardware runtime guarantees remain explicitly outside the static Semantic claim. See `docs/SEM-011-CATCH-BINDING.md` and `docs/SEM-011-NEXUS-CONSTRUCTS.md`.
- **SEM-012:** VERIFIED on 2026-12-15 for diagnostic input integrity and Semantic collector-rejection propagation. Exact source/test head `8a25dcfaaae6738c5ce785fb3a4a86584fee4f31`; CI [49405546330](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49405546330) passed all five jobs. Diagnostic collector rejection now fails closed and is surfaced as a Semantic result status.
- **SEM-013:** VERIFIED on 2026-12-15. Existing OIR semantic-artifact reader validates schema and cross-table references; `semantic_result_finalize()` now also rejects inconsistent table pointers/count/capacity before dereference. Regression tests cover null scope/type storage and count-over-capacity. Exact source/test head `e9f6ca6e9c83d4bb1b05f2386fb103b8fa259e34`; CI [49408632289](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49408632289) passed all five jobs.
- **SEM-014: VERIFIED.** Exact final branch head `dba17bdc0eb58f9f3e035f38d85970701fa9d0aa`; CI [49411395928](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49411395928) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind). Jump CFG edge/scope/lifetime legality remains assigned to OIR/MR-OIR-016.

## Identified gaps — defer detailed design

### A. Ownership / Handler / Area-Zone / ABI
1. **Allocation return provenance and ownership:** function-returned allocation handles/addresses cannot currently preserve allocation identity and lifetime. Current Semantic rejects these cases; no returned-owner ABI exists.
2. **Tuple/member/index allocation provenance:** tuple-backed ownership transfer remains rejected; extend only after a precise aggregate provenance model and tests are planned.
3. **Handler runtime lifecycle:** Semantic validates capture/release/lifetime, but runtime Handler table close/destructor behavior is not established by those checks.
4. **Area/Zone target/runtime contract:** placement, shared-memory behavior, target support matrix, width/alignment/capacity/failure semantics and synchronization/memory ordering need a separate runtime/target specification.
5. **Memory operators `<<` / `>>`:** existing direction/shape checks do not settle full type, layout, capacity, copy-vs-move and runtime ordering contract.
6. **Cross-thread ownership and message contract:** global read/write effects, shared resource lifetime, spawn/join completion, message ownership and cross-thread release/synchronization need a unified Thread Runtime contract. Current capture rules are static restrictions, not a race-freedom guarantee.

### B. Closures / callbacks / external interfaces
7. **First-class callable closures:** lambda-to-callback assignment and invocation through stored inferred bindings are not supported; runtime closure environment/invocation lowering is deferred.
8. **Closure ownership capture/destruction:** moving ownership into a closure requires deterministic drop/destruction semantics.
9. **Callback retention ABI:** external registration, callback retention, cancellation and destruction/lifetime are not described by callback signature compatibility.
10. **Imported/extern ownership contracts:** ownership-bearing arguments, parameter modes, returned allocation provenance and reference-origin metadata require explicit interface/schema representation.
11. **Function defaults across module boundaries:** local default parameter syntax/validation exists, but default-expression payload/evaluation across module interfaces needs OIR/module-interface representation and specification.

### C. Semantic completion and downstream gates
12. **SEM-010:** control-flow/path-sensitive validation — VERIFIED for the current Semantic contract; evidence and phase boundary recorded in `docs/SEM-010-CONTROL-FLOW.md`.
13. **SEM-011:** VERIFIED for the current static C Semantic contract; runtime/ABI guarantees listed in the SEM-011 audit remain deferred by design.
14. **SEM-012: VERIFIED.** Diagnostic consistency, stable codes, source spans, suggestions, bounded collection and fail-closed collector rejection; see `SEMANTIC_COMPLETION_PLAN.md`.
15. **SEM-013: VERIFIED.** Semantic result table-storage integrity and downstream artifact validation; exact-head CI 5/5 passed.
16. **SEM-014: VERIFIED.** Exact final branch head `dba17bdc0eb58f9f3e035f38d85970701fa9d0aa`; CI [49411395928](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49411395928) passed 5/5. The immediate next phase is main-branch folder organization and development synchronization, not OIR implementation.
17. **OIR sequence:** Semantic is verified, but OIR work is deliberately not the immediate next task. First reorganize `main` according to `PROPOSED_LAYOUT.md`, preserve `NFS Docs/` unchanged, move only confirmed obsolete/duplicate/build material under `temp/`, then synchronize the development branch into the reorganized main branch. OIR begins only after this repository-structure phase is complete.

18. **Nexus Flow catch error binding (`?->`): VERIFIED — 2026-12-15.** `NEXUS-FLOW-REFERENCE.md` §26.4 defines `(e)` as the error binding available inside the catch block. Semantic now creates a catch-local `e` binding (`any` pending a concrete error payload contract), annotates it, and removes it at catch exit. Tests cover in-block use, no leakage, and outer-name visibility after catch. Exact-head CI #6526 attempt 2 passed all five jobs. See `docs/SEM-011-CATCH-BINDING.md`.

## Post-SEM priority rule

SEM-009 supported static Semantic scope is closed. Continue the remaining SEM-010–SEM-014 sequence; do not reopen SEM-009 unless a concrete integration defect is found. Once the full Semantic release gate is complete, finish the planned main-branch folder reorganization and development-branch synchronization before opening OIR work. Then use this inventory to rank known gaps by dependency and architectural impact. No item in this list is marked implemented merely because it is listed here.

- **Nexus label/jump CFG contract (`label:>`, `jump(label)`):** target resolution, predecessor edges, lexical-scope exit cleanup, and prohibited deeper/sibling-scope entry. Syntax reference assigns OIR lifetime semantics/tests to MR-OIR-016; do not approximate in the recursive Semantic walker. Tracked in `docs/SEM-010-CONTROL-FLOW.md` as an explicit phase boundary.
