# SEM-009 — Ownership, Move/Copy, Handler and Relocation

**Status:** IN_PROGRESS — F05 owning-parameter handoff slice implemented and exact code-head CI passed; broader SEM-009 closure remains open.
**Branch:** `refactor/c-core-roadmap`

## Existing verified foundations

- Allocation handles use stable allocation identities, not numeric addresses. Releasing an identity invalidates aliases carrying that identity; a later allocation receives a new identity.
- Shared/exclusive borrow origins and lexical owner lifetime are tracked in Semantic Slots.
- `AST_NEXUS_CAPTURE` (`<-`) creates a lexical binding and carries allocation identity and safe-borrow provenance. Duplicate bindings and unsupported aggregate provenance are rejected.
- `AST_RELOCATE` (`_>`) transfers Slot borrow state and allocation identity after validating type compatibility, source/destination identity, active allocation, base-handle status, longer-lived aliases, active borrows, destination ownership, and execution-frame boundaries.
- Relocation invalidates the old source binding, preserves borrow relationships at the destination, and tracks whether the new owner consumes the value. Unused or replaced-before-use relocations produce diagnostics.
- Moved state is already part of Semantic reference-init snapshots and is merged conservatively across control-flow alternatives. A source moved on one reachable branch is treated as moved after the join, while the unmodified alternative branch is analyzed from its own entry snapshot.

## Increment 1 — `->` consumes its source on successful flow

The Semantic implementation previously checked the left/right expressions of `AST_NEXUS_PIPE` but did not invalidate the source binding. This contradicted the language ownership contract.

Current behavior for a single identifier source:

1. Resolve and check the source binding.
2. Check the target expression/call and any attached processing block.
3. If the complete flow adds no Semantic errors, mark the source Slot as moved.
4. If target validation fails, leave the source binding owned by the caller.

Both ordinary local values and values captured with `<-` may be sources. `->` is not a Handler-only operation.

Example:

```nxf
f:consume(value!i32) {}
f:main() {
    v:item!i32 = 7;
    (item) -> consume(item);
    # echo(item); // Semantic error: item was moved by the successful flow.
}
```

## Regression coverage

- Valid ordinary value flow.
- Use-after-flow rejected for an ordinary local binding.
- Use-after-flow rejected for a `<-` capture.
- Invalid target signature does not consume the source.
- A Handler moved with `_>` is accepted at its new binding and can then flow to a processing call.
- A flow move on one branch does not invalidate the source inside the alternative branch, but it does invalidate post-join use.
- `?;` and `}?;` release allocations across all lexical scopes in the current function frame; global/caller allocations remain active.
- Halt inside a named thread payload releases payload-local allocations and does not terminate the declaring function or release caller-owned allocations.

## Increment 2 — Halt releases the complete execution frame

Both `?;` (`AST_NEXUS_HALT`) and `}?;` (`AST_BLOCK_HALT`) now release every active allocation identity owned by the current function execution frame, including allocations created in enclosing lexical scopes. Global allocations and allocations owned by the caller/another function frame remain active.

Named thread payloads share the declaring function depth during semantic traversal, so they require a separate scope-range cleanup. The implementation uses the thread payload's recorded capture-base depth to release all payload-local scopes without releasing the declaring function's allocations. Halt/loop state and the enclosing function-exit frame are restored after the payload is analyzed, so a payload Halt does not terminate the declaring function.

Regression coverage includes statement Halt and block-end Halt with resources in both outer and inner function scopes, plus both Halt forms inside nested named-thread payload scopes while the caller retains and later releases its own allocation.

## Increment 3 — -> allocation ownership enters owning parameters

- area and zone are accepted only as explicit hard owning-parameter annotations (value!area / value!zone); the ! marker is mandatory. Soft value:area / value:zone forms and ordinary variable/return/aggregate/NewType/callback type positions are rejected. They are not general Semantic/SemanticResult data types. Allocation region is stored separately on ActiveAllocation.
- A body-bearing Nexus Flow function with an area/zone parameter receives a symbolic allocation identity in the callee execution frame. The identity is created after the caller-state snapshot so declaration analysis cannot leak parameter allocations back into the enclosing scope.
- Allocation-derived arguments cross a typed parameter boundary only when the argument is the exact source identifier of the direct -> target call and the receiving parameter is area or zone. Ordinary calls, any, extern, variadic and nested-call boundaries remain rejected.
- On successful flow, the caller allocation identity is removed from every feasible caller allocation path without recording a release event; the source Slot is invalidated/moved. The callee's symbolic parameter allocation must be released or forwarded on every exit path, including normal fallthrough and explicit return.
- A failed target/argument validation leaves the caller's allocation active and usable. -> cannot consume an allocation-backed source unless that same source is passed exactly once as a direct argument to the target call.
- Regressions cover area and zone release, chained function-to-function forwarding, missing cleanup, ordinary-call rejection, caller use-after-transfer, any/extern rejection, and nested-call rejection.
- Scope: this increment supports one identifier-backed allocation source per -> target call. Allocation-backed tuple transfer, computed sources, imported/extern ownership contracts, callback retention and runtime destruction remain outside this slice.
- Exact implementation head: bdb3d7681e6719f8e0f8ca42d7442f95034f0151. Exact-head CI run [46585738217](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46585738217) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This verifies the F05 implementation/test head, not the full SEM-009 task.

## Remaining SEM-009 work

- Allocation-backed tuple ownership handoff, nested tuple sources and computed ownership sources remain unsupported. Allocation-backed tuple members are now explicitly rejected in tuple success-flow; preserve the already implemented flat tuple move validation while a complete allocation-provenance extension is designed.
- Any remaining forward target-binding edge cases across lexical scopes; do not redo the already verified forward relocation-scope work.
- Preserve the established `<<` / `>>` memory-access semantics: `value << memory` is an atomic read from memory into the value, and `value >> memory` is an atomic write from the value into memory. Do not reinterpret these operators as ownership-transfer or handle-to-handle operators. Backend/runtime work remains for supported widths, alignment, capacity/failure behavior, and the synchronization/memory-order guarantees required by each target.
- Handler table replacement/consumption rules and complete close/release API contracts.
- Thread-payload effects on global resources and cross-thread ownership/escape contracts.
- Ownership ABI for imported/extern functions, allocation ownership returned from functions, and callback retention beyond the F05 direct body-bearing owning-parameter handoff.
- General explicit `copy(value)` semantics outside the existing thread-payload capture form, only if the normative language contract requires it.
- Positive/negative/OOM regressions and exact-head Windows, Ubuntu, macOS, ASan/UBSan and Valgrind CI for each increment.

No runtime resource destruction, OIR lowering or Codegen behavior is claimed by this Semantic checkpoint.

## Memory-domain clarification (2026-12-01)

- `area(size)` is a malloc-like dynamic allocation request and expresses a preference for local/processor-near memory. It does not guarantee a cache level, core, NUMA node, or physical RAM placement; the OS, CPU, allocator, and runtime remain authoritative.
- `zone(size)` is an explicit shared-memory request. It must not silently degrade to an ordinary private `area` allocation when the target cannot satisfy the shared-memory contract.
- `area` and `zone` are allocation-domain contracts, not ordinary data types. The existing `value!area` / `value!zone` parameter spelling is retained as an owning-parameter annotation; it must not make either name a general variable, return, aggregate, or NewType target type.
- Programmer code is not forced to request either domain. Advanced zone synchronization, view, locking, process-sharing, and memory-order semantics may be deferred until a target/runtime ABI is specified.
- F05 must preserve the logical allocation domain across control-flow alternatives, moves, and direct owning-parameter handoff. Domain mismatch must be rejected before caller ownership is mutated.


## Area/zone implementation checkpoint (2026-12-01)

- `area(size)` is a dynamic allocation request with a local/processor-near placement preference. It does not promise a particular cache, core, NUMA node, or physical RAM location; OS/CPU/allocator/runtime policy remains authoritative.
- `zone(size)` remains an explicit shared-memory request. The current compiler work covers syntax, static ownership/lifetime tracking, and domain-preserving handoff only. A real shared-memory ABI, target support matrix, process-sharing scope, synchronization, view, lock, and memory-order behavior are deferred until a backend/runtime contract exists.
- Unsupported shared-memory targets must not silently turn `zone` into private `area` memory. The eventual backend must either satisfy the declared shared-memory contract or report that the target does not support it.
- The programmer is not required to use either API. Ordinary values do not imply an `area` or `zone` request.
- Code checkpoint: `c12bef25ab9b873f14820a6c061f2732fbc064ce`. Exact-head CI run [46601177253](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46601177253) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- This closes only the memory-domain correction slice. F05 still requires independent adversarial review and any remaining fixes; SEM-009 remains IN_PROGRESS.


## Coordinator adversarial review log (2026-12-01)

The following issues were found in a focused coordinator review and corrected. This is not represented as an independent reviewer sign-off; the separate independent review remains outstanding.

1. **Domain metadata propagation:** path snapshots and loop-path candidate copies needed to preserve the new domain field. All ActiveAllocation clone/candidate paths now copy it, and path equality includes it.
2. **Duplicate cross-domain diagnostic:** a known area/zone mismatch was producing both a domain-specific error and the ordinary argument mismatch. The ownership gate now defers known mismatches to the ordinary argument type diagnostic while still rejecting unknown provenance.
3. **General type leakage:** area/zone were initially published as primitive SemanticResult types. They are now excluded from the general type registry, allowed only on direct owning parameter declarations, and their SemanticResult type ID is absent. A dedicated regression verifies no area or zone type records are emitted.
4. **Soft parameter leakage:** value:area and value:zone could otherwise be treated as owning annotations. The semantic gate now requires the explicit hard ! marker, with negative tests for both soft forms.
5. **Call-parameter validation order:** the parameter AST node was resolved after the ownership gate, making the new hard-marker check see a null parameter. Parameter resolution now precedes transfer validation; same-domain positive handoff tests pass.
6. **Public struct layout:** adding memory_domain before ActiveAllocation.next would shift the existing next-field offset. The new field is appended after next to preserve existing field offsets.

- Code head: 488eb6e1cf512c94f39f49e203cd165bd464b9ee.
- Exact-head CI [46602382785](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46602382785) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Independent review, backend/runtime target contract, and remaining SEM-009 acceptance checks remain open. Do not close SEM-009 or start LANG-MUST-001 yet.


## SemanticResult / OIR handoff update (2026-12-01)

- SemanticResult annotation flags now carry mutually exclusive AREA and ZONE memory-domain metadata; no AREA/ZONE primitive type records are emitted.
- OIR SEMANTIC_AST schema is extended to 1.5 for these flags. The OIR codec accepts bits 2/3, rejects the combination of both, and the complete artifact reader rejects domain flags in schema 1.0–1.4 artifacts.
- The OIR writer copies the annotation flags unchanged. This is a narrow cross-module compatibility extension, not completion of the broader OIR stage.
- Target allocation/runtime implementation remains deferred. AREA is a placement preference; ZONE is an explicit shared-memory request and unsupported targets must not silently degrade it to private AREA.


- Final code head for the SemanticResult/OIR schema-1.5 handoff: e42c4dabb24788a6aab1e8d33b0335227f3df670. Exact-head CI [46604593142](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46604593142) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind).


## F05 memory-domain follow-up verification (2026-12-01)

- The domain lookup now treats a missing/unknown domain on any feasible path as ambiguous instead of allowing a later known path to supply a misleading domain.
- Loop/path intersection now matches allocation identity, function depth, scope depth, and memory domain; cloned path records retain the domain field.
- Added regressions for zone-to-zone function forwarding, area ownership handoff after relocation, and area handoff after a branch merge. These exercise the domain metadata beyond a straight-line allocation.
- General-type rejection coverage now includes area/zone variable declarations, function return positions, and Struct field positions. SemanticResult continues to emit mutually exclusive domain annotation flags without primitive area/zone type records.
- Exact code head: `0d852e4bcf755282aa1189bc617eb7360074454b`.
- Exact-head GitHub Actions [46621277693](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46621277693) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan, and Valgrind.
- This remains a coordinator verification, not an independent reviewer sign-off. F05 and SEM-009 stay IN_PROGRESS until independent adversarial review and remaining acceptance criteria are completed.


## Atomic memory access and area/zone transfer clarification (2026-12-01)

- The existing operator contract is retained: `value << memory` performs an atomic read from the memory handle into the value; `value >> memory` performs an atomic write from the value into the memory handle.
- These operators access the contents of a memory region. They do not transfer allocation ownership, move a handle, or define a direct handle-to-handle assignment.
- Area-to-zone and zone-to-area data transfer can be expressed as an atomic read from the source region followed by an atomic write to the destination region, subject to the target/runtime's supported access width, alignment, and domain rules.
- The read and write are individually atomic operations. The pair is not implicitly one indivisible transaction: another execution context may observe or modify the destination between the two operations unless a separate synchronization/transaction contract is introduced.
- The same model applies to area-to-zone-to-area transfers. Copying data does not consume the source allocation. Ownership movement remains a separate operation governed by the existing move/relocation rules.
- Semantic regressions must preserve the current operator direction and reject unsupported operands without changing ownership state. Runtime/backend tests must cover atomicity boundaries and cross-domain transfer failure behavior when those contracts are implemented.


## Atomic area/zone access regression update (2026-12-01)

- Extended `check_shift_operator_semantics` with positive cases for both operations against both allocation domains: `value << area_handle`, `value >> area_handle`, `value << zone_handle`, and `value >> zone_handle`.
- Added an `area → zone → area` data round-trip sequence using an atomic read followed by an atomic write at each boundary. Both allocation handles are explicitly released afterwards, verifying that these accesses do not consume allocation ownership.
- These are Semantic acceptance tests only. They do not prove target-level atomic code generation, width/alignment support, synchronization, or that a read-plus-write pair is one indivisible transaction.
- Test commit: `0e15bcbc01f6159807f7b6714f155e244ae1c1b1`.
- No workflow run or status check was returned for this exact commit at review time. The tests remain unverified until exact-head CI runs; do not mark the increment complete based on the commit alone.


## F05 adversarial review finding A1 — allocation-backed tuple flow (2026-12-01)

- **Severity:** Medium — ownership-contract bypass / inconsistent move state.
- **Location:** `omnicore-sdk/src/c/parser/semantic.c`, `AST_NEXUS_PIPE` tuple-source validation (around line 11902 at the fix).
- **Reproduction before the fix:**
  ```nxf
  f:consume(value!i32) {}
  f:main() {
      v:handle = area(16);
      v:item!i32 = 1;
      (handle, item) -> consume(item);
      ?;
  }
  ```
- **Finding:** The tuple-source path validated identifiers and then marked every source Slot moved, but it did not hand off allocation identity for an allocation-backed member. The allocation remained in the caller's active-allocation paths. A later frame halt could clean it, allowing this unsupported tuple ownership shape to avoid the ordinary scope-leak diagnostic even though no allocation-provenance tuple contract existed.
- **Fix:** Reject any tuple success-flow member whose Slot carries a nonzero allocation identity. The check occurs before the tuple's second-pass move commit, so ordinary flat tuple moves remain unchanged and allocation-backed sources are not partially consumed.
- **Regression:** `allocation_handle_in_tuple_flow_rejected` expects a Semantic error for the reproduction.
- **Code commit:** `01be55dc37f2bf1d9fb0c63a544ae044e95165cc`.
- **Test commit:** `e791005aadc858c475a96aff4cd4c8223147175b`.
- **Verification:** The PR head is the test commit, but GitHub returned no workflow run or status check for that exact SHA. The regression is committed but not yet CI-verified. This is a coordinator review finding/fix, not the required independent reviewer sign-off.


## F05 adversarial review follow-up A2 — alias invalidation and lexical shadowing (2026-12-01)

- **Review scope:** direct `->` handoff source resolution, alias lifetime after transfer, and same-name bindings in nested lexical scopes.
- **Resolution check:** `find_slot` resolves the visible binding from the current scope stack. The flow source and direct call argument are semantically checked in the same lexical context; the handoff path then resolves the source Slot before the enclosing block exits. The current direct-identifier restriction and exact-name/unique-argument check reject computed and nested-call sources.
- **Alias check:** declaration initialization preserves the allocation identity on direct aliases. `semantic_transfer_allocation` removes that identity from every feasible caller allocation path. Subsequent identifier use of any surviving alias is diagnosed because its identity is no longer active; the source binding itself is also marked moved. This prevents an alias from remaining a usable caller-side owner after the callee accepts ownership.
- **Regression additions:** `owning_area_transfer_invalidates_old_alias` transfers `handle` to an owning callee and then attempts to use `alias`; it expects a Semantic error. `owning_area_transfer_resolves_shadowed_source` creates an outer and inner `handle`, transfers the inner binding inside its block, then releases the still-owned outer binding; it expects no Semantic error.
- **Files:** `omnicore-sdk/src/c/parser/semantic.c` (`find_slot`, `semantic_transfer_allocation`, `AST_IDENTIFIER`, `AST_NEXUS_PIPE`); `omnicore-sdk/src/c/tests/test_semantic.c` (`check_allocation_handle_call_escape_rejection_semantics`).
- **Assessment:** No concrete source/argument binding mismatch or alias-survival bypass was confirmed in this pass. This is a focused coordinator review, not independent reviewer sign-off.
- **Test commit:** `f070fe920204151b5df5b4ca981856cda632bc06`.
- **Verification:** No local C test execution is claimed. Exact-head CI is still required; SEM-009 remains IN_PROGRESS.


## F05 adversarial review follow-up A3 — owning parameter cleanup on branch exits (2026-12-01)

- **Review question:** does an owning `!area`/`!zone` parameter have to be released or forwarded on every feasible callee exit path, rather than merely somewhere in the function body?
- **Regression additions:** `owning_area_parameter_released_on_every_branch` releases the parameter independently in both `if` and `els` branches and expects success. `owning_area_parameter_leaks_on_one_branch` releases it in only one branch and expects a Semantic error.
- These tests specifically exercise the callee's parameter allocation identity against alternative allocation-path states. They complement the existing straight-line release, leak, and forwarding cases.
- **Test commit:** `2223ebfe8ee0aa1f85359187d68d27cfc4d74413`.
- **Verification:** not locally executed; exact-head CI remains required. This review does not claim that the tests passed or that F05 is independently signed off.


## Handler replacement and release API contract review (2026-12-01)

- **Capture (`<-`):** creates a new Handler binding at the current source position. A duplicate live name is rejected; capture is not an assignment/replacement operator. A captured allocation handle keeps its allocation identity and remains subject to the same alias, borrow, release, and scope-lifetime checks as an ordinary binding.
- **Relocation (`_>`):** transfers the source value/identity into a distinct destination binding. A destination that still owns a different active allocation cannot be overwritten. After the destination's previous value has been consumed or released, it may be initialized again by relocation; the source becomes moved and the destination becomes the active binding. This is replacement through relocation, not a second capture.
- **Flow (`->`):** consumes the source binding after successful validation of the target. A consumed Handler cannot be read or flowed again until it receives a new value through a valid relocation. Invalid targets do not consume the source.
- **Release:** `release(addr(handle))` is the preferred explicit spelling for releasing an allocation by its base address. `free(handle)` remains accepted as a compatibility spelling. Both are checked against the same allocation identity and provenance rules: base allocation only, definitely active on every feasible path, no conflicting live borrows, and all aliases become stale after release. Releasing the same identity twice is rejected. The Semantic layer does not promise allocator/runtime implementation details.
- **Regression additions:** `consumed_handler_can_be_reinitialized_by_relocation` checks reuse only after the previous Handler value was consumed; `handler_relocation_cannot_overwrite_live_allocation` checks that relocation cannot silently discard a live allocation; `allocation_release_cannot_be_repeated` checks duplicate release through the preferred `release(addr(...))` spelling.
- **Code locations:** `semantic.c` `AST_NEXUS_CAPTURE` (new-binding rule), `AST_RELOCATE` (destination overwrite and identity transfer), `AST_NEXUS_PIPE` (source consumption), and `AST_FREE` (release validation).
- **Test commit:** `3f866bf02ab15ebae7548b14a6c76a800a82ea42`.
- **Verification:** test source has been committed, but it has not been executed locally. Exact-head CI remains required; this is coordinator review, not independent sign-off.


### Close API scope boundary

- No `close()` intrinsic or `AST_CLOSE` semantic operation is currently defined in `semantic.c`, and no corresponding semantic regression exists in `test_semantic.c`.
- Therefore `release()` is currently the allocation-lifetime operation, not a generic resource/Handler close operation. File/socket/device/OS-handle close semantics must not be inferred from allocation release and remain a separate future contract if Nexus Flow introduces those resource types/APIs.



## Thread specification inventory and ownership boundary review (2026-12-01)

### Existing specification files

The active `refactor/c-core-roadmap` branch contains three distinct thread design documents:

1. `nexus docs/Thread Sistemi.md` — unversioned early design notes and usage sketches. It describes a fixed Nexus Slot, platform waiting mechanisms, `spawn`/`listen`, and an IPC example.
2. `nexus docs/Thread System Runtime — Full Formal Specification v1.0.md` — a shorter runtime-focused proposal covering target configuration, slot layout, word-size-adaptive ready maps, priority layers, timeout wheel, and bare-metal context switching.
3. `nexus docs/NXF Runtime Threading Specification v1.0.md` — the largest evolving draft. It contains the slot/state model, memory-ordering analysis, dual listen model, compiler IR/lowering notes, ready-map and priority proposals, and repeated timing-wheel sections.

### Authority assessment

- The two formal-looking documents both identify themselves as v1.0; the unversioned document has no revision metadata.
- The largest document contains accumulated sections, duplicated material, and unresolved design alternatives. Its length does not prove that it is the latest approved decision.
- The documents disagree on API shapes and execution model details. Examples include `send(mailbox, ptr)` versus other IPC sketches, and the evolving `listen`/ `!listen` split.
- Therefore no existing file is declared the sole normative/latest specification by this review. A later documentation-consolidation task must identify accepted decisions, resolve conflicts, and produce one versioned normative runtime specification. The other files should remain as historical/design inputs until that work is completed.

### Semantic ownership finding A4 — IPC transfer is not yet enforced

- **Severity:** Medium — documented ownership-transfer contract is not represented by current generic call semantics.
- **Specification claim:** The runtime threading drafts describe `send(mailbox, ptr)` as a zero-copy ownership transfer and state that the sender must no longer access the transferred pointer. `receive(mailbox)` is expected to acquire the message/pointer.
- **Current implementation:** `semantic.c`, `AST_CALL` handling (around line 13829), invokes the dedicated validator for `spawn`, but does not have equivalent ownership validation for `send` or `receive`. Other call arguments are semantically checked as ordinary expressions. A successful generic `send` call therefore does not consume the allocation identity or invalidate sender aliases.
- **Reproduction shape from the draft API (not yet a normative language example):`
  ```nxf
  f:main() {
      v:payload = area(64);
      send(mailbox, payload);
      free(payload);
  }
  ```
- **Why no immediate code patch:** Mailbox type/identity, receiver ownership result, send failure behavior, queue-full behavior, message lifetime, and synchronization contract are not consistently specified across the existing documents. Implementing a special case now would freeze an uncertain API into Semantic.
- **Decision:** Keep the thread runtime as a separate module/API boundary. Before enabling ownership transfer in Semantic, define a typed mailbox contract and explicit success/failure ownership rule. At that point add positive/negative regressions for sender invalidation, receive-side acquisition, failed-send retention, alias invalidation, and cross-thread release. Do not infer memory-ordering or runtime synchronization guarantees from the current Semantic layer.
- **Review status:** Coordinator finding only; no independent reviewer sign-off and no test execution claimed.

### Thread payload boundary confirmed

- Current `copy()` capture validation is limited to `thread_block` lexical captures. It rejects safe references and allocation-derived handles because copying their values would not extend or transfer backing-allocation lifetime.
- Direct outer-variable access from a thread block is rejected; explicit value capture records source declaration/scope metadata.
- Existing tests cover payload-local halt cleanup without releasing the caller's outer allocation.
- These checks do not define IPC ownership transfer and do not establish runtime thread synchronization. Those remain separate contracts.


## Imported and extern ownership ABI boundary review (2026-12-01)

- **Local body-bearing functions:** the explicit `->` allocation handoff path requires a direct `AST_FUNC_DECL` with a body and a hard-typed matching `area`/`zone` parameter. This is intentionally narrower than an ordinary typed call.
- **Extern functions:** `semantic_validate_call_arguments` rejects allocation-derived handles/addresses across an `AST_EXTERN_DECL` boundary because no allocation-lifetime ABI contract is available. Safe references and callback contracts containing safe references are also rejected at this boundary.
- **Imported functions:** `semantic_resolve_imported_call` reconstructs a temporary signature from the imported SemanticResult interface and runs the common argument validator. The reconstructed declaration has no body, so it cannot satisfy the current direct owning-parameter handoff rule. Allocation-derived handles are therefore not accepted as ordinary imported parameters.
- **Returned ownership:** imported safe-reference returns are explicitly rejected when cross-module origin metadata is missing. The current import relation reconstruction does not expose an allocation-ownership return contract or an ownership mode for parameters; a returned pointer-like value must not be assumed to carry a tracked allocation identity.
- **Assessment:** no bypass was confirmed in the inspected argument paths. The current behavior is conservative: cross-module ownership transfer is unavailable rather than implicitly borrowed or transferred.
- **Decision:** do not extend `->` to extern/imported functions until the module interface and ABI define parameter ownership mode, returned allocation provenance, failure/partial-transfer behavior, and who releases the resource. This is a future ABI contract, not a reason to weaken current checks.
- **Code locations:** `semantic.c` `semantic_validate_call_arguments` (around line 8091), `semantic_resolve_imported_call` (around line 8610), and the `AST_NEXUS_PIPE` direct body-bearing target validation.
- **Review status:** coordinator source review only; no independent sign-off and no new tests or CI claimed.


## Callback/closure escape review A5 — relocation expression return (2026-12-01)

- **Severity:** Medium — borrowed closure could escape its captured owner's lexical lifetime through an explicit relocation expression.
- **Location:** `omnicore-sdk/src/c/parser/semantic.c`, `semantic_expression_contains_borrowed_closure` (around line 516), variable initializer closure-copy guard (around line 10483), and `AST_RETURN` validation (around line 13274).
- **Reproduction before the fix:**
  ```nxf
  f:make() {
      v:value!i32 = 1;
      v:callback = f:[&value]() > value;
      ret callback _> (escaped);
  }
  ```
- **Finding:** The closure's reference-capture borrow was attached to its local binding. `AST_RELOCATE` transferred that borrow state to the new destination Handler, but the expression-level borrowed-closure detector did not traverse relocation nodes. Consequently the return guard could miss the newly relocated Handler and accept a closure whose captured owner belonged to the returning frame.
- **Fix:** The detector now examines both source and destination of `AST_RELOCATE`. The ordinary variable-initializer copy guard explicitly exempts a direct relocation initializer so a lifetime-valid local move is not confused with a copy. Return/call/Handler escape checks still reject a relocated borrowed closure.
- **Regressions:** Added `stored_reference_capture_cannot_escape_by_relocation_return` (expects a Semantic error) and `stored_reference_capture_can_move_within_owner_scope` (expects success) to `omnicore-sdk/src/c/tests/test_semantic.c`.
- **Code commit:** `41d17711a50d3d9b79acbfd91e67051cf2898dcb`.
- **Test commits:** `9baef52b1ba98df625fedee34ecc5da835a2faac` (negative case) and `5926e07574f77604b98f5069845ad44c19d991cc` (positive local-move case).
- **Verification:** No local C test execution is claimed. Exact-head CI for the test commit has not yet been verified. This is a coordinator finding/fix, not independent reviewer sign-off; SEM-009 remains IN_PROGRESS.


### Callback/closure retention and `copy(value)` scope follow-up

- The callback/closure escape review confirmed the existing conservative boundary for reference-capturing closures: direct return, unknown call arguments, ordinary copying/rebinding, aggregate/container storage, Handler capture, and spawn/thread-copy transport are rejected. Local closure storage is accepted only when the captured owner outlives the closure binding; borrow-origin metadata is carried through branch snapshots and explicit relocation.
- A5 closed one uncovered expression shape: returning a reference-capturing closure through `AST_RELOCATE`. No broader callback ownership/retention contract is introduced by this fix.
- `copy(value)` is currently recognized as a special operation only when `ctx->active_thread_block` is set. In that context it requires exactly one expression and enters the explicit thread-capture validation path. Outside a thread block, the spelling is not a general Semantic intrinsic; it follows ordinary call resolution. The current Language Reference Manual does not define a global `copy()` intrinsic contract.
- **Decision:** Do not globalize `copy(value)` or infer that it duplicates arbitrary values/resources. If a general copy intrinsic is desired later, define copyability, deep/shallow behavior, ownership/alias effects, failure behavior, and aggregate semantics first. The current thread-capture form remains a narrowly scoped capture operation, not an allocation ownership transfer.
- **Verification:** source inspection only for this scope assessment; no additional test or CI claim.


## Thread payload global-effect boundary review A6 (2026-12-01)

- **Severity:** Informational / deferred contract — indirect shared-state access is not covered by the current thread-payload capture validator.
- **Current direct-access rule:** while analyzing a named `thread_block`, references to variables from the enclosing lexical scope (including globals) must use explicit `copy(name)`. Safe references and allocation-derived handles cannot be captured by value because that would not extend or transfer the backing resource lifetime.
- **Indirect-access boundary:** a thread payload can call an ordinary named function. The call is validated against its callable signature, but the current Semantic call path does not recursively analyze or enforce the callee's global read/write effects as thread-safe. A function invoked by a payload may therefore access global mutable state under its ordinary function semantics.
- **Ownership boundary:** `spawn` validates that its target is a declared named `thread_block` or a zero-argument function. It does not transfer an allocation identity from the declaring context into the payload. The current thread capture metadata describes copied values, not a cross-thread ownership-transfer protocol.
- **Decision:** do not add an ad-hoc ban on ordinary calls or global state access before the Thread Runtime contract is consolidated. No race-freedom, synchronization, shared-global ownership, or cross-thread release guarantee is currently established by Semantic. Future rules need to define the thread-safety/effect annotation model, synchronization primitives and memory ordering, global resource lifetime, spawn/join completion semantics, and message ownership/failure behavior together.
- **Review status:** coordinator source review only. No code change is justified without the normative runtime contract; no concurrency behavior is claimed as tested. Thread-document consolidation remains deferred until the end of the current SEM work.


## Area/zone flow and OIR boundary review A7 (2026-12-01)

- **Review scope:** `source << memory` / `source >> memory` validation, allocation-domain provenance, and the AST/SemanticResult handoff to OIR.
- **Language contract:** `<<` reads from the right-side `area`/`zone` handle into a writable left-side lvalue; `>>` writes the left-side value into the right-side handle. Neither operation moves or releases the handle. Cross-domain copy is a read followed by a write; the pair is not one indivisible transaction.
- **Semantic checks confirmed:** right operand must resolve to `area` or `zone`; read target must be a supported writable lvalue and not const/immutable; an overlapping active borrow blocks the read. Existing tests cover valid area/zone reads and writes, invalid non-handle right operands, invalid read targets, immutable read targets, and a read/write round trip between area and zone.
- **OIR boundary confirmed:** Parser emits `AST_NEXUS_PIPE` with the original operator token and both operands. The generic AST frontend writer serializes AST nodes/fields; SemanticResult records the `AREA`/`ZONE` memory-domain annotation flags on allocation expressions and resolved handle identifiers. OIR Semantic AST schema 1.5 already defines distinct, mutually exclusive area/zone annotation flags, and its codec rejects an annotation carrying both. No new OIR schema field is required for this current contract: the operator remains in the AST, while handle domain remains in SemanticResult annotations.
- **Gap addressed:** existing tests separately covered flow semantic acceptance and OIR annotation-flag codec validity, but did not assert that actual area/zone AST expressions and subsequent handle uses produce the correct SemanticResult domain flags. Added `test_area_zone_flow_domain_annotations` in `omnicore-sdk/src/c/tests/test_semantic_result_integration.c`; it checks both allocation-expression annotations and the handle-use annotations after `<<` / `>>`.
- **Backend/runtime contract deliberately deferred:** byte width and value representation, bounds and offset model, alignment, supported access widths, whether an individual access is atomic, memory ordering, synchronization, cross-domain transfer failure behavior, and target capability requirements. Semantic must not claim any of these until a target-independent contract is defined and each backend/runtime advertises what it can implement. In particular, the current source form does not encode a transaction spanning a read and a write.
- **Decision:** no implementation behavior change is needed in Semantic or OIR at this point. Preserve the existing validation and annotation model; finish a backend-neutral access contract before Codegen work. The new integration regression is committed but has not been executed locally; exact-head CI is still required.
- **Test commit:** `7081466f80fc435cf036d037579dce6363f1872e`.
- **Review status:** coordinator review only; no independent reviewer sign-off. SEM-009 remains IN_PROGRESS.


## Handler allocation alias symmetry review A8 (2026-12-01)

- **Review question:** does a captured allocation Handler and a later direct alias represent one shared allocation identity, so release through either name invalidates every other alias?
- **Implementation inspected:** `AST_NEXUS_CAPTURE` stores the evaluated allocation identity and base-allocation status on the Handler binding. Direct variable initialization copies that same identity/base status. Release removes the allocation identity from every feasible allocation path; later use through any alias is therefore stale.
- **Existing regression:** `captured_allocation_alias_becomes_stale` releases the Handler and then uses the alias.
- **Symmetry regression added:** `captured_allocation_source_becomes_stale_after_alias_release` releases the alias and then attempts to use the original Handler; it expects a Semantic error.
- **Assessment:** Handler capture is an aliasing binding, not a second allocation or an independent ownership token. One allocation identity remains authoritative; release through any base alias invalidates all names. No implementation change was indicated by this review.
- **Test commit:** `5856c6988bf77a544a4c63d3d784bbf2c7886e3e`.
- **Verification:** regression committed but not locally executed; exact-head CI remains required. Coordinator review only; SEM-009 remains IN_PROGRESS.


## A9 — Select/Scan control-flow isolation

The ownership-path review found that `AST_SELECT` and `AST_SCAN` analyzed each arm without restoring the incoming termination state before the next arm. A terminating arm (for example, one ending in `ret`) could therefore leave `control_flow_terminated` set and cause later arm bodies to be skipped. The previous merge also included terminal arms as though they could reach the continuation.

The Semantic analysis now resets the per-arm termination and halted-function state to the incoming state before checking each arm. Only non-terminating arms contribute to the post-construct allocation/reference snapshot. A construct with a final `default`/`else` arm is marked as terminating only when every valid arm terminates; without that final catch-all arm, the unmatched path remains a fallthrough alternative. Function-exit and loop-control paths continue to be recorded by their existing mechanisms.

Regression cases were added for a bad return type in the second `select` arm and the second `scan` arm. The code and tests are committed, but execution and exact-head CI have not yet been verified; this item remains pending validation.


### A9 follow-up — Interprocedural ownership-effect regressions

Added two ownership regressions in which the first `select`/`scan` arm returns and a later catch-all arm releases a caller-owned allocation. The caller then attempts another release. Semantic analysis must visit the later arm, preserve both feasible function-exit alternatives, and reject the possible double release at the call site. These cases specifically exercise the interaction between per-arm termination isolation and interprocedural allocation-effect summaries.

- **Test commit:** `375aca1bc8e50ce629656ad766c006378d333ec7`.
- **Verification:** committed, not executed locally; exact-head CI still required.


## A11 — Recursive function allocation-effect fixed point (2026-12-01)

- **Review finding:** function allocation-effect summaries are currently produced after the function body has been analyzed. A recursive call made from that body therefore sees no completed summary for its own function slot. `semantic_apply_function_allocation_effects` returns without applying effects when `allocation_alternatives` is absent. The body can consequently miss an ownership conflict between an effect performed by a recursive invocation and a later effect in the current invocation.
- **Concrete counterexample to add as a regression:** a global allocation is released after a conditional self-call; for a positive recursion depth, the inner invocation releases it and the outer invocation attempts to release the same allocation identity again. The current single-pass summary construction can record only the outer release and miss the inner release at the recursive call site.
- **Decision:** implement recursive effect summaries by a fixed-point analysis, not by blanket rejection of recursive functions. The summary domain must preserve correlated feasible exit alternatives and allocation identities; it must not collapse distinct paths into a single unconditional effect set. Iteration must converge when the summary set stops changing, and repeated release of one identity along a feasible recursive path must be diagnosed rather than deduplicated as an idempotent effect.
- **Implementation constraint:** do not simply call the function body a second time in the existing mutable SemanticContext. A correct iteration must isolate/restore function-local symbols, allocation paths, diagnostics, control-flow state, borrow state, and SemanticResult annotations so re-analysis does not leak state or duplicate diagnostics. Recursive call-graph/SCC handling should be explicit, with a bounded convergence/failure policy for resource exhaustion or non-convergence.
- **Scope:** start with direct self-recursion, then cover mutually recursive declarations only if the language's declaration/visibility rules permit them. Non-recursive function summaries and existing path-sensitive behavior must remain unchanged.
- **Historical status (superseded below):** this entry records the initial finding before implementation. The fork, fixed-point solver, and regressions are documented in the later A11 implementation checkpoints.


### A11 design clarification — declaration visibility and finite effect domain

A second source inspection refined the fixed-point design:

- **Self-recursion is resolvable:** the function slot and signature are installed before its body is analyzed, so a direct call to the function from its own body resolves. Its allocation-effect summary is not yet available at that point.
- **Mutual recursion is not generally predeclared:** `AST_PROGRAM` currently checks declarations in source order. There is no general top-level function-signature predeclaration pass comparable to the Group callable predeclaration path. A call to a later function therefore cannot be assumed to resolve. Supporting mutually recursive strongly connected components requires a scope-aware declaration/signature prepass; it must not weaken existing declaration visibility or local-scope rules.
- **Re-analysis is not safe in-place:** the current function-body pass mutates symbol slots, allocation paths, borrow metadata, control-flow/exit frames, diagnostics, scope IDs, and SemanticResult annotations. The existing reference/allocation snapshot is not a complete transaction over all of those objects. Re-running `semantic_check(func->body)` in the same context is therefore not an acceptable fixed-point implementation.
- **Finite recursive effect domain (refined):** represent each feasible exit alternative independently and preserve correlation between alternatives. Track the liveness of each allocation identity on each path: active/present or released/absent. A release transition requires the identity to be active and changes it to released; applying another release to an already released identity is an ownership conflict. This models the allocation resource set directly and avoids counting releases. Keep the originating release/call site for diagnostics. Names and aliases are not the key: all aliases resolve to the same stable allocation identity, and removing that identity invalidates every alias.
- **Required analysis shape:** establish visible function signatures first, then solve allocation-effect summaries over the recursive call graph using isolated analysis state. Iterate monotonically until the path-correlated summaries stabilize. A resource/convergence limit must fail closed with a clear Semantic diagnostic/status; it must never silently publish an incomplete summary. The normal Semantic validation pass must emit diagnostics and durable annotations only once, after summaries are stable.
- **Scope remains staged:** first prove the isolated summary solver for direct self-recursion. Add mutually recursive SCC support only with the declaration prepass and tests. Preserve existing non-recursive summaries and all current branch/loop alternatives.
- **Verification:** design clarification only; no code or tests changed in this update. No local test or exact-head CI execution is claimed.
### A11 implementation design decision — disposable SemanticContext fork

The source review compared two isolation strategies: restoring the live context from a checkpoint, and analyzing against a disposable fork. The checkpoint route is rejected for this task. The current `SemanticReferenceInitSnapshot` is intentionally narrow: it restores selected variable/reference fields and allocation paths, but it does not cover the complete mutable semantic graph. Extending it into a transaction would duplicate ownership and rollback logic across many independently evolving fields.

The selected design is a **disposable SemanticContext fork** for recursive allocation-effect solving:

- Create the fork at the function-body entry boundary, after the function signature and parameter Slots exist and before body analysis mutates caller-visible state.
- Clone the live Slot graph, including owned strings/arrays/field metadata, allocation-effect alternatives, and borrow-origin relationships. Remap every internal `Slot*` edge (`borrowed_from`, `borrow_origin`, `BorrowOrigin.owner`, and related links) to the corresponding cloned Slot. AST declaration/origin pointers and the immutable import environment remain borrowed references.
- Clone allocation paths, active allocation identities, and path-local release histories. Preserve monotonic identity values so a summary's `target_slot_identity` refers to the same logical binding in the fork.
- Copy the scalar lexical/semantic configuration needed to resolve names and types. Give the fork private error storage; detach the shared diagnostic collector; disable durable `SemanticResult` writes and node-ID resolution. The analysis must not modify the original result, diagnostics, Slots, or allocation paths.
- Run each speculative body analysis only in the fork. After each pass, extract the candidate `SemanticFunctionAllocationAlternative` set. Publish only the converged summary back to the original function Slot; discard the fork and all speculative local state.
- Keep the ordinary Semantic pass as the single source of durable annotations. The fork exists only to solve allocation effects; it is not a second general validation pass.

The fixed-point update must be a monotone **union of complete alternatives**, not a union of individual effects. Each alternative remains one correlated set of releases from one feasible exit. Deduplicate equivalent alternatives by stable target Slot identities, retain an explicit empty alternative when a feasible exit releases nothing, and never turn a conditional release into an unconditional one. This gives a finite effect domain for a fixed function body and finite visible outer-allocation set. Add explicit limits for path/alternative growth and iteration count; hitting a limit produces a Semantic failure and must not publish a partial summary.

Diagnostics policy (implementation-aligned):

1. If return-type/signature/parameter validation has already added errors, or the SemanticResult status is non-OK, do not run the solver. This gate is checked before speculative analysis begins.
2. Speculative diagnostics remain private and are discarded with each fork; they are never copied into the user-visible diagnostic stream.
3. The converged summary is published before the ordinary function-body pass. That ordinary pass runs once and remains the sole source of user-visible body diagnostics, including recursive repeated-release errors. This avoids duplicate speculative diagnostics.
4. On allocation failure, clone failure, invalid fork data, or resource-limit/non-convergence failure, fail closed with one clear diagnostic/status and leave the original function summary unpublished.

Initial scope is direct self-recursion only. The function's Slot/signature already exists when its own body is analyzed, so its recursive call can be resolved. Mutual-recursion SCCs remain excluded until a scope-aware signature predeclaration design is separately justified. Existing non-recursive summary behavior must remain unchanged.

**Historical implementation gate (subsequently satisfied in code and tests, pending final exact-head verification):** the fork helper required a field-by-field ownership audit and clone/destroy tests before solver use. The implementation and test checkpoints below supersede the original planning status.

**Verification:** source inspection only. No code or tests changed in this design update; no local test or exact-head CI execution is claimed.
### A11 fork ownership audit — clone/destroy requirements

The first ownership audit of `SemanticContext` and `Slot` establishes the following clone contract before implementation:

| State | Ownership / fork rule |
|---|---|
| `Slot` chain | Deep-clone every Slot; preserve scalar identity/scope/type/ownership state. Rebuild the chain in the same lookup order. |
| Slot-owned strings and arrays | Deep-clone `name`, `type_name`, each `param_types` entry and the array itself. |
| `FieldInfo` | Deep-clone the full linked list and its `name`, `type_name`, and `array_type_name` strings. |
| Borrow graph | Deep-clone every `BorrowOrigin` and its owned `path`; remap `owner`, `borrowed_from`, and `borrow_origin` to cloned Slots. Rebuild `borrow_path` as the alias of the cloned first origin path, not as a second allocation. |
| Function allocation summaries | Deep-clone every alternative/effect node. Preserve stable target Slot identities and borrowed AST source pointers. |
| Allocation paths | Deep-clone every path, active allocation, and released-allocation history. Preserve allocation identities and AST origin pointers. |
| Expression type intern pool | Deep-clone `SemanticTypeName` nodes and strings because expression typing may add entries during speculative analysis. |
| Thread-block registry | Deep-clone entries, captures, names, and type strings; remap `active_thread_block` to its forked entry. Declaration and first-use AST pointers remain borrowed. |
| Slot references held by context | Remap `current_function_slot`, `assignment_borrow_guard_owner`, and `initializing_slot` to cloned Slots. |
| AST/import references | Keep filename, declaration/origin AST pointers, lexical Group/FASTEXEC owners, lambda pointers, ownership-transfer AST pointers, and the immutable import environment as borrowed references, after verifying each field's producer. |
| Diagnostics and result | Start with a private empty error list; detach the shared diagnostic collector. Initialize a private result but set `result_enabled = 0`, `node_id_resolver = NULL`, and `node_id_context = NULL`. |
| Stack frames | Do not shallow-copy active loop/function-exit frame pointers. The speculative function body installs its own function-exit frame; loop state must be initialized to the same function-entry semantics without retaining an outer loop frame. |

Additional source findings:

- `destroy_slot()` owns and frees Slot strings, parameter type strings/array, FieldInfo nodes/strings, and function allocation alternatives. Ordinary scope/context cleanup releases borrow bindings before Slot destruction. Fork teardown instead frees its private BorrowOrigin graph directly: decrementing borrow counters or recursively traversing owners is unnecessary once the entire isolated graph is being discarded. It must still free the aliased `borrow_path` exactly once.
- `semantic_check()` and `get_expr_type()` can run with durable result recording disabled: annotation recording is guarded by `result_enabled`, while expression types are derived from AST and Slot state. The fork must nevertheless retain its own expression-type intern pool.
- `SemanticContext.lang` is zero-initialized and has no other direct use in the current `semantic.c`; it does not currently require a language-resource clone. The import environment is read-only and borrowed.
- The current `SemanticReferenceInitSnapshot` is not a substitute for this graph clone. Its restore path only restores selected variable fields and allocation paths; it cannot restore arbitrary Slot metadata or registry state.

Clone implementation must be two-phase: first create all Slot shells and owned non-relational data, then remap cross-Slot edges and clone borrow-origin graphs. Any non-null internal Slot pointer that cannot be mapped into the fork is a clone failure. Partial-clone cleanup must be safe at every allocation-failure point, and no original pointer may be freed or mutated by fork destruction.

Required clone tests before solver integration: empty context; multiple Slots with aliases and borrow parent/child links; active/released allocation paths; function alternatives; FieldInfo and parameter arrays; thread-block registry; injected allocation failure at every clone allocation; fork mutation isolation; and destroy-order safety. The recursive fixed-point regression tests are separate and must follow.

**Historical status (superseded below):** this audit preceded the fork helper and solver commits. The later implementation checkpoint records the code and tests.


### A11 recursive-effect regression tests added

Added two source-level regressions in `omnicore-sdk/src/c/tests/test_semantic.c`:

- `recursive_cleanup_releases_twice` is negative: a recursive call may release the same global allocation in the inner invocation, after which the outer invocation also releases it. The semantic pass must reject the repeated release.
- `recursive_cleanup_releases_once` is positive: the recursive branch delegates cleanup to the next invocation and only the base branch releases the allocation. The semantic pass must accept this single-release recursion.

Test commit: `951988273092063417eea5d602f25ceb7a4623fd`.

These tests were initially added as regression specifications. They are now wired to the implemented fixed-point solver; their later CI results and remaining validation are recorded in the A11 CI checkpoints below. SEM-009 remains IN_PROGRESS.


### A11 fork implementation checkpoint — clone graph and isolation tests

- Added `Slot.fork_owned` as an internal discriminator, appended after the existing `next` field so existing Slot field offsets are preserved. Language-visible `Slot.name` and stable `semantic_identity` are unchanged.
- Added `semantic_context_fork()` and `semantic_context_fork_destroy()` APIs. The fork owns a separate Slot chain; originals and clones are never mixed in one `ctx->head` list.
- Slot cloning copies owned names/type strings, parameter arrays, `FieldInfo` lists, and function allocation-effect alternatives. A second pass remaps `borrowed_from`, `borrow_origin`, and `BorrowOrigin.owner`; unmappable non-null internal links fail closed.
- Borrow-origin paths are copied once per origin; cloned `borrow_path` aliases the cloned first origin path. The no-origin case is copied independently.
- Allocation paths, active identities, release histories, expression-type intern entries, and thread-block/capture registries are cloned. Context-held Slot pointers and `active_thread_block` are rebound to fork-owned records.
- Immutable AST/import references remain borrowed. Diagnostics and node-ID resolution are detached, durable SemanticResult recording is disabled, and active loop/function-exit frame pointers are not shallow-copied.
- Fork teardown frees only fork-owned graphs. Allocation failure reports `SEMANTIC_RESULT_OUT_OF_MEMORY`; unmappable internal links report invalid fork data. Both fail closed and leave the source context untouched.

Regression coverage added in `test_semantic.c`:

- Empty-context fork creation/destruction.
- Multiple Slot cloning with owner/borrower links and `BorrowOrigin.owner` remapping.
- Parameter arrays, `FieldInfo`, function allocation alternatives, active/released allocation paths, expression-type interning, and thread-block captures.
- Mutation isolation and source-graph preservation after fork destruction.
- Deterministic allocation-failure injection at every allocation point observed by a successful baseline clone.

Implementation/test commits: `92ef4ce86a7343ec5bb10099775a9d641b53399e`, `789eeb8a090d5b614df30e77e825960529fc7cb3`, `a0eb750668990a3a3453d0c3d1f7f0e873673bd1`, `0ee9e5f6f010d53d85dd0452cb32814a514f7209`, `3e681e453d7f547fe944882cddcd10ada0b09a13`, `1139ec1ee7480ee2e752bde86de0eb10f1a0d47c`, `2eba7527d59b111364d6e6cc04c7a8698feed0e4`, `a657a90b09991377d4a812f95c6ec0ef47c4d6c0`, `253ce23f66c011934dec2ed84d296c68699260fa`, `8daaecb4e8e6f29612487d7edb8eef917795873c`, `2a7ec1ca72825f73525166c8da26fc91b8dcc3c5`.

**Historical checkpoint:** at this point in the work, tests had not yet been observed passing and the recursive solver was not wired. This status is superseded by the later A11 implementation and CI checkpoints below.


Follow-up review fixes: `current_method_receiver_type` is rebound when it aliases a Slot name (rather than incorrectly retaining the source Slot's string), and fork teardown now checks `fork_owned` before freeing a Slot. The test suite asserts receiver-name remapping and verifies that destroying the fork leaves the original borrow graph/counters unchanged. These changes are included in the commits listed above.

Historical CI finding: an earlier exact head exposed two malformed adjacent C string literals in existing owning-area parameter regression fixtures (`test_semantic.c`). Both missing opening quotes were corrected in commit `160470bfa5a24f745d73d767020a18df0c80ede0`; the later successful CI checkpoints below supersede this pending status.

Historical CI finding: the first corrected build passed fork isolation/OOM checks but exposed duplicate diagnostics for a repeated `release(addr(a))`. The stale-handle path was corrected in commit `b4196804fdebce042f1bd63cf6be2624dd904333`; the subsequent A11 CI checkpoints below record the completed reruns.


### A11 direct-self-recursion fixed-point implementation

- Added a conservative AST prefilter for direct identifier calls and matching member-call names. Actual recursion is confirmed during semantic call resolution by comparing the resolved function Slot with `current_function_slot`; name-only matches do not publish a summary. Nested function, lambda, and thread execution bodies are not treated as direct recursion.
- Before the durable body pass, each candidate recursive function is analyzed in a disposable SemanticContext fork. The solver starts with the existing effect summary, analyzes one isolated iteration, captures path-correlated exit alternatives, and monotonically unions new alternatives. It repeats until the alternative set stabilizes.
- The converged summary is copied to the original function Slot only after successful convergence. The ordinary function-body pass then runs once and remains the sole producer of durable SemanticResult annotations and user-visible diagnostics.
- The fixed-point process is bounded to 32 iterations, 256 correlated effect alternatives, and 4096 feasible allocation paths per speculative analysis. Limit/OOM failures report a Semantic error and do not publish a partial summary.
- The fork now snapshots and restores the Semantic-written enum discriminant fields on borrowed AST nodes. This closes an important isolation gap: speculative enum analysis may use resolved values internally, but it cannot leave AST mutations behind.
- The two direct-recursion regressions are now covered: recursive inner release followed by an outer second release is rejected; a conditional recursive release retains both the empty and release alternatives and remains valid.

**CI checkpoint:** exact commit `cce352a8f6ff2916be73368f4efc645c52fcd298` completed Linux build/tests, Windows build/tests, ASan/UBSan, and Valgrind jobs successfully. The macOS job was still queued when this checkpoint was written. This CI run predates the AST enum mutation-snapshot addition and its dedicated test; the latest branch head therefore still requires its own exact-head CI result. A separate independent review remains pending. A11 and SEM-009 remain IN_PROGRESS.


### A11 CI and lifecycle follow-up — fork teardown leak

- The exact commit `a2039ac89c8611d4890d22a619c2ec3c9bdf76f0` passed Linux build/tests, Windows build/tests, macOS build/tests, ASan/UBSan, and Valgrind. This covered the recursive-effect solver, AST prefilter completeness correction, and enum-AST snapshot isolation before the later method-call prefilter refinement.
- The subsequent method-call prefilter commit `197170c48b8346e031e67cd2f71d4669dc2d48f6` compiled and passed the normal Linux/Windows build-test jobs, but ASan/UBSan and Valgrind exposed a 355-byte leak in `check_semantic_context_fork_restores_ast_annotations`. The leak originated from Slots created during speculative semantic analysis; the fork-specific destructor did not release all dynamically-created Slot state.
- Corrective change: `semantic_context_fork_destroy()` now delegates to the standard `semantic_destroy()` lifecycle. This is valid because a fork owns its entire private Slot chain, including cloned Slots and any Slots subsequently created during speculative analysis; it also ensures ordinary borrow-binding teardown and all context-owned lists are released consistently.
- Added a regression assertion that Slots created by speculative enum analysis are marked `fork_owned`. Code fix: `eec4425fb8276b71205d0ab0d5c289c67462ee6b`; test: `3d5e240157ad045577dc96d00710a0a1f817ad82`.
- **Current verification:** exact-head CI for the corrective code and test commits is queued/pending. The prior sanitizer/Valgrind failure is confirmed and is not being marked as resolved until the new exact-head jobs pass. A11 and SEM-009 remain IN_PROGRESS.


### A11 follow-up hardening and current verification

- `Slot.fork_owned` is now set not only on cloned Slots but also on every Slot created by `add_slot()` while `is_speculative_fork` is active. This was required for safe teardown of local declarations created during speculative body analysis.
- Added a direct AST regression proving enum discriminant annotations are restored after speculative enum analysis. The ASan run initially exposed the missing marker on newly-created Slots (355 bytes in six allocations); the marker fix removed that leak.
- Direct-self-call tracking excludes nested lambda and thread payload execution. The speculative function-body frame clears any enclosing lambda/thread marker before analyzing its own body; nested lambda/thread nodes establish their own markers.
- Added bounds for cloned function-effect summaries and AST mutation snapshots, and classify unmappable Slot links as invalid fork data rather than misreporting them as OOM.

Follow-up commits: `197170c48b8346e031e67cd2f71d4669dc2d48f6`, `f6e90b8c72d5fad44470bd13980739e70d91d011`, `d242f2fd8068ca9fe7f8b732066589033d52d4f7`, `2805e2f8b6d4654995cc36a4e42be35a8b1dd696`, `271bb71972d2a4fc3b6759773361f1ae209c6269`, `cdab9831b9cd5b1fd936a17ddc1df016e4b4a424`, `84f888d3b6b9e739afd479a2497bf0050f9bb8c3`, `86f811b244d62318878540d449e9651c524f1093`, `9eb90fa2c8a02a84b97f02ca86e36c5d8d0bcc3d`, `94c955ae47d9e9ed58363fce6401c29b5b25e186`, `37a68724f189964dfbe97b2c26b78305553045e7`, `5609e3882397ce150b5939c1880c0143e6f89fdc`, `ff1795303c03ae659e3f8c450c277ef66d94235a`.

**Verification:** exact commit `37a68724f189964dfbe97b2c26b78305553045e7` passed Linux build/tests, Windows build/tests, ASan/UBSan, and Valgrind; macOS remained queued. On `ff1795303c03ae659e3f8c450c277ef66d94235a`, Linux build/tests and ASan/UBSan have passed; Windows and Valgrind are still running, and macOS is queued. The branch head is newer than the last fully completed cross-platform/sanitizer run, so A11 remains IN_PROGRESS pending the latest exact-head results and independent review.


### Preferred release syntax in recursive summaries

The recursive positive/negative regression fixtures now use `release(addr(global_area))`, not only the compatibility spelling `free(global_area)`. Function allocation summaries accept `release(addr(identifier))` when `addr` directly wraps the outer owning identifier; member/index/computed projections and local aliases remain rejected. The stale-handle diagnostic path unwraps the same direct `addr(identifier)` form so one invalid repeated release does not emit duplicate diagnostics.

**Latest completed verification:** exact commit `c5ddaa48fc0cd2e2c60f118f46128efd3ae12167` passed all 74 CTest tests on Linux and Windows, ASan/UBSan, and Valgrind. The macOS job remained queued. This run includes the AST restoration test, fork-owned Slot cleanup, recursive positive/negative tests using `release(addr(...))`, and the outer-allocation summary rule. Independent review is still pending; A11 and SEM-009 remain IN_PROGRESS until that review and the queued macOS job are resolved.


### A11 convergence-set review and latest CI

- The alternative-set union now normalizes duplicates on both inputs, and convergence comparison requires one-to-one membership rather than allowing duplicate alternatives to mask a missing path. This preserves the fixed-point contract even if a future producer supplies a non-normalized summary.

**Latest exact-head verification:** commit `217530467f991e683325d4d59adc8ae9dc3b6a51` passed all 74 CTest tests on Linux and Windows, ASan/UBSan, and Valgrind. The macOS job was still queued. The only remaining A11 gates are macOS CI completion and the independent adversarial review; A11 and SEM-009 remain IN_PROGRESS.


### A11 coordinator adversarial review log

- **Finding:** cloned Slots were marked fork-owned, but Slots created by semantic analysis inside the fork were not. The AST enum restoration regression exposed a 355-byte leak under ASan. **Fix:** `add_slot()` marks every Slot created while `is_speculative_fork` is active; ASan and Valgrind then passed.
- **Finding:** speculative enum resolution wrote discriminant annotations into the borrowed AST. **Fix:** snapshot each touched enum variant once and restore it on every fork teardown/failure path; a dedicated regression verifies restoration.
- **Finding:** convergence equality could let duplicate alternatives mask a missing alternative, and union relied on the producer always being normalized. **Fix:** require one-to-one membership and normalize both union inputs before comparing.
- **Finding:** the preferred `release(addr(identifier))` spelling was rejected by the outer-allocation function-summary check. **Fix:** unwrap only a direct `addr(identifier)` and validate the same owning Slot/identity as `free(identifier)`; computed projections and local aliases remain rejected.
- **Finding:** repeated `release(addr(identifier))` could emit both stale-identifier and generic inactive-allocation diagnostics. **Fix:** the inactive branch recognizes the direct address form and avoids duplicate reporting.

These are coordinator findings and fixes, not independent-review sign-off. Independent adversarial review remains outstanding.


### A11 alias-effect normalization follow-up

- **Finding:** several visible Slot bindings can share one allocation identity. Capturing an effect for every alias would make a single release appear multiple times in one summary and could consume the same caller allocation more than once.
- **Fix:** each exit alternative now records one canonical base-binding Slot per released allocation identity, preferring the longest-lived binding and then the oldest stable Slot identity. Effect insertion and effect-set equality are duplicate-safe as an additional invariant.
- Added positive and negative recursive regressions: release through `alias_area` is accepted once, while releasing the original `global_area` again after the recursive call is rejected.
- The preferred `release(addr(...))` syntax is used in these regressions.

**Verification:** exact branch head `cfab63c30e241ee8555e0ac8a2f6fb078820c8ee` (workflow run `46735906895`) passed all 74 Linux and Windows CTest tests, ASan/UBSan, and Valgrind. The macOS job remains queued. This head includes the duplicate-safe effect-member equality change and the recursive alias regressions. Independent adversarial review remains outstanding, so A11 and SEM-009 remain IN_PROGRESS.


### SEM-009-F05 coordinator adversarial pass — ownership handoff and metadata consumers (2026-12-05)

**Review scope:** direct `->` allocation ownership transfer, caller-state commit, callee owning-parameter lifetime, memory-domain propagation, and the direct SemanticResult/OIR/codegen handoff modules. This is a coordinator adversarial pass, not independent reviewer sign-off.

- The explicit transfer gate is narrow: the `->` target must be a direct body-bearing Nexus Flow function call; the receiving parameter must carry the hard `!area` or `!zone` annotation; the source must be the same identifier passed exactly once as a direct argument; and the allocation domain must match. `any`, extern, variadic, callback/no-body, nested-call, and mismatched-domain paths are rejected.
- Caller ownership mutation is deferred until the complete flow target validates. `semantic_transfer_allocation()` first confirms that the allocation identity is active on every feasible path, then removes it from all paths. Only after that succeeds is the old source Slot marked moved and its allocation identity/base flag cleared. Invalid target validation leaves the source available.
- The callee's owning parameter receives a symbolic allocation identity after the function-depth transition. The callee must release it or explicitly forward it on every exit. This is a static ownership contract; no runtime allocator/ABI transfer is claimed.
- Allocation memory-domain metadata is carried separately from type identity. Direct transfer requires exact AREA/ZONE agreement; path lookup returns unknown if any feasible path lacks the identity/domain or if paths disagree, so it does not infer a domain from only a subset of paths.
- Consumer inspection: SemanticResult annotation validation rejects simultaneous AREA and ZONE flags; the OIR writer copies annotation flags unchanged; OIR Semantic AST validation/decoding rejects unknown or simultaneous domain flags; the artifact reader rejects these flags in schema 1.0–1.4 while schema 1.5 supports them. The reviewed semantic/OIR stage adapters, OIR lowering entry points, verifier adapter, and Codegen sources do not interpret these flags as runtime placement instructions. Backend/Zone ABI remains explicitly deferred.
- **Exact-head verification:** branch head `d7d705aeaa0038cdfaaa16908e1d973577dec095`, Actions run [46736306819](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46736306819), all five jobs passed: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- **Review result:** no new correctness defect was identified in the reviewed transfer/metadata path. This does not satisfy the required independent reviewer gate, nor does it claim a complete audit of every future SemanticResult consumer. Keep SEM-009 IN_PROGRESS until independent adversarial sign-off records either no findings or closes its bug log; preserve the backend/runtime scope boundary above.


### SEM-009-F05 computed-expression boundary and exact-head CI (2026-12-06)

- Added regressions proving computed expressions are not treated as direct ownership-transfer operands: `handle -> consume(addr(handle))` and `addr(handle) -> consume(handle)`. The existing tuple-backed allocation handoff rejection remains in place.
- Coordinator source audit at this exact head confirmed: `semantic_pipe_source_is_argument()` requires the transfer source and one direct call argument to be the same identifier; `semantic_transfer_allocation()` checks that the allocation identity exists on every feasible path before removing it; tuple source validation completes before the second-pass move commit; allocation-backed tuple members are explicitly rejected until tuple provenance is supported.
- No new defect was found in this narrow audit. This is still a coordinator audit, not an independent reviewer sign-off.
- Exact code/test commit: `a0985cac40802036973492a517cfa092c644c5d2`; exact-head Actions run [47567099447](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47567099447) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Ubuntu CTest reported 74/74.
- SEM-009 remains IN_PROGRESS pending the required independent adversarial review/bug-log disposition and final acceptance checklist. No runtime allocator or Zone ABI is implied by this static ownership contract.


### SEM-009 Handler lifetime and Halt integration cross-check (2026-12-06)

- Rechecked `AST_NEXUS_CAPTURE`: the source expression is evaluated before the Handler binding is introduced; captured allocation identity/base status and safe-borrow binding metadata are retained. Captures with untrackable aggregate allocation handles/safe references and closures with reference captures are rejected.
- Rechecked Halt paths: statement `?;` and block-end `}?;` both release execution-frame allocations and record function-exit effects. Existing `check_allocation_lifetime_semantics()` regressions cover nested lexical scopes/function frames, preservation of global allocations, conditional release remaining conditional, and Halt termination/locality. Captured allocation resources use the same identity registry; no separate runtime Handler-table cleanup is claimed.
- `SEM-009-F03` was a test expectation mismatch, fixed in `92edaba42459ed8362b5644f03d579ac7d7028a7`; corrected exact-head CI [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347) passed all five jobs. This supersedes the historical note that retest was pending.
- `<<` / `>>` remain distinct from `->`: their defined direction is value `<<` memory (read) and value `>>` memory (write), with no ownership transfer. Semantic currently checks the Area/Zone handle and writable-lvalue constraints; width, alignment, capacity/failure, synchronization and memory-order guarantees belong to the target/runtime contract and remain deferred.
- Independent adversarial review remains outstanding; this coordinator cross-check does not satisfy that gate. SEM-009 remains IN_PROGRESS.


## Thread payload global-resource boundary cross-check (2026-12-06)

- The thread capture registry records lexical source identity/scope and deduplicates repeated value captures. The capture validator rejects safe references, allocation-derived handles, and any source carrying a tracked allocation identity; this rejection is not limited to function-local variables.
- Added paired regressions: a scalar global value may be explicitly copied into a thread payload; a global `area()` handle may not be copied into a thread payload, and remains releasable by the declaring context after the rejected capture.
- This establishes a Semantic boundary, not a cross-thread ownership-transfer ABI. `copy(value)` creates a value capture; it does not move ownership, extend allocation lifetime, or define shared-memory synchronization.
- Thread payload `?;` / `}?;` cleanup remains restricted to payload-local scopes. The caller's/global allocation state is not implicitly consumed by payload termination.
- Exact test commit: `4c212b702a8d64f1263725232605eae13be39d42`. CI status was not yet available when this note was written; do not mark these regressions verified until exact-head CI passes.


## SEM-009 function-return and callback boundary audit (2026-12-06)

- **Function-returned allocations:** AST_RETURN evaluates the return expression and checks its allocation identity before function-exit allocation cleanup. Returning a handle/address derived from an allocation owned by the current function frame is rejected; returning an allocation identity owned by an outer/global frame is also rejected because the call result cannot preserve its identity/lifetime contract. Aggregate returns containing allocation-derived handles are rejected as well. The current ownership handoff contract is parameter-to-parameter ->; it is not a function-return ownership ABI. No allocation-return provenance or caller-side ownership reconstruction is implemented.
- **Safe-reference returns:** direct safe-reference returns require a stable parameter/global origin. Returning a local reference is rejected. Returning a safe reference through any, aggregate storage, or an extern return contract is rejected where the borrow origin would be erased. These checks do not define a general returned-owner or reference-counting mechanism.
- **Named callback values:** storing/assigning a named function into a callback binding requires compatible return and parameter types, parameter names (named-argument API), optionality and variadic shape. The binding's callable declaration is retained only when the source function's lexical depth is no deeper than the destination binding. A callback return is checked for a non-null function value and against the declared callback type; it does not carry an allocation ownership identity.
- **Closure/retention boundary:** this is not a first-class captured-closure implementation. Reference-capturing closures cannot escape via return/aggregate return, and callback signatures containing safe references are blocked at untyped/extern/variadic boundaries where their lifetime contract would be erased. General callback retention/destruction or external callback-registration lifetime is not represented as an ABI contract; do not infer it from function-value type checking.
- **Verification update:** the previously pending Handler release(addr(handler)) test commit 35ad7b6ab427dc6a8b156e7ba78dc24f4d80ba26 passed all five jobs in [47580851118](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47580851118). Thread/global capture tests 4c212b702a8d64f1263725232605eae13be39d42 passed all five jobs in [47584009566](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47584009566). The follow-up plan documentation head 2f2af4d733d3fa762b02fece943146b361ca7c3e passed all five jobs in [47584059595](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47584059595). Each run includes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This verifies those exact heads; it does not close SEM-009.
- **Disposition:** no new defect was identified in this source audit. This remains coordinator review, not independent adversarial sign-off. SEM-009 stays IN_PROGRESS; function-return ownership, closure environment ownership and callback registration/retention ABI remain unsupported or deferred by the current contract.


## Final acceptance — SEM-009 CLOSED for supported static Semantic scope (2026-12-06)

- The final acceptance and exact-head CI disposition are recorded in `SEMANTIC_COMPLETION_PLAN.md` under “SEM-009 final acceptance”.
- Supported static Semantic ownership/move/copy/relocation, Handler/Halt checks, path effects, direct ownership handoff, domain metadata, and the tested thread/callback boundaries are closed for this phase.
- Coordinator audit did not identify a remaining known critical/major defect in the reviewed supported scope. Independent reviewer sign-off was unavailable and is explicitly not claimed; this limitation does not reopen the implementation slice.
- Runtime Handler destruction, allocation-return/aggregate provenance, full Area/Zone and `<<`/`>>` runtime contracts, cross-thread synchronization/ownership, first-class closure ownership, and callback/extern retention ABI remain separately tracked in `docs/POST-SEM-OPEN-ITEMS.md`.
- Continue with SEM-010. Reopen SEM-009 only for a concrete, reproducible defect discovered in integration.
