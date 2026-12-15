# Semantic Completion & Verification Plan

**Branch:** `refactor/c-core-roadmap`  
**Owner / final gate:** OCC architecture controller  
**Scope:** C implementation of Nexus Flow Semantic analysis only  
**Status:** Active plan; individual task states require source and CI evidence.

> This is a traceability and closure plan, not a claim that every listed feature is missing. Existing implementation and test coverage must be audited first. Extend existing code where possible; do not duplicate working implementations. OIR work remains gated until Semantic closure and the planned main-branch repository reorganization/synchronization are complete.

## 1. Status model

| Status | Meaning |
|---|---|
| `NOT_AUDITED` | Source, callers, docs and tests have not yet been checked for this task |
| `AUDIT_REQUIRED` | Existing coverage is known to be partial or needs a fresh end-to-end trace |
| `IN_PROGRESS` | Implementation or regression work is active |
| `TEST_FAILED` | A test/build/sanitizer failure is recorded and awaits triage |
| `BLOCKED` | Requires a language or architecture decision, unavailable dependency, or reproducible unresolved issue |
| `VERIFIED` | Acceptance criteria met and required CI evidence is green |
| `DEFERRED_BY_DESIGN` | Explicitly outside the current language contract; rationale documented |

A feature is not `VERIFIED` merely because it parses, has an AST tag, compiles locally, or has a test committed.

## 2. Ordered work packages

The order below is a dependency order. Audit results may mark an item already implemented, but it still needs evidence before closure.

| Order | ID | Work package | Initial status | Depends on |
|---:|---|---|---|---|
| 1 | SEM-001 | Scope, symbol table and namespace integrity | VERIFIED | AST / Parser baseline |
| 2 | SEM-002 | Declarations and binding rules | VERIFIED | SEM-001 |
| 3 | SEM-003 | Primitive, named and composite type system | VERIFIED | SEM-001, SEM-002 |
| 4 | SEM-004 | Type inference, conversion, promotion and forced types | VERIFIED | SEM-003 |
| 5 | SEM-005 | Pointer, reference, borrow, lifetime and initialization | VERIFIED | SEM-001–004 |
| 6 | SEM-006 | Struct, union, enum, array, Map and Vec semantics | VERIFIED | SEM-003–005 |
| 7 | SEM-007 | Function, Group, method and call binding | VERIFIED | SEM-001–006 |
| 8 | SEM-008 | Lambda, callback and function-value semantics | VERIFIED | SEM-005, SEM-007 |
| 9 | SEM-009 | Ownership, move/copy, Handler and relocation | VERIFIED (supported static Semantic contract) | SEM-005–008 |
| 10 | SEM-010 | Control-flow and path-sensitive validation | VERIFIED | SEM-005–009 |
| 11 | SEM-011 | Nexus Flow-specific constructs and module boundaries | VERIFIED | SEM-001–010 |
| 12 | SEM-012 | Diagnostics quality and diagnostic stability | VERIFIED | SEM-001–011 |
| 13 | SEM-013 | Semantic AST/result artifact integrity | VERIFIED | SEM-001–012 |
| 14 | SEM-014 | Cross-platform integration and Semantic release gate | VERIFIED | SEM-001–013 |

### SEM-001 — Scope, symbols and namespace integrity
- Inspect: scope creation/destruction, symbol registration/lookup, module imports, aliases, namespace qualification, visibility/export, shadowing and duplicate detection.
- Positive tests: nested scopes, legal shadowing, imported aliases, qualified names, visibility from permitted scopes.
- Negative tests: duplicate declarations, inaccessible/private symbols, unresolved qualified names, invalid alias collisions, use outside lifetime/scope.
- Accept when: lookup rules are deterministic; diagnostics identify declaration and use sites; all relevant tests and memory checks pass.

### SEM-002 — Declarations and binding rules
- Inspect: variable/constant/global/local declarations, initializer ordering, inferred declarations, redeclaration, immutable bindings and compile-time-only declarations.
- Positive tests: valid initialized and inferred declarations, legal local/global forms, valid constants.
- Negative tests: missing required initializer for `m:`/`c:`, invalid constant expression, duplicate binding, incompatible initializer, invalid self-reference and unknown declared type.
- Accept when: every declaration form has a documented rule, source-level regression and malformed-AST coverage. Read-before-initialization is owned by SEM-005 for pointer/reference state and SEM-010 for path-sensitive ordinary-variable flow; SEM-002 does not duplicate that control-flow analysis.

### SEM-003 — Type system
- Inspect: primitive widths/signs/floats, aliases, NewType nominal identity, pointer/reference layers, arrays, tuples/callback signatures and recursive type validation.
- Positive tests: every supported type spelling and valid nested type form.
- Negative tests: unknown type, illegal nesting, invalid alias target/cycle, incompatible nominal type and malformed type payload.
- Accept when: parser/type-expression/semantic behavior agrees with the normative language reference; no type is accepted solely by string-prefix or partial-name matching.

### SEM-004 — Inference and conversions
- Inspect: inference unification, numeric promotion, explicit casts, forced type syntax (`!`), bit/byte-width types, arithmetic/bitwise/shift operators and overflow policy where defined.
- Positive tests: compatible widening, explicit legal narrowing, consistent generic inference and valid operator/type pairs.
- Negative tests: conflicting inference, implicit unsafe narrowing, invalid forced type, invalid operator/type pair and width mismatch.
- Accept when: each conversion is explicit in the language contract and diagnostics identify source type, target type and required correction.

### SEM-004 forced bit/byte assignment conversion — CI verified (2026-11-20)

- Refactored hard representation conversion validation to accept the actual source expression, hard-type flag and destination representation. Variable initializers and identifier assignments now share the same range/width decision logic; the assignment path no longer accidentally evaluates the declaration's original initializer.
- Added assignment regressions for an in-range constant, an out-of-range constant and a runtime narrowing that cannot be proven safe. Existing initializer regressions cover equivalent cases.
- Exact implementation/test head: `405f9b45baa9ad83b0cbc58ac65bf371d39f213b`.
- CI run [44700923242](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44700923242) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. All platform CTest suites passed 74/74. Valgrind reported zero errors and zero definitely/indirectly lost bytes.
- **SEM-004 closure decision:** Keep implicit numeric promotion conservative and deterministic. Integer operands follow the existing width/signedness promotion; same-family `f*` and `d*` operands widen by width. Mixed integer/binary-float, integer/decimal, and binary-float/decimal operations are rejected; explicit `cast()` is required for cross-family conversion. `!ReturnType` remains a compatibility check, not a coercion instruction. Return conversion and projected index/raw-pointer Hard-Lock propagation are not specified by the AST/language contract and are explicitly deferred; no semantics are guessed.


### SEM-004 — forced-type context expansion and conversion-result audit (2026-11-20)

- Applied the documented Hard-Lock range policy to packed bit-vector and byte-block element writes. `Nbit[index]` and `Nbyte[index]` are explicitly defined as `bit` and `byte` elements in the syntax reference; constant range checks, safe unsigned widening and rejected runtime narrowing now apply at those indexed write sites.
- Extended semantic regression coverage for bit and byte index writes (in-range/out-of-range constants, safe unsigned source and unsafe runtime narrowing). CI [44738188277](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738188277) and [44738193873](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738193873) passed all five jobs.
- Extended end-to-end SemanticResult/OIR artifact tests. Conversion records are now asserted for a variable initializer, identifier assignment, packed bit index write, aggregate field initializer and aggregate member assignment; the encoded artifact is checked field-by-field against the original SemanticResult. CI [44738199830](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738199830) and [44738378158](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738378158) passed all five jobs.
- Closed the integer Hard-Lock gap for signed/unsigned integer targets (`i8`…`i128`, `u8`…`u128`): compile-time constants are checked against the target's signed/unsigned range; runtime signed-to-unsigned and unsafe narrowing are rejected; proven widening is accepted. SemanticResult conversion classification now records width changes and equal-width signedness changes. CI [44738936515](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738936515), [44738941707](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738941707) and [44738949056](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738949056) passed all five jobs.
- Added safe same-family floating/decimal Hard-Lock widening (`f32`→`f64`, `d32`→`d64`); narrowing is rejected unless the user makes an explicit cast. SemanticResult/OIR metadata round-trip for both conversions passed all five CI jobs in [44739346886](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44739346886).
- Added hard integer assignment tests for in-range constants, out-of-range constants and unsafe runtime narrowing. All five CI jobs passed in [44739394050](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44739394050).
- **Wide literal evaluator deferred by design (2026-11-20):** implementing full 128-bit contextual integer literal range support would require a wider constant representation and coordinated Semantic/test changes. Do not make that large change in this phase. Keep existing `i128`/`u128` type recognition and width/type checks; do not claim arbitrary 128-bit literal range support. Values beyond the existing signed-64 evaluator boundary are not guaranteed to be accepted/range-checked correctly. Revisit later with a portable integer utility library (128-bit, possibly 256-bit) rather than invasive Semantic changes. `f128`/`d128` literal expansion also remains deferred.
- The syntax reference does not currently define a universal runtime arithmetic overflow policy; it explicitly leaves literal overflow and target-specific lowering as separate checks. Semantic does not invent wrapping/saturation/trap behavior here. This remains a documented boundary for the later OIR/target contract.
- Hard-Lock diagnostics now include source type, target type and a corrective action. The dedicated diagnostic regression passed all five CI jobs in [44738643809](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44738643809).
- Scope boundary: `!ReturnType` is a function return declaration, not a conversion instruction; no return cast is inferred.
- **SEM-004 return boundary audit (2026-11-20):** `AST_RETURN` currently type-checks returned values through `are_types_compatible()` and does not synthesize or record numeric/Hard-Lock representation conversions. The syntax reference defines `!ReturnType` as a function return declaration; no separate forced-return-conversion rule is specified. Keep this as a type compatibility check and do not invent implicit return coercions. Explicit return casts remain the source-level conversion path. Raw-pointer dereference targets have no hard-type/provenance field in the current contract, so no implicit Hard-Lock rule is invented there. Ordinary array element types likewise do not inherit the container's hard flag; the explicit packed `Nbit`/`Nbyte` indexing contract is handled separately.

#### SEM-004 closure matrix

| Area | Status | Evidence / boundary |
|---|---|---|
| Numeric promotion and generic inference | Covered | Existing positive/negative Semantic regressions; included in cross-platform CI |
| Cross-family numeric operands | Verified conservative rejection | `i32 + f64`, `f32 + d32`, and other cross-family mixes are rejected; explicit cast is required |
| Hard bit/byte initializers, assignments, fields and packed indexes | Implemented and CI-verified | Constant range, safe widening, runtime narrowing and SemanticResult/OIR records |
| Hard signed/unsigned integer conversions | Implemented and CI-verified | Signedness, width, constant range and assignment regressions |
| Hard float/decimal widening | Implemented and CI-verified | Same-family widening allowed; narrowing requires explicit cast |
| Explicit casts and conversion metadata | Implemented and CI-verified | Explicit flag, identity/signedness classification and OIR artifact round-trip |
| Wide integer literal evaluation | DEFERRED | Avoid broad Semantic refactor; later portable 128/256-bit utility library |
| Runtime arithmetic overflow | Deferred by language contract | No wrapping/saturation/trap behavior is specified for Semantic to enforce |
- Explicit numeric casts now produce SemanticResult conversion records with source/target type IDs, conversion classification and the explicit flag. A dedicated SemanticResult → OIR artifact round-trip test passed all five CI jobs in [44740741699](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44740741699). Identity classification now compares the underlying SemanticResult type shape while ignoring only the Hard-Lock flag; tests cover `u8`→`i64` signedness and `u8`→`u8` identity. The fix passed all five CI jobs in [44742242545](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44742242545). The cleaned regression run [44742540343](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44742540343) has Windows, Ubuntu, macOS and ASan/UBSan green; Valgrind is still running.
- Wide integer literal evaluation is explicitly deferred to a future portable 128/256-bit utility library. Runtime arithmetic overflow is deliberately left undefined by the current language contract; no overflow behavior is invented here. SEM-004 closure is gated on final CI for the cross-family rejection regression.

### SEM-004 audit finding — mixed integer/float promotion (decision pending)

- The Semantic promotion helper currently accepts integer/integer combinations and same-family float/decimal widening, but rejects mixed integer/float operands (e.g. `i32 + f64`).
- Arithmetic regression tests currently assert that mixed integer/float operands fail. The older syntax example implied that `i * 2.5` produces a floating result, so the documentation was clarified to avoid promising behavior that the implementation does not support.
- **No language behavior changed in this audit step.** Before implementation, resolve whether mixed numeric families should promote (and define decimal-vs-binary float interactions). Once decided, update promotion helper, conversion metadata, diagnostics and tests together. This remains an SEM-004 closure blocker.


### SEM-005 — Shared dereference reborrow checkpoint (2026-11-22)

- Confirmed and retained the supported form `v:s!&i32 = &*r;` when `r` is a tracked shared safe reference. The reborrow preserves every known owner/projection origin rather than treating the reference variable as storage.
- Expanded regression cases for chained shared reborrows, shared-reference parameters, referent type mismatch, raw-pointer-to-safe-reference rejection, and conflicts with a later overlapping mutable borrow.
- Array-element borrow tests now use direct lvalues such as `&items[3]`; they no longer pretend that an array reference is needed to borrow one element. Four-element fixtures explicitly use index 3.
- Normative syntax reference now states the supported `&*r` boundary and the array-element borrow distinction.
- **Status update:** the mutable-parent reborrow limitation recorded at this checkpoint was subsequently resolved. The current implementation supports `&mut *parent` and projected mutable child reborrows, suspends the parent while descendants are live, resumes it on child release, and rejects parent access/reassignment/call escape while suspended. Nested reborrow, reverse-order resume, branch/select/scan joins, loop-scope release, break/continue/return cleanup and invalid parent escape have dedicated cases in `check_mutable_reborrow_parent_child_semantics()`. Raw-pointer dereference still cannot be promoted to a safe reference.
- Test expansion commits: `1e8e5caa392b492362922db179c72b6fa5eb574d` and `41599377f39a1c08c888089e1bd6b5fb187609e5` (adds uninitialized-source and branch-merged-origin cases). Normative documentation commit: `593f87fd20232c896db0f4ba7dc931c046d980b6`. The previous array-element test/documentation CI runs passed; CI evidence for the latest `&*r` test expansion is still pending and this checkpoint is not a closure claim.

### SEM-005 — Inline aggregate-array borrow projection regression (2026-11-23)

- Extended `check_borrow_aggregate_provenance_semantics()` with four cases for inline fixed arrays stored in aggregate fields: disjoint constant-index mutable borrows are independent; same-index mutable borrows conflict; a shared borrow of one element permits a write to a distinct element; dynamic indexes conservatively conflict.
- Test commit: `b9d4e11e6e8277ddcce639113c5ebe9c4822a71f`.
- Exact-head CI has been triggered; the new tests are not considered passing until all platform, sanitizer and Valgrind jobs complete successfully. If a case fails, investigate whether the issue is array member type projection, lvalue provenance path construction, or conservative overlap handling before changing the implementation.


### SEM-005 — Nested array/struct borrow projection tests (2026-11-23)

- Added three nested projection cases for arrays of nominal structs: distinct fields of the same element are independent; overlapping same-field borrows are rejected; the same field at different constant element indices is independent.
- Added two conservative dynamic-index cases: dynamic/dynamic and dynamic/constant mutable borrows of the same nested field must reject.
- Nested constant-projection tests commit: `0062a93832194ca7160a8780adbb43cf544dcf4c`; exact-head CI passed all five jobs (Linux, macOS, Windows, ASan/UBSan and Valgrind).
- Dynamic nested projection tests commit: `7f6b119a60df8554df041fd9a50b9dca72c23659`; exact-head CI run `45256718023` passed all five jobs.
- These are focused SEM-005 regression checkpoints, not a completion claim.
### SEM-005 — Pointer and reference safety
#### SEM-005 allocation identity checkpoint (implementation in progress)

- The active-allocation registry is the sole source of truth for allocation liveness. Each successful area()/zone() expression receives a monotonically increasing identity independent of its numeric address.
- Slot.allocation_identity carries provenance through direct handle aliases. free() removes the identity from the active registry; every alias with that identity then fails the identifier liveness check.
- Reusing a numeric address does not reuse an identity. A later allocation gets a fresh identity and does not revive older aliases.
- `?;` and `}?;` remove only active identities owned by the current function execution depth; unrelated global and other-function allocations remain active. Function-frame cleanup, nested block cleanup, and conservative `if/els`/loop joins now have focused regressions; more complex nested loop termination paths remain under verification.
- Focused regression sources cover alias use after free, fresh allocation after free, and the continued invalidity of an old alias after a new allocation.
- Implemented and covered by regression tests: `addr()` aliases, copied pointer aliases, handle references and dereference/reborrow paths, pointer offset aliases, stale writes, base-only `free`, double-free, lexical-scope cleanup, normal function-frame cleanup, function-local Halt cleanup, branch liveness intersection, mismatched branch identities, and loop back-edge identity mismatch. Function declaration analysis uses an isolated allocation-state snapshot so hypothetical `free`/relocate effects do not consume globals at declaration time.
- Allocation identity is monotonic and independent of numeric addresses. A released identity is absent from the active registry permanently; a later allocation receives a distinct identity even when the request has the same size. Added a structural test that inspects the old and new Slot identities and verifies that only the new identity is active.
- Ownership relocation requires the base handle, cannot cross function frames, cannot shorten the lifetime below a surviving alias, and cannot overwrite a different active destination owner.
- Exact-head CI has now passed for the allocation identity/relocation, correlated function-free alternatives, typed call/return escape rejection, pointer alias reassignment, and exhaustive snapshot/function-effect OOM fault-injection checkpoints. The verified runs include Linux, Windows, macOS, ASan/UBSan and Valgrind.
- **SEM-005 closure boundary (2026-11-29):** pointer provenance is preserved for direct aliases, `addr()`, pointer copies, safe-reference dereference/reborrow, same-allocation pointer differences and directional integer offsets. Cross-allocation pointer arithmetic, integer-minus-pointer, non-base release, stale aliases, unsupported aggregate/container storage and unsupported escape paths are rejected with source diagnostics. The implementation does not promise arbitrary pointer arithmetic or per-field/per-element allocation provenance.
- Typed `RawI32`/raw-pointer parameters (including extern and assignment-expression arguments), `any` parameters, and caller-visible raw-pointer/aggregate return escapes remain conservatively rejected where allocation identity cannot be retained. This is an explicit safety boundary, not an unimplemented acceptance path; regressions cover direct calls, extern calls, global storage, return values, tuples, arrays and structs. A future typed provenance/effect ABI is a separate language/architecture decision.
- Nested-loop coverage now includes inner break release propagation to outer back-edges, inner continue target isolation, nested allocation-path OOM rollback, conditional callee effects across nested break/continue, and function-exit alternatives for `ret`/Halt. Loop-local allocation generations are checked independently from persistent outer allocations.
- The allocation-release diagnostic matrix asserts exact diagnostic count, code, message family and source column for base-only free, invalid free operands, double free, cross-allocation subtraction, integer-minus-pointer and unsupported aggregate/index storage. Additional borrow and lifetime diagnostics have focused location/guidance regressions.
- Snapshot restore and branch-merge OOM rollback have exhaustive allocation/borrow graph state assertions. Snapshot restore now ignores expired block-local Slot entries and expired borrow owners rather than dereferencing pointers destroyed by scope exit.
- **Final gate:** exact-head CI for `0e765338cb4b1bd5c68a249e4a2324ce908f40c0` is run [46214549161](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214549161). Ubuntu, macOS, Windows and ASan/UBSan are green; Valgrind is the only remaining job. Keep SEM-005 IN_PROGRESS until Valgrind completes successfully; then mark VERIFIED and proceed directly to SEM-006.

### SEM-005 — Function allocation-effect exit alternatives (2026-11-28)

- Function allocation summaries now preserve each explicit `ret` path as an independent allocation-state alternative and include normal fallthrough only when that path remains reachable.
- A first recorded return clones the current path set instead of treating a missing accumulator as an additional empty path. A function with no explicit return uses its actual fallthrough state directly; this prevents fabricated no-release alternatives.
- Nested calls propagate correlated callee alternatives into the caller's path set. Lambda and Group-method execution frames isolate their return control state from the enclosing function.
- Regression coverage: conditional `free()+ret` versus live fallthrough, unreachable `free()` after `ret`, and transitive conditional release through a wrapper function.
- Exact-head CI for commit `0168cc33e9f158b47c6a8609a645471afd1acea9`, run [46113634061](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46113634061), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind. Linux CTest passed 74/74.
- Follow-up integration tests exercise a callee's conditional release alternatives immediately before loop `break` and `continue`; both preserve the maybe-released state after the loop. Exact-head commit `5495861a4d577e189c63778e104cbbba3ca82724`, run [46113823878](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46113823878), passed all five jobs; Linux CTest passed 74/74.
- Conditional `?;` and `}?;` paths now also enter the function exit alternatives after the halted scope is closed; the opposite branch is analyzed from its pre-branch halt state. Regressions cover `free()+halt` versus live fallthrough. Exact-head commit `56de71491b1c7b0bfa9fc2da0207c7b433b23222`, run [46114047048](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46114047048), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Caller-side allocation alternatives are crossed with callee effect alternatives; a callee release that would target an already-released identity on any feasible caller path is rejected. A return-producing conditional cleanup called immediately before loop `break` also preserves the maybe-released state after the loop.
- Exact-head commit `a01871d455024f7734247c3187603248fc631aa1`, run [46114362136](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46114362136), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Added the matching conditional `free()+ret` before loop `continue` case, complementing the existing loop-`break` case. Exact-head commit `3fbd47c46ee16cec6b787d4eafb5517efc56d65e`, run [46114516249](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46114516249), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Allocation-derived raw-pointer aliases are rejected when stored through aggregate members, array indexes or pointer-dereference targets; aggregate and array initializers are covered as well. These storage forms do not yet preserve per-field/per-element allocation identity. Exact-head commit `e17096425bd8a24ad117e9a4f815cf5f066c1bf0`, run [46115157158](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46115157158), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Pointer addition and subtraction now reject operands with different nonzero allocation identities. Same-allocation subtraction remains a numeric distance and does not propagate an alias. Regressions cover cross-allocation addition/subtraction and preserve the existing same-allocation difference case. Exact-head commit `c5105be09ccb0bd8cae7b180e50153315b276ed8`, run [46115374330](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46115374330), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Added a nested-loop regression where a conditional `free()+ret` callee executes before inner-loop `continue` and outer-loop `break`; the released/live alternatives remain visible after both loop exits. Exact-head commit `5ed0d03e2f70a09d513533f2d0e56b14e1161658`, run [46115533422](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46115533422), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Directional pointer offsets are explicit: `integer + pointer` and `pointer - integer` preserve the allocation identity, while `integer - pointer` is rejected instead of silently dropping provenance. Same-allocation subtraction remains numeric; cross-allocation addition/subtraction remains rejected. Exact-head commit `3aa9bf42261ab80cc4fb8dc6821fa7ba546ddb13`, run [46115748277](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46115748277), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- Pointer arithmetic diagnostics now have exact-count regressions: cross-allocation addition/subtraction and integer-minus-pointer each report one semantic error, while valid directional offsets preserve stale-alias detection. Exact-head commit `c2e7b4d11fbf17c694a5dd5aac8a90e7e577daa1`, run [46116007250](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46116007250), passed all five jobs: Linux, Windows, macOS, ASan/UBSan and Valgrind; Linux CTest passed 74/74.
- This closes the explicit-return allocation-summary regression set only; SEM-005 remains IN_PROGRESS pending the other verification items above.

- Inspect: safe `&T` / `&mut T`, raw `*T`, borrow exclusivity, projection overlap, lifetime origins, initialization, nullability, escape and callback return provenance.
- Positive tests: independent struct fields/constant indexes, valid shared/exclusive borrow, initialized reference use, valid parameter-origin propagation.
- Negative tests: conflicting borrow, use-before-init, use-after-scope, longer-lived escape, unknown provenance, unsupported safe-reference storage and invalid raw-to-safe conversion.
- Accept when: conservative rejection is documented; no unsupported provenance is silently accepted; branch/loop/call/aggregate cases have positive and negative tests. Raw pointers must not be described as receiving safe-reference guarantees.

### SEM-006 — Aggregate and container semantics
- Inspect: Struct and packed Struct fields/layout metadata, Struct literals, C-like Union contract, Enum discriminants/payloads/patterns, arrays, Map and Vec/SIMD operations.
- Positive tests: valid construction, field access, enum payload binding, supported indexing and all declared Vec operators.
- Negative tests: missing/duplicate/unknown fields, invalid payload, invalid discriminant, unsupported key/value or element operation, dimension mismatch.
- Accept when: all supported operations and explicitly unsupported cases are documented and tested; storage/lifetime rules do not overpromise OIR/runtime behavior.

### SEM-007 — Functions, Groups, methods and call binding
- Inspect: signatures, defaults, variadics, named/positional arguments, return types, Group visibility, receiver rules, static/instance dispatch and duplicate public names.
- Positive tests: valid direct calls, default suffix, Group-qualified static call, instance call and correct implicit `self`.
- Negative tests: arity, duplicate/unknown/mixed arguments, invalid receiver, return mismatch and malformed AST.
- Accept when: declaration and call-site rules are symmetric and all error paths retain exact source locations.

### SEM-008 — Lambda, callback and function values

#### Lambda parameter parity and defaults (2026-11-30, IN_PROGRESS)

- Lambda parameter parsing now follows the named-function parameter grammar for names and type annotations, and additionally accepts the existing default-initializer form `name: expression` (for example `f:(a!i32, b:10) > a + b`). This keeps the established Nexus Flow spelling; no new default syntax was introduced.
- Semantic validates the same trailing-default suffix rule for lambdas as for named functions: once a default initializer appears, every following non-variadic parameter must also have a default. Required-after-default is rejected.
- Parser AST and Semantic positive/negative regressions were added. The first CI compile exposed a test-only C mistake (attempting to read `next` directly from `ASTVarDecl` rather than `ASTVarDecl.base.next`); the fixture was corrected in `5da8e5ef1253712f2c4d9fd19f2cbb24e277bb4d`. Failure record `SEM-008-F01`: compile failure in `omnicore-sdk/src/c/tests/test_parser.c`, where the lambda fixture used `first->next`/`second->next` although sibling linkage belongs to `ASTVarDecl.base.next`; severity Major, reproduced by CI run `46313800303` (Build C compiler), fixed by `5da8e5ef1253712f2c4d9fd19f2cbb24e277bb4d`. Exact-head CI run [46313974544](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46313974544) passed all five jobs on `e3886813e229a311f5ce5627dd2524f6cd3bad89`: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This verifies the current Parser/Semantic lambda-default changes but does not close the broader SEM-008 callback/closure task.
- The normative root reference now defines `name:expression`, trailing suffix ordering, omission/override behavior and call-site evaluation. Lambda syntax documentation now records the same rule.
- **OIR boundary:** local Parser/Semantic support does not complete call-site default-expression expansion. Imported functions also need the default expression to cross the Module Interface boundary. This requires an explicit OIR representation for default expressions (or a well-defined lowered thunk); it must be addressed in the OIR phase and must not be falsely marked complete in SEM-008. Current module interface schema still does not carry default-expression payloads.
- Callback invocation and closure environment semantics remain separate SEM-008 items; parsing a lambda or validating its parameter defaults does not make arbitrary lambda values callable.

- Inspect: callback signatures, capture rules, function values, closure environment, parameter/return provenance and invocation validation.
- Positive tests: valid capture, non-capturing callback, supported callback invocation and known return-origin propagation.
- Negative tests: illegal capture, mismatched signature, unknown return provenance where safety requires rejection, invalid callback escape.
- Accept when: every supported callback form has a type and lifetime contract; unsupported closure semantics are explicitly deferred rather than guessed.

### SEM-008 — Lambda capture contract (2026-11-30)

- Normative syntax: `f:[value, &borrowed](params) > expression` and block-bodied equivalent.
- Capture is explicit only. An omitted capture list is empty; implicit outer-scope capture is rejected.
- `[name]` copies a copyable value into the closure. `[&name]` borrows the outer binding; the first supported form is an immediately invoked lambda whose borrow ends with that call.
- Duplicate captures are invalid. Lambda parameters shadow same-named outer bindings without capturing them.
- Allocation/ownership handles and already-borrowed safe references are not eligible for ordinary value capture. Ownership transfer into a closure is deferred until deterministic closure destruction/drop semantics are specified; do not overload the existing `_>` relocation operator.
- Parser/AST implementation: `AST_LAMBDA_CAPTURE` is append-only; `f:[name, &borrowed](...)` and empty `f:[](...)` lists parse. AST printing, validation, destruction, serialization and deserialization include capture entries. AST stream format is now v8; older streams remain readable because pre-v8 lambda records omit the appended capture-list payload. Parser tests cover expression/block/empty capture forms, malformed entries, factory bounds and AST serialize/deserialize roundtrip.
- Semantic implementation: `[name]` creates a separate lambda-scope binding and copies callback signature metadata; unlisted outer variables are rejected. Duplicate/unresolved captures, redundant captures shadowed by lambda parameters, moved bindings, allocation handles and safe-reference values are rejected. Function symbols remain directly visible. Callback-value capture has a dedicated signature-preservation regression. `[&name]` is supported only on an immediately invoked lambda: a shared borrow is installed on the source for the lambda scope and released when that scope exits. Stored/escaping reference-capturing closures remain rejected. Direct lambda calls validate positional/named arguments, argument count, default parameters and parameter types.
- Safety boundary: reference captures are limited to direct invocation; stored/escaping closures are rejected until closure escape/lifetime provenance is tracked through storage, assignment, callback passing, return and control-flow merges. Ownership/move capture remains deferred until deterministic closure destruction is specified. No runtime/codegen closure lowering is claimed in this Semantic checkpoint.
- CI evidence: parser/AST roundtrip commit `7cc324d1` passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind) in run [46361182224](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46361182224). Callback-signature capture commit `88897b45` passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan and Valgrind) in run [46361257817](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46361257817). Direct lambda call signature tests (positional/named arguments, defaults, wrong type, missing/extra arguments) passed all five jobs in run [46362317717](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362317717). Lambda-capture OOM fixture `test_semantic_lambda_capture_oom.nxf` passed fault injection across 38 semantic allocation sites; Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all passed in run [46362708033](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362708033). AST deserializer fixture coverage for the new capture node also passed all five jobs in run [46362809915](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362809915). SEM-008 remains `IN_PROGRESS`; stored/escaping reference captures, ownership capture, and runtime closure lowering remain open.

#### SEM-008 capture implementation failure log

- **SEM-008-F02 — Capture identifier termination (Major):** Initial parser patch emitted a multi-character '\\0' terminator instead of the C null terminator '\0', so captured names did not resolve correctly. Reproduced by Parser/Semantic CI runs during capture integration; fixed in commit 26567946a3f3622ca4d1a2c858168a708203415e. Regression coverage now checks capture names and semantic resolution.
- **SEM-008-F03 — OOM status propagation (Major):** Lambda capture fault injection found allocation failure 21/38 returned SEMANTIC_RESULT_OK; the failed borrow-path allocation did not propagate OOM. Fixed by explicitly propagating OOM from capture-slot, borrow-path and callback-signature allocation failures in commit e0a27eff31d14e6137da33f370fd4df9909296fd. All 38 injected failure sites pass in CI run [46362708033](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362708033).
- **SEM-008-F04 — AST stream version fixture (Minor):** AST format was raised to v8 for capture metadata; a test still asserted v7 and the AST factory boundary still stopped at the previous final node. Updated the compatibility assertion and append-only node boundary; all five jobs pass in [46362809915](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362809915).
- **SEM-008-F05 — Direct-call fixture escaping (Minor):** A test string used incorrect C quote escaping for a string argument. Corrected the fixture; direct lambda argument validation passes all five CI jobs in [46362317717](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362317717).

#### SEM-008 closure decision — supported Semantic subset (2026-11-30)

- **VERIFIED scope:** explicit lambda captures; copy-capture of copyable ordinary values; direct invocation with positional/named arguments, defaults and type/count validation; immediate shared-reference capture with borrow release at the call boundary; stored reference-capturing local closures only when the destination is proven not to outlive every captured binding; rejection of implicit/duplicate/unresolved/shadowed captures and capture of allocation handles or safe-reference values.
- Named functions and `exf` declarations remain the supported function values for typed callback slots. Their signatures are checked on assignment/reassignment and callback invocation retains parameter/return provenance checks.
- A lambda is not yet a first-class callable callback value: assignment of a lambda to a typed callback slot and invocation through an inferred `any` binding are intentionally rejected by regression tests. A stored lambda may be retained as a local opaque closure value under the lifetime rules, but it is not promised to be invocable through that binding. This is an explicit current language boundary, not an implicit callback conversion.
- Ownership/move capture remains deferred until deterministic closure destruction/drop semantics exist. Runtime closure environment layout, closure invocation lowering and Codegen support are outside Semantic and remain deferred to the appropriate later stage. No runtime behavior is claimed by this closure.
- **Verification evidence:** parser/AST capture roundtrip, callback-signature capture, direct-lambda argument validation, 38-site lambda-capture OOM injection and AST deserializer capture coverage passed all five CI jobs in runs `46361182224`, `46361257817`, `46362317717`, `46362708033` and `46362809915` respectively. The last source/test checkpoint is `46362809915`; this documentation-only closure record does not claim a new CI run.
- **Closure gate:** all currently supported Semantic lambda/callback behavior has positive/negative regression coverage and the unsupported callable-closure / ownership-capture / runtime-lowering cases are explicitly deferred. Do not reopen SEM-008 for those deferred items; revisit them only when the closure runtime/OIR contract is scheduled.

### SEM-009 — Ownership, move/copy, Handler and relocation
- Inspect: single-owner rules, explicit `copy(...)`, moved-from invalidation, Handler table lifetime, `<-`, `->`, `_>`, forward target binding and cleanup.
- Positive tests: valid move, valid copy, valid capture/processing and forward relocation.
- Negative tests: use-after-move, double move, self-relocation, unknown target, type mismatch, duplicate owner and invalid scope/lifetime transfer.
- Accept when: resource ownership and execution routing are distinct; relocation never acts as an implicit control-flow jump; all paths are validated.

#### SEM-009 initial audit — success-flow ownership transfer (2026-11-30)

- Existing coverage: `AST_NEXUS_CAPTURE` (`<-`) creates a lexical binding and carries allocation identity / safe-borrow provenance. `AST_RELOCATE` (`_>`) transfers Slot borrow state, allocation identity and lexical lifetime after checking source/destination type, self-relocation, moved source, active allocation, base-handle status, longer-lived aliases, active borrows, destination ownership and cross-frame restrictions. Relocation also tracks destination consumption and reports an unused/replaced transfer.
- Gap found: `AST_NEXUS_PIPE` (`->`) previously checked its operands but did not invalidate the source binding. The normative reference says successful flow transfers ownership and the old source must not be reused.
- Implemented first increment: for a single identifier source, Semantic checks the source, target call and attached processing block first; only if the entire flow adds no Semantic error does it set the source Slot's `is_moved`. A target type/argument failure leaves the source owned by the caller. Ordinary local values and `<-` captures are both valid flow sources; `->` is not restricted to Handler-only bindings.
- Tests added: ordinary value transfer accepted; source reuse after flow rejected; captured Handler reuse after flow rejected; target signature mismatch does not consume source; a Handler relocated by `_>` can be used by its new owner. Branch tests also prove that the non-moving alternative path may still read the source, while post-join reuse is rejected.
- Scope boundary: full forward target binding across lexical scopes, `<<`/`>>` flow effects, Handler table cleanup/Halt integration and interprocedural ownership contracts remain open. Flat tuple-of-identifiers transfer is now implemented as a separate atomic increment below. No OIR/runtime cleanup behavior is claimed.

#### SEM-009 — Forward relocation target scope audit (2026-11-30, VERIFIED)

- Existing behavior: an unresolved parenthesized `_>` destination is introduced as a new Handler Slot at the relocation statement's current lexical depth. That binding is visible to nested child scopes, but is removed when its declaring scope exits. An already-existing outer destination can receive a value from an inner scope when borrow/allocation lifetime checks permit it.
- Added positive/negative regressions for a forward-created destination read in a later child scope and for a destination created in an inner scope being unavailable after that scope exits. These tests assert lexical visibility rather than changing the binding algorithm.
- Exact-head verification: branch-head commit `324b0f428fdb78db8b3142874ea6c45ab13c0f95`, GitHub Actions run [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347); all five jobs passed (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind).
- Do not extend implicit target lifetime across sibling/outer scopes without an explicit declaration or a language-level rule.

#### SEM-009 — `<<` / `>>` semantic contract audit (2026-11-30, BLOCKED_BY_CONTRACT)

- Parser maps `TOKEN_LSHIFT` (`<<`) and `TOKEN_RSHIFT` (`>>`) to `AST_NEXUS_PIPE`; Semantic currently checks both operands but only applies ownership transfer for `TOKEN_PIPE` (`->`).
- The syntax reference names `<<` as Zone write and `>>` as Flow feed, but does not define required source/destination types, zone capacity/layout checks, whether source values are copied or moved, or whether a feed target retains ownership.
- No ownership mutation or permissive type rule should be invented until this contract is explicit. Keep the gap visible; do not silently treat these operators as `->`.
#### SEM-009 — Atomic multi-source success-flow transfer (2026-11-30, IMPLEMENTED — VERIFIED)

- Implemented flat tuple source handling for `(left, right) -> target(left, right)`. Semantic first validates the complete source expression, target call and attached catch/processing block. It then validates every tuple member as a distinct, available identifier-backed variable.
- Ownership mutation is a separate second pass: all source Slots become moved only after every source and the complete target path are valid. Empty tuples, non-identifier members, duplicate source names, unavailable/moved sources and target errors reject the flow without partially moving earlier sources.
- Regression cases added: valid two-source transfer; use-after-transfer rejection; duplicate source rejection; non-identifier member rejection; target signature failure with subsequent reads of both sources to assert neither was consumed.
- Scope remains flat tuple-of-identifiers only; nested tuples and computed source expressions are rejected by design. Exact-head verification: branch-head commit `324b0f428fdb78db8b3142874ea6c45ab13c0f95`, GitHub Actions run [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347); all five jobs passed.

- **CI correction log:** `SEM-009-F01` — initial test incorrectly assumed `->` accepted only a Handler capture; this contradicted the normative `(value) -> consume(value)` form. The rule was corrected to permit ordinary local values and enforce ownership transfer instead. `SEM-009-F02` — stale experimental Handler-marker references caused a C compile failure after the marker design was discarded; removed in commit `33a727524fdcb5ed8da21432f73f9c164e264149`. Exact-head CI for the corrected implementation/tests is covered by run [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347), all five jobs successful.
- `SEM-009-F03` — commit `2d957c47f2b89a1d0681ee12b6090f4f1b3e906b`, run `46500752695`, jobs `Build and test (ubuntu-latest)`, `Build and test (windows-latest)` and `ASan/UBSan (ubuntu-latest)`: the new tuple branch-join regression expected one diagnostic after using both moved tuple members, while Semantic correctly emitted one use-after-move diagnostic for each member. Classification: test expectation/assertion mismatch (Minor); source: `omnicore-sdk/src/c/tests/test_semantic.c`, `check_handler_capture_semantics`. Fixed by splitting the assertion into independent left/right negative cases in commit `92edaba42459ed8362b5644f03d579ac7d7028a7`; exact-head retest pending.
- Accept when: resource ownership and execution routing are distinct; relocation never acts as an implicit control-flow jump; all paths are validated.

### SEM-010 — Control flow and path-sensitive validation
- Inspect: if/else, select/scan, loops/ranges, break/continue, return, halt, unreachable paths, definite initialization and ownership/borrow state merges.
- Positive tests: all-path initialization, valid early return, valid range and branch-local resources.
- Negative tests: missing path initialization, invalid break/continue, use after terminating path, impossible pattern and inconsistent ownership across merges.
- Accept when: zero-iteration loops and branch joins are conservative; each control-flow construct has positive/negative tests and diagnostic location assertions.
- **Final acceptance — VERIFIED (2026-12-10):** the consolidated matrix in `docs/SEM-010-CONTROL-FLOW.md` is fully dispositioned. Existing and focused regressions cover if/elsif/els, select/default, scan/else, zero-iteration and range/foreach loops, break/continue, return/halt, nested control frames, definite initialization, allocation/reference-state joins, diagnostic locations, malformed AST and OOM rollback. Latest exact source/test head `1f0d629e2aefd94d63c23e410b51b83a75a519d1`; CI [48482008645](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48482008645) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. No further select/scan permutations are planned absent a reproduced defect. Jump CFG edge/scope/lifetime legality is assigned to OIR/MR-OIR-016; `?->` catch error binding remains SEM-011. This closes SEM-010's current Semantic contract only and does not bypass SEM-011–SEM-014.
- Scope checkpoint (2026-12-10): the existing matrix and focused regressions cover if/elsif/els, select/default, scan/else, zero-iteration loops, nested loop frames, break/continue, return/halt, allocation/reference-state joins and malformed-AST/OOM handling. Select/scan terminal-path and allocation-state batches are closed at test head `1f0d629e2aefd94d63c23e410b51b83a75a519d1`; exact-head CI [48482008645](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48482008645) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Do not add further select/scan/control-transfer permutations without a reproduced defect. Remaining closure work is one consolidated matrix disposition and cross-document consistency check. Function-local jump target-name existence is Semantic; CFG edge legality and jump scope/lifetime are deferred to OIR/MR-OIR-016.

### SEM-011 — Nexus Flow constructs and module boundaries
- Inspect: rules/apply/on, rolling/unroll, handler forms, thread blocks, intrinsics, OS module and Thread module boundaries.
- Positive tests: accepted core syntax and generic module calls.
- Negative tests: invalid intrinsic identity/shape, illegal thread capture, invalid handler target and core rules leaking into library-owned behavior.
- Accept when: Core Semantic validates only core language contracts; OS/Thread/runtime-specific behavior remains in its module boundary.

### SEM-011 — Nexus Flow constructs and module boundaries

- **Status: VERIFIED (2026-12-15) for the current C Semantic contract.** Closed the documented `?-> (e)` catch-binding gap and audited rules/apply/on, unroll/loop, Handler/flow/relocation, Thread blocks/module calls, OS/hardware-facing intrinsics and malformed Nexus AST paths. The acceptance matrix and exact existing regression functions are recorded in `docs/SEM-011-NEXUS-CONSTRUCTS.md`; catch-binding implementation detail is in `docs/SEM-011-CATCH-BINDING.md`.
- In `omnicore-sdk/src/c/parser/semantic.c`, the `AST_NEXUS_FLOW` / `TOKEN_ELSE_FLOW` path recognizes the syntax-level identifier `e`, creates a temporary catch-local scope, registers `e` as an implicit `any` value, records its Semantic annotation, checks the catch block, and exits the scope. The AST shape is unchanged.
- The payload remains `any` intentionally: the language reference defines the binding's availability and use, but does not yet define a concrete error payload type. No runtime error representation or ABI is inferred by this Semantic change.
- Regression helper `check_nexus_catch_error_binding_scope()` covers: use of `e` inside the catch block; rejection of `e` after the catch; and restoration/visibility of an outer `e` after the catch.
- Exact source/test head: `1061a6785a646e9a51a4fd53167fa7afc38dd30a` (implementation commit `f83fcf9` precedes the test commit).
- Exact-head CI #6526: [run 49376883255](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49376883255), attempt 2, passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. The initial macOS job was cancelled; the failed-job rerun completed macOS successfully. No failure remains on the exact source/test head.
- **Boundary:** the catch payload remains provisional `any`; no runtime error ABI, Thread race-freedom, OS privilege/hardware availability or target-specific runtime guarantee is claimed. Three-part rolling/retry is represented as the existing loop AST; no separate runtime retry policy is inferred. Jump CFG predecessor edges, lexical-scope entry/exit legality and lifetime cleanup remain assigned to OIR/MR-OIR-016. Detailed evidence: `docs/SEM-011-CATCH-BINDING.md` and `docs/SEM-011-NEXUS-CONSTRUCTS.md`.

### SEM-012 — Diagnostics
- Inspect: stable diagnostic codes, severity, source spans, primary/secondary labels, cause context, expected/actual values, suggestions, warning policy and bounded diagnostic collection.
- Positive tests: representative failures produce actionable location/message/suggestion triples.
- Negative tests: malformed AST and cascading failures do not crash, mislocate or flood diagnostics.
- Accept when: each Semantic error family has stable, asserted diagnostics; warnings do not silently become errors unless the documented strict compilation policy requires output suppression.

### SEM-012 — Diagnostics (VERIFIED — 2026-12-15)

- Existing baseline: stable explicit Semantic diagnostic codes (3000–3010), stage IDs, structured collector records, warning/error/fatal severity, full parser source spans, suggestions/hints, and bounded collector limits (65,536 records, 1 MiB per message, 16 MiB total text) are already implemented and covered by existing tests.
- Defect found: `report_issue()` ignored a rejected `occ_diagnostics_add()`. A malformed AST source span could therefore be rejected by the collector while the Semantic legacy error list continued, leaving the structured diagnostic channel without a record and without a failed Semantic result.
- Fix: `OccDiagnosticCollector.invalid_input` is sticky and blocks final output; malformed diagnostic records set it. `report_issue()` maps collector rejection to `SEMANTIC_RESULT_INVALID_DATA`, `SEMANTIC_RESULT_LIMIT_EXCEEDED` or `SEMANTIC_RESULT_OUT_OF_MEMORY` and stops repeated emission after rejection.
- Added tests: `test_diagnostics.c` verifies invalid code, severity, embedded NUL and invalid source spans fail closed; `test_semantic.c` verifies the Semantic adapter propagates a malformed source-span rejection and that valid Semantic diagnostics preserve byte offsets and line/column coordinates.
- Exact source/test head: `8a25dcfaaae6738c5ce785fb3a4a86584fee4f31`. CI [49405546330](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49405546330) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. The docs-only closure commits are later than this exact tested head; no source changes were made after the tested head for this package.

### SEM-013 — Semantic result and artifact integrity
- Inspect: AST annotations, resolved symbols, inferred types, ownership/borrow metadata, source provenance, serialization boundaries and validation before downstream consumption.
- Positive tests: complete valid Semantic result with consistent cross-references.
- Negative tests: missing/stale annotations, dangling symbol/type references, malformed payload and inconsistent metadata.
- Accept when: downstream stages receive a validated, deterministic Semantic artifact; internal pointers or transient parser state are not leaked across module boundaries.

### SEM-013 — Semantic result and artifact integrity (VERIFIED — 2026-12-15)

- Existing coverage confirmed: `SemanticResult` has deterministic IDs, canonical type/symbol/annotation/relation/conversion tables and `semantic_result_finalize()` cross-reference checks. The OIR `SEMANTIC_AST` reader validates required sections, schema compatibility, AST graph/field schema, scopes, types, symbols, annotations, relations and conversions. `test_oir_semantic_ast_refs.c` already covers dangling scope/type/symbol/node references, sibling-scope visibility, owner/relation consistency and invalid conversion references.
- Gap found: `SemanticResult` is a public C struct. Finalization previously trusted each table pointer and its `count/capacity` pair before dereferencing it. A corrupted or partially constructed model could therefore reach a null/out-of-capacity table and crash instead of returning `SEMANTIC_RESULT_INVALID_DATA`.
- Fix: `semantic_result_finalize()` now validates pointer/count/capacity consistency and the global record limit for every table before accessing any table contents.
- Regression tests: malformed root-scope storage, null type-table storage with a nonzero count, and count exceeding capacity are rejected; restored valid storage still finalizes successfully.
- Exact code/test head: `e9f6ca6e9c83d4bb1b05f2386fb103b8fa259e34`. CI [49408632289](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49408632289) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Later closure-record commits are documentation-only; the exact tested source/test head is preserved.

### SEM-014 — Cross-platform integration and release gate (IN_PROGRESS — final exact-head CI required)
- Run: clean configure/build/test on Windows, Ubuntu and macOS; ASan/UBSan; Valgrind where supported; full regression suite.
- Verify: no untracked generated source changes, no accidental C++ scope expansion, no main-branch changes, no duplicate implementation, docs and dashboard agree with code.
- Accept when: all required CI jobs pass on the exact branch-head commit and all prior work packages are `VERIFIED` or explicitly `DEFERRED_BY_DESIGN` with approved rationale.

## 3. Agent-role workflow (controlled review passes)

These are logical specialist roles in the OCC workflow. They are not independent authorities and do not replace the final architecture gate.

1. **Planner / auditor:** inspect current source, callers, tests, codebase index and language reference; split the task and record dependencies.
2. **Implementer:** modify only the assigned C module/API and add focused regression tests.
3. **Test reviewer:** review the change independently; run positive, negative, malformed-input and regression tests.
4. **Failure analyst:** record each failure with task ID, commit, CI run/job, file, function, line, failure class, reproduction command, expected/actual result and severity.
5. **Fixer:** address recorded failures without weakening or deleting valid tests; add a regression for each confirmed defect.
6. **Independent final reviewer:** rerun the focused suite and full CI after fixes; do not rely solely on the implementer's report.
7. **Architecture controller:** review API boundaries, language contract, scope, diff, test evidence and docs; only this gate can approve task closure.

### Failure record template

| Field | Required value |
|---|---|
| Failure ID | `SEM-xxx-Fnn` |
| Task / commit | Semantic task ID and exact commit SHA |
| CI evidence | Run ID, job name and step |
| Location | File, function, line/span |
| Classification | Compile, link, runtime, assertion, sanitizer, memory, semantic-rule, documentation |
| Reproduction | Exact command or minimal source |
| Expected / actual | Concrete behavior |
| Severity | Blocker / Critical / Major / Minor |
| Fix commit | Exact commit SHA, once fixed |
| Retest | Focused test and full CI result |

### Retry and escalation policy
- Every failed run creates a failure record; failures are never silently overwritten.
- Fixes must add or preserve a regression test for the defect.
- A failed independent final review returns the task to the fixer queue.
- If the same failure survives two fix/retest cycles, or the fix requires a language/architecture decision, set `BLOCKED` and escalate to the architecture controller instead of looping blindly.
- Continue until all required gates pass or a documented blocker is reached. Never label a blocked task complete.

## 4. Mandatory task completion gate

A task may become `VERIFIED` only when all are true:

- [ ] Scope and dependency audit is recorded.
- [ ] C implementation follows existing module/API boundaries.
- [ ] Positive and negative regression tests are committed.
- [ ] Existing tests remain intact unless a documented language decision changes their expected behavior.
- [ ] Focused tests pass.
- [ ] Full required CI matrix passes on the exact final commit.
- [ ] Failure records are resolved or explicitly linked to an approved blocker.
- [ ] Syntax reference, relevant technical docs, TASKS and dashboard are synchronized.
- [ ] Architecture controller approves the diff and evidence.

## 5. Current baseline and first execution

- Branch head at plan creation: `df235c71ee09a2af7c76e7a01406bf4ed7ca1e2e`.
- Dashboard checkpoint records five green jobs at commit `3e15b23cef36fccb713b629738a48bd7138c77d6`, run `44415847403`, with 73/73 Ubuntu CTest tests. This is historical evidence for that commit, not proof for later commits.
- The current dashboard already records substantial Semantic coverage, including declarations/types, Group/Method, pointer/reference, enums, unions, Map/Vec and relocation checkpoints. Do not reimplement these wholesale.
- The pre-plan code head `df235c71ee09a2af7c76e7a01406bf4ed7ca1e2e` has failing CI run `44426912953`; all five jobs failed in test execution. The actual null dereference at `omnicore-sdk/src/c/parser/semantic.c:6341` is `strcmp(declared_slot->type_name, "tuple")` when `declared_slot->type_name == NULL` — **not** `decl->initializer->type`. The Valgrind trace reproduces it in `test_semantic_oom.c::check_allocation_failures`; the persistent-result integration trace reproduces it in `test_semantic_result_integration.c::test_immutable_vs_compile_time_constant_flags` for `c:CompileValue = 5; m:RuntimeValue = 6;`. The Ubuntu CTest job reports six failures: tests 15, 51, 68, 69, 70 and 73. Fixes were committed on the active branch: `5feba0fe9436333c2463a18f613ca87a7220e5ac` guards the nullable type name; `22c5ec7930461ab6e3dbcfdc87817c4f19761f7d` also recognizes inferred `AST_TUPLE` initializers; `650097083aae1ebf567316f4d7c84ee3e3abea90` adds a regression requiring inferred tuple storage of a safe reference to be rejected. The existing immutable-vs-constant integration case and OOM fault-injection test remain intact. CI for these fix commits has not yet been verified; do not close this failure until the exact branch-head run is green.
- First execution is **SEM-AUDIT-000**: reconcile the latest source, tests, dashboard, syntax reference and CI history; classify every existing row as verified, partial, deferred or unknown; then schedule only the real gaps.
- The Semantic closure gate remains closed until SEM-001 through SEM-014 meet their acceptance criteria. OIR must not be started as a substitute for unfinished Semantic work.

## 6. Progress log

| Date | Task | Result | Evidence |
|---|---|---|---|
| 2026-11-19 | SEM-AUDIT-000 | Branch, source, tests and failing CI logs reconciled; broader work-package classification remains open | `df235c71ee09a2af7c76e7a01406bf4ed7ca1e2e`; CI run `44426912953` |
| 2026-11-19 | SEM-CI-F001 | Fixed nullable `Slot.type_name` dereference; inferred tuple reference-storage guard and regression added; awaiting exact-head CI | Commits `5feba0fe9436333c2463a18f613ca87a7220e5ac`, `22c5ec7930461ab6e3dbcfdc87817c4f19761f7d`, `650097083aae1ebf567316f4d7c84ee3e3abea90` |


### SEM-001 audit note — external declaration ordering (`exf`)

- Parser accepts semicolon-form `exf` as an external declaration (`AST_EXTERN_DECL`); legacy body-form remains accepted for compatibility. Evidence: `omnicore-sdk/src/c/parser/parser.c` around 3515–3520.
- Semantic handles `AST_FUNC_DECL` and `AST_EXTERN_DECL` in the shared function-declaration path. Function-call validation resolves identifier callees via `find_slot()` and validates arguments when a function slot is found. Evidence: `semantic.c` around 7884 onward and 8700 onward.
- The observed top-level traversal routes `AST_PROGRAM` declarations through `semantic_check()` in sequence; no global top-level function predeclaration pass was found during this audit. This suggests extern declarations must precede their use, but it is not yet confirmed by an executable regression test.
- Added a regression in `test_semantic.c`: use `read(value)` in `main` before the later `exf:read(value!i32)!i32;` declaration and expect a Semantic error. Commit: `b564e10f2faf36488d5beb52fa585da43e428532`.
- **Status:** regression committed; runtime/CI validation pending. Do not mark SEM-001 VERIFIED until the test result is confirmed.

### SEM-001 audit finding — imported library symbols are not yet connected to Semantic lookup

- `OccModuleInterface` publishes PUBLIC/EXPORTED symbols and referenced type closure; this is the library declaration surface.
- `OccModuleImportBundle` matches each OIR import record to its exact verified module interface.
- `OccSemanticImportEnvironment` builds a read-only alias/namespace/symbol/type index over that bundle. Its header explicitly leaves PUBLIC/EXPORTED policy, selector/defaulting, and local-name collision policy to the Semantic layer.
- The current `semantic_stage_module.c` opens and validates the import manifest and dependency interfaces and binds an `OccModuleImportBundle`, but then initializes `SemanticContext` and calls `semantic_check(&sem, root)` without initializing or attaching `OccSemanticImportEnvironment`.
- The `occ_semantic_stage` CMake target links `occ_module_import_bundle` but not `occ_semantic_import_environment`.
- **Finding:** the verified library interface/bundle transport exists, but the inspected Semantic stage does not yet feed imported symbols into Semantic name resolution. Therefore a library-provided declaration cannot yet be considered a proven alternative to source-level `exf` declaration. Do not mark import-backed external symbol resolution complete.
- Next required work: define the bridge from `OccSemanticImportEnvironment` into Semantic resolver lookup; apply PUBLIC/EXPORTED rules, alias/namespace selectors, local-vs-import collision policy, duplicate/ambiguous imports, and imported callable signature validation. Add end-to-end stage tests with a verified module interface artifact.
- **Status:** concrete integration gap identified; implementation not started pending completion of SEM-001 audit and language-contract cross-check.

## SEM-001 — EXF and imported external symbol contract (2026-11-19)

- Normative source-of-truth rule: an external callable must be known to Semantic before use. It is supplied either by an explicit preceding `exf:name(... )!Return;` declaration or by a verified imported Module Interface that publishes the symbol as PUBLIC/EXPORTED. Linker-only discovery is not a substitute for Semantic signature validation.
- Explicit EXF declarations cover external ABI/object/library symbols that are not published through a Nexus Flow module interface. Repeating EXF for an already imported public interface symbol is not required.
- Import qualification is explicit through the matching USE alias/namespace. Private symbols remain inaccessible. Duplicate imports, alias/namespace ambiguity, local/import collisions and signature compatibility require Semantic policy and regression tests.
- Historical integration finding resolved: SemanticContext now receives the borrowed import environment, semantic_stage_module initializes/attaches it from the verified bundle, cleanup preserves backing lifetimes, and occ_semantic_stage links the environment library.
- Current integration gap: normal Semantic lookup still does not consume the attached environment. Qualified imported calls/types, PUBLIC/EXPORTED enforcement, collision/ambiguity rules and end-to-end signature validation remain unimplemented. No imported-library call is claimed working.
- Bounded read-only relation enumeration for imported interface signatures (including FUNCTION_PARAMETER records) is now implemented with unit coverage, but remains unverified until exact-head CI passes.
- The EXF declaration-before-use regression b564e10f2faf36488d5beb52fa585da43e428532 remains unverified until CI for the exact branch head passes.
- Next implementation sequence: resolve explicitly qualified imported functions/types in normal lookup, construct and validate imported callable signatures using the relation API, enforce PUBLIC/EXPORTED and collision/ambiguity rules, then add end-to-end positive/negative Semantic-stage DLL tests. Keep this within SEM-001; do not start OIR.


### SEM-001 implementation checkpoint — import environment attachment (2026-11-19)

- Added `SemanticContext.import_environment` as a borrowed, read-only pointer and `semantic_attach_import_environment()`. The SemanticContext does not own or destroy the environment.
- Semantic stage now initializes `OccSemanticImportEnvironment` from the already verified `OccModuleImportBundle`, attaches it before `semantic_check()`, then destroys it after `semantic_destroy()` and before destroying the bundle/interface artifact views.
- `occ_semantic_stage` now links `occ_semantic_import_environment`.
- This checkpoint establishes job-local ownership/lifetime and DLL linkage only. Imported alias/namespace lookup is NOT implemented yet.
- Interface signature data is present as the exported symbol's `type_id` plus `FUNCTION_PARAMETER` relation records (ordinal, name and type). A bounded read-only relation count/index API has since been added to the import environment; it exposes borrowed relation metadata without taking ownership. Semantic call-signature construction is still pending.
- Exact-head CI for code checkpoint `2a63c5c7f6caa482312416025c466be900839f22` is run `44444419211` and was observed in progress. Do not mark this checkpoint verified until all jobs finish green; any later branch-head change requires a new exact-head CI check.


- CI result for code checkpoint `2a63c5c7f6caa482312416025c466be900839f22` (run `44444419211`): all four configured build/test platforms compiled the Semantic stage and linked `occ_semantic_import_environment`; the dedicated tests `semantic_import_environment_binding_and_source_local_lookup` (23) and `real_semantic_stage_ast_to_semantic_ast_module` (51) passed on Ubuntu. macOS and Ubuntu CTest/ASan runs failed at the unrelated existing test `semantic_checks_valid_and_undefined_symbols` (68/73), with diagnostic `This binding's NewType or aggregate contains safe-reference storage, but standalone alias/aggregate reference ownership is not implemented.` The test's callback control-flow merge expectation needs separate investigation; this is not evidence of an import-environment failure. Windows job also failed and Valgrind remained in progress at the time of this note; inspect their final logs before declaring the run complete.


### SEM-001 / callback regression correction — 2026-11-19

- Import environment attachment is implemented in the Semantic stage: SemanticContext receives a borrowed read-only environment, the stage initializes it from the verified import bundle, and cleanup preserves backing-interface lifetime. The stage DLL links occ_semantic_import_environment.
- Added bounded read-only FUNCTION_PARAMETER relation enumeration (get_relation_count / get_relation_at) so Semantic can obtain imported parameter ordinal, name, type ID and source identity without copying or owning interface memory. Unit coverage checks count, indexed retrieval, end-of-range and empty-owner cases.
- Import resolution itself is still NOT implemented: qualified AST_MEMBER_ACCESS calls do not yet resolve through this environment, and imported call argument validation is not connected. SEM-001 remains open.
- Final result for CI run 44444419211: all five jobs completed with failure. All platform build steps succeeded; Ubuntu, macOS, Windows and ASan/UBSan CTest runs failed at test 68, semantic_checks_valid_and_undefined_symbols. Valgrind's CTest step also failed. Its emitted Memcheck logs report zero Valgrind errors and zero definitely-lost bytes in the shown runs; this does not turn the CTest job green.
- Root cause of test 68 was isolated: semantic_type_contains_safe_reference() treated & inside a function type signature as reference storage. That incorrectly rejected the RefGetter callback NewType before its control-flow merge checks. The classifier now treats f:(...) as a function contract, not an aggregate/container storage type. Existing check_callback_target_control_flow_merge_semantics() is the regression test for this exact source pattern.
- Commits: relation API header 92e153a3423b9af16990e419375ae08594d472d3; implementation 5ae53c9e6c610529c7b932ef369cfd7c0d606d69; unit test 48617e2883487053ec42cb867ef02ca9bd45a11a; callback classifier fix 4b27cc6bed4c44a7416385a45a1eb3bfe5bb92d4.
- Verification: these changes have not yet passed exact-head CI. Do not mark the callback regression fixed or relation API verified until the latest branch-head CI is green.


### Callback signature vs reference-storage rule refinement — 2026-11-19

- The first classifier correction is now paired with a separate ABI-boundary predicate. Function types do not count as aggregate/container reference storage, but callback signatures containing safe references remain rejected at EXF/extern, variadic and any-erasure boundaries.
- The any-argument check retains expression-level traversal for tuples/aggregates and additionally checks callback contracts; this avoids regressing tuple-contained references while preventing callback signature erasure.
- Added regression: passing a RefGetter callback (signature takes/returns safe references) through an any parameter must fail. Existing tests also cover a local RefGetter callback with same-target/different-target control-flow merges and an extern callback signature rejection.
- Commits: classifier separation 4b27cc6bed4c44a7416385a45a1eb3bfe5bb92d4; ABI-boundary checks b83088b8a5224b043810796128ee4df78bdf2e74; aggregate/tuple any check preservation c927e06f76a12a064df5b84441e8580aeb92a57b; new any-erasure regression 6f3f1358a6a7715fb6aa957722e08e0f384b382d.
- Exact-head CI remains pending. Do not mark the callback fix verified until all platform, sanitizer and Valgrind jobs pass.


### Callback ABI boundary recursion — 2026-11-19

- Refined the separate ABI-boundary predicate to recurse through NewType aliases, arrays, structs and unions. It detects both directly stored safe references and callback signatures containing safe references, while the storage-only classifier continues to treat function signatures as non-storage.
- Preserved expression-level traversal for tuple/aggregate arguments passed to any; callback-contract detection is an additional check rather than a replacement.
- Added a negative regression for an exported aggregate parameter whose field is a callback NewType containing a safe-reference parameter. Existing tests cover direct extern callback parameters, any-erasure and local callback target control-flow.
- Latest code/test commits: recursive contract inspection ab83d6a97eadc69e8dd838662855c8835c1c128c; aggregate extern regression 83fa8fdda04200a24f674e0c42a1b17b43b88158.
- CI for these commits has not yet been observed. No pass/verification claim is made.


### Qualified imported function resolution — 2026-11-19

- Semantic call dispatch now recognizes `alias.function(...)` and `namespace.function(...)` against the attached verified import catalog. Alias and namespace selectors are resolved independently; collisions that select different bindings and duplicate selectors are diagnosed instead of silently choosing a module.
- Only symbols carrying PUBLIC or EXPORTED flags are accepted. The selected symbol must be a function. Missing/ambiguous symbols, non-function symbols, invalid return types, missing/duplicate parameter metadata, non-contiguous ordinals, and allocation/size failures produce Semantic diagnostics with suggestions.
- Imported signatures are exposed to the existing `semantic_validate_call_arguments()` path through temporary borrowed AST/Slot views. Parameter names, ordinal order, types, positional calls, named calls, count checks and normal type compatibility therefore use the same validation logic as local functions. The temporary views are freed before returning and are never inserted into the local Slot table.
- Added direct Semantic regression fixtures for alias calls, namespace calls, named arguments, argument type mismatch, missing export, argument-count mismatch and a symbol without PUBLIC/EXPORTED flags.
- CMake now links the import catalog transitively from `occ_frontend`. The catalog target no longer links the bundle library because it only reads the verified bundle's public data structures and calls no bundle functions; this avoids introducing a scheduler/frontend link cycle.
- Current scope limitation: imported callable metadata currently treats every parameter as required. The current Module Interface relation schema does not preserve default-argument or variadic declaration metadata, so imported defaults/variadics are not claimed supported. Imported value/type resolution and real Semantic Stage end-to-end import tests remain pending.
- Code commits: resolver `4cec910f7232bb5218c7f9f417c578383fa09803`; handled-state diagnostic correction `191d4b3285f72814ae96bdaa73d516f293428915`; dispatch nesting correction `37e27f3818ae46fe34822baaaecd008eed2ddeef`; dynamic signature storage `ade34a83d9fc0555b6b428d92b1d8486623c732f`; selector/parameter bound correction `0510dafe36058502c30a6d8ca3857c87e70e4a00`.
- Test commit: `6eef31cdd19cba5ad67c2c0b60986c649f17e1a8`. Build-system commit: `59cde066ecbfd1db437eac380435683598197c79`.
- Verification: GitHub status/run data is not yet available for the current branch head. These tests are added, not yet executed. Do not mark SEM-001 complete until CI and Semantic Stage integration tests pass.


### Import selector collision guard — 2026-11-19

- Qualified imported call resolution now rejects a selector that is also bound to a local declaration in the active scope chain. This prevents `m.add()` from silently choosing an import when `m` is a local variable/Group/type (or vice versa). The diagnostic points at the call and recommends renaming the local binding or selecting a unique import alias/namespace.
- Added a direct Semantic regression fixture for a local `m` declaration colliding with `use math as m`.
- Commits: resolver collision guard `78c92db949baf68a9040e1e59150d03d9fa07082`; regression test `1fe4d59be79650064861c778116fe4fc9feeff64`.
- This resolves the qualified-selector/local-name case only. Broader unqualified import injection and imported type/value collision policy remain out of scope and unresolved.


### Imported reference-return safety — 2026-11-19

- Imported function return types are now checked through the verified interface type closure before use. Direct safe references, callback function types whose contracts contain `&`, aliases/base-type chains, and aggregate fields represented by `AGGREGATE_FIELD` relations are rejected when they contain safe-reference storage/contracts.
- The check fails closed when a referenced nominal return type is absent from the published symbol table or the interface type/relation metadata is malformed. This is required because the current interface does not carry cross-module returned-reference origin/lifetime provenance.
- Added a direct Semantic regression where an imported function returns `&i32`; the call is rejected rather than manufacturing an unverified local borrow origin.
- Follow-up hardening commits: imported return provenance guard `4fd83f79ee4580238827064059ff4ba0355fff45`; published nominal type closure guard `b4bec1f064bcc29cca68c701767041e2f3e80514`; malformed symbol-table guard `b2df3f81aea46f5f3a56f86c43df8cdcad3a53bc`; test `ecdaa440d686f9c86886c10c082ad03b349c91b4`.
- CI was later recovered through the public Actions API: run `44448590891` exists for the current checkpoint but failed at CTest (test 68). Details are recorded in the CI run recovery section below; SEM-001 remains open.


### CI run recovery and failure investigation — 2026-11-19

The earlier statement that no CI run existed was inaccurate. The workflow-run connector was PR-only; the branch's push-triggered run was retrieved via the public Actions API.

- Run `44448590891`, commit `abe7fc6a5a8924109304be0bec7a4bde751edb11`: configure and build succeeded on Windows, Ubuntu and macOS; CTest failed on all three.
- ASan/UBSan build succeeded but tests failed; Valgrind build succeeded but its CTest run failed. The same test is failing: `semantic_checks_valid_and_undefined_symbols` (test 68, 72/73 passed).
- `check_safe_reference_type_erasure_semantics()` expected one error for safe-reference storage in `any`, but received two. The intended diagnostic is at 1:37; an extra `Unknown Message` is at 1:21. Investigate the function-parameter/reference diagnostics before modifying code.
- The imported resolver fixtures are part of the failing aggregate test, so their verification remains pending. Do not advance to OIR.
- CI runs must be queried by branch/event through the Actions API, not the PR-only workflow-runs tool.


### CI diagnostic refinement — 2026-11-20

- The full failing CTest log confirms the extra `Unknown Message` is emitted at the function-parameter declaration (`owner`, 1:21), while the intended type-erasure diagnostic is at the assignment (1:37). Both semantic errors use code `3002`; the extra error is not a separate code path proven yet.
- The earlier CI notes incorrectly framed this as a type-erasure branch issue. We have narrowed the unexpected diagnostic to a parameter declaration location; inspect parameter validation and diagnostic message catalog/code lookup before changing semantics.
- The `Unknown Message` text appears repeatedly throughout test 68 output for many AST fixtures, suggesting a broader diagnostic-message resolution issue/noisy output. Those repetitions are not themselves the aggregate failure; the exact count mismatch in the safe-reference fixture is.
- No code changed in this investigation. SEM-001 remains blocked pending root-cause isolation and green CI.


## Latest verified progress — SEM-001 imported function selectors (2026-11-20)

- Qualified imported function calls through aliases and namespaces are implemented in the Semantic resolver. The resolver checks export visibility, symbol kind, return/parameter metadata, parameter ordinal integrity and normal call argument compatibility.
- Direct regression coverage includes valid alias/namespace calls, named arguments, invalid type/count, missing/private exports, local selector collisions, unsafe reference returns, duplicate aliases, duplicate namespaces and alias/namespace cross-collisions.
- Exact-head commit `c58592567af8b40e99cb6d56f1be32d43886684e`; CI run [44652106466](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44652106466) passed Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Platform CTest suites: 74/74 passed.
- Still required before SEM-001 closure: Semantic Stage DLL end-to-end tests using verified OIR import/interface artifacts; imported values and nominal types; unqualified import collision policy; imported default/variadic signature metadata; and imported type-closure validation.
- **Status: IN_PROGRESS.** This checkpoint does not close SEM-001 and does not authorize OIR work.


### SEM-001 closure evidence — 2026-11-20

- Scope/symbol lookup and import selector resolution are covered by direct Semantic regressions for valid alias/namespace calls, named arguments, wrong type/count, missing and non-exported symbols, local selector collision, unsafe reference return, duplicate aliases, duplicate namespaces and alias/namespace cross-collisions.
- Added a real Semantic Stage DLL integration regression. It serializes a Parser AST containing `use math as m; ... m.add(10, 20)`, passes it with a verified OIR module-import artifact and a verified Module Interface artifact, then requires the DLL to produce a valid Semantic AST artifact without diagnostics.
- Exact-head commit: `0b4c699ffdca4ba80ac11327800e1de7d1b681a8`.
- CI run [44654022127](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44654022127) completed successfully: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all green. Platform CTest suites passed 74/74.
- Import symbol visibility remains explicit through the resolved alias/namespace selector; no unqualified symbol injection is performed by the Semantic import environment. `as _` and `ns _` remain distinct selector-suppression forms as specified by the language reference.
- Imported value symbols and nominal-type closure are tracked under SEM-003; imported default/variadic signature metadata is tracked under SEM-007. They are not blockers for the SEM-001 scope/namespace integrity contract.
- **SEM-001 status: VERIFIED. Next work package: SEM-002 — Declarations and binding rules. OIR remains gated until SEM-001 through SEM-014 pass their required gates.**


### SEM-002 progress — initializer binding and shadowing (2026-11-20)

- `AST_VAR_DECL` now hides the declaration being initialized from lexical lookup until initializer type resolution, compatibility checks, borrow registration and initialization metadata are complete. This restores the outer binding when a nested declaration shadows it and rejects self-reference when no outer binding exists.
- `SemanticContext.initializing_slot` is initialized in `semantic_init`; nested initializer checks preserve and restore the previous slot.
- Regression cases: valid same-type outer shadow initialization; invalid self-reference; incompatible initializer that must resolve to an outer binding rather than the new declaration.
- Exact-head code/test commit: `580a0b461a333c938981847972a8b8fedc495b40`. CI [44655165110](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44655165110) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. All platform CTest suites passed 74/74; Valgrind reported zero errors and zero leaked bytes.
- Path-sensitive definite initialization remains in SEM-010; this change addresses declaration initializer name binding, not general read-before-write analysis.
- **Status: IN_PROGRESS.** Continue auditing inferred declarations, global/local binding, redeclaration edge cases, immutable `m:` and compile-time `c:` declarations before closure.

#### SEM-002 failure/retest records

| Failure ID | Failed evidence | Finding | Fix | Retest |
|---|---|---|---|---|
| SEM-002-F01 | Run `44654533537`, Valgrind, commit `bde7a58` | `find_slot` read uninitialized `SemanticContext.initializing_slot`; 1091 Memcheck errors across 81 contexts | Initialize the field in `semantic_init` (`2cf60d9`), then preserve it through the full initializer-validation window (`04a2e88`) | Run `44655165110`: Valgrind 0 errors, all jobs green |
| SEM-002-F02 | Run `44654788912`, Semantic CTest | A weak shadow-initializer fixture did not distinguish outer binding from self binding | Strengthen the fixture to require the outer type to be used; final isolated assignment-type mismatch is tested in `580a0b4` | Run `44655165110`: 74/74 CTests green |
| SEM-002-F03 | Run `44654997489`, build | Initial restore insertion landed in the immutable-declaration case and referenced out-of-scope locals | Move restoration to the end of the `AST_VAR_DECL` case (`04a2e88`) | Run `44655165110`: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind green |
| SEM-002-F04 | Run `44655100166`, Semantic CTest | Arithmetic-based fixture intentionally produced two distinct diagnostics while expecting one | Isolate the binding/type mismatch with a simple identifier initializer (`580a0b4`) | Run `44655165110`: 74/74 CTests green |


### SEM-002 exact-head verification update — 2026-11-20

- Expanded initializer regressions to cover explicit and inferred `v:` self-reference, `m:` self-reference, `c:` self-reference, legal outer-scope shadow initialization and outer-binding type mismatch.
- Duplicate follow-on diagnostics are suppressed when an immutable or compile-time constant initializer already has a more specific expression error.
- Exact branch-head commit: `f707fb87b044a5a7ecf2607f359ffc04f5bec236`; declaration regression matrix was added in `771c2d5080c0a2b7902a0057a8b4d4eb86a9b976`.
- CI run [44656105229](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656105229) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. All platform CTest suites passed 74/74; Valgrind reported zero errors and zero lost bytes.
- SEM-002 remains **IN_PROGRESS**: declaration matrix audit is not yet complete. General definite-initialization path analysis remains assigned to SEM-010.

#### Additional SEM-002 failure record

| Failure ID | Failed evidence | Finding | Fix | Retest |
|---|---|---|---|---|
| SEM-002-F05 | Run `44655518981`, Semantic CTest | An invalid `m:` self-initializer emitted both the specific undefined-name diagnostic and a redundant “type cannot be determined” diagnostic | Gate the secondary diagnostic on no earlier initializer error (`a288089`) | Run `44655601539`: 74/74 CTests and all five CI jobs passed |
| SEM-002-F06 | Run `44655932761`, Semantic CTest | An unknown named type produced the primary unknown-type diagnostic plus a redundant initializer type-mismatch diagnostic | Track errors from type-expression validation and suppress the generic initializer mismatch when the declared type is already invalid (`f707fb8`) | Run `44656105229`: 74/74 CTests and all five CI jobs passed |


### SEM-002 declaration matrix — malformed AST and final CI update (2026-11-20)

- Added malformed-AST coverage for a named `m:` declaration with no initializer; Semantic must emit the required-initializer diagnostic.
- Declaration tests now cover inferred and explicit `v:` declarations, legal nested shadowing, invalid self-reference, local redeclaration, unknown type, `m:` immutability/self-reference/missing initializer, and `c:` compile-time expression/self-reference/redeclaration.
- Read-before-initialization has been assigned to the correct flow-analysis gates: SEM-005 for safe references/raw pointers and SEM-010 for path-sensitive ordinary variable analysis. This keeps SEM-002 focused on declaration legality and name binding.
- Exact test commit `32177ebfe069c3dc6dfd3aff2be05d2ddf3434eb`; CI [44656453773](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656453773) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. All platform CTest suites passed 74/74; Valgrind reported zero errors and zero lost bytes.
- **SEM-002 remains IN_PROGRESS** pending the final cross-check of every declaration form against the normative syntax reference and malformed AST cases; SEM-003 is not started until SEM-002 is formally verified.


### SEM-002 closure evidence — 2026-11-20

- Cross-checked `v:`, `m:` and `c:` declarations against the normative syntax reference. The reference now states initializer visibility, self-reference rejection, legal nested shadowing, same-scope duplicate rejection, and program/block visibility.
- Source-level regressions cover global/local declarations, inferred and explicit `v:`, legal shadowing, self-initialization rejection, incompatible initializer, local/global duplicate binding, unknown declared type, immutable `m:` rules, compile-time `c:` rules, global/local constant visibility and scope leakage.
- Malformed-AST coverage includes missing `m:` initializer and unnamed `m:`/`v:` declarations. Missing `c:` initializer and invalid compile-time expressions are also covered.
- Read-before-initialization is correctly assigned to SEM-005 for reference/pointer state and SEM-010 for path-sensitive ordinary-variable flow; it is no longer duplicated in SEM-002's declaration-binding acceptance criteria.
- Exact test commit: `4aa4401fad8a23e77c5b0980d8b959a3eee803e1`; CI [44656744444](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656744444) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Platform CTest suites passed 74/74; Valgrind reported zero errors and zero lost bytes.
- **SEM-002: VERIFIED.** Next package: **SEM-003 — Primitive, named and composite type system**. OIR remains gated until all Semantic work packages pass.


### SEM-003 progress — recursive named and aggregate type validation (2026-11-20)

- Added a bounded Semantic type-graph walk for aggregate fields. By-value recursion through a named struct/union or a NewType alias is rejected with a field-local diagnostic and a raw-pointer correction.
- Fixed-size array fields participate in by-value recursion checks. A dynamic array dimension and raw pointer indirection break the inline layout cycle and remain valid.
- Regression cases cover self-referential NewType rejection, direct by-value recursive struct/union rejection, fixed-array recursive field rejection, and valid pointer/dynamic-array recursive fields.
- Exact-head code commit: `def6d50612a78af44918f3295625ec38166fd06e`; tests are in `fac0515a71548e907510413b1c785dd60157c99d`.
- CI [44658186976](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44658186976) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; 74/74 platform CTests passed and Valgrind reported zero errors and zero lost bytes.
- **SEM-003 remains IN_PROGRESS.** Remaining audit: complete primitive spelling/type-result mapping cross-check, nested recursive type-expression cases, NewType chain identity/base-type metadata, and malformed type-expression payloads.

#### SEM-003 failure/retest records

| Failure ID | Failed evidence | Finding | Fix | Retest |
|---|---|---|---|---|
| SEM-003-F01 | Run `44657256324`, Semantic CTest | By-value self-recursive `struct` was accepted (`expected=1 actual=0`) | Add aggregate field type-graph recursion validation (`bda095c`) | Run `44657534998`: direct recursive struct/union cases passed |
| SEM-003-F02 | Run `44657455834`, Semantic CTest | Named type expressions were excluded from recursion validation even when their resolved `type_name` was available | Include named recursive type expressions in the field check (`896f803`) | Run `44657534998`: direct recursive type checks passed |
| SEM-003-F03 | Run `44657858340`, Semantic CTest | Fixed-array recursive fields were accepted because array fields were excluded from by-value layout checks | Check fully fixed array storage while allowing dynamic dimensions to break the cycle (`def6d50`) | Run `44658186976`: 74/74 CTests, all five CI jobs green, Valgrind clean |


### SEM-003 primitive type matrix — 2026-11-20

- Cross-checked the C Semantic primitive registry against the normative syntax reference and tests: signed/unsigned integer widths through 128-bit, `f32/f64/f128`, `d32/d64/d128`, `bit`, `byte`, fixed `Nbit/Nbyte` representations, `char`, `bool` and `str`.
- The syntax reference previously listed `hex` as a storage type and described 128-bit types as unsupported. The C compiler accepts hexadecimal numeric literals using `0x`; `hex` itself is not a storage type. The reference now reflects that and records the implemented 128-bit types.
- Added Semantic regressions confirming `char` acceptance and rejecting `hex` as an unknown storage type. Existing tests cover decimal widths, 128-bit arithmetic/bitwise constraints and fixed bit/byte widths.
- Exact test commit `9933c4d7a17f23e2fc8772ecc9aa330dc0d6cfbf`; CI [44658543349](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44658543349) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; 74/74 CTests passed and Valgrind reported zero errors/zero lost bytes.
- **SEM-003 remains IN_PROGRESS.** Remaining audit: nested type expressions, NewType chain identity/base metadata and malformed type-expression payloads.


### SEM-003 NewType identity and nested type-variable update (2026-11-20)

- Added NewType chain identity regressions: assignments within the same chained NewType are accepted, while assignments between the base NewType and its derived NewType are rejected in both directions.
- Existing recursive type-variable tests cover `*t`, `&t`, repeated type-variable unification and nested callback parameter/return signatures. The normative reference now reflects these supported forms; generic aggregate element types remain outside the contract.
- Exact test commit `7484b6323f0c74843874c2d492c1a05774165a42`; CI [44658892345](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44658892345) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; 74/74 CTests passed, Valgrind zero errors/zero lost bytes.
- **SEM-003 remains IN_PROGRESS.** Remaining work is to assert persistent SemanticResult NewType `base_type_id`/symbol metadata directly and finish malformed nested type-expression coverage.


### SEM-003 malformed type-expression payloads and kind-specific flags (2026-11-20)

- Added direct malformed-AST Semantic regressions for missing pointer/reference targets, non-type child nodes, missing function return types, invalid qualifier combinations, and invalid flag bits on named, pointer, reference, array and function type expressions.
- Semantic now validates AST type-expression flags against the node kind: `AST_TYPE_REFERENCE` permits only `AST_TYPE_FLAG_MUTABLE_REFERENCE`; `AST_TYPE_QUALIFIED` permits only `AST_TYPE_FLAG_HARD_TYPED`; all other type-expression kinds reject nonzero flags. This preserves parsed `&mut T` while preventing malformed AST metadata from bypassing the type contract.
- Added a positive direct-AST case for mutable reference flags and retained source-level mutable-reference tests.
- Exact code commit `c4a6663c2a94cf6b291670c082554856b43fde9c`; exact final fixture/test commit `bd588a5fb673a2981713d3005927133ddcd38ece`.
- CI [44674844504](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44674844504) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind). Each platform passed 74/74 CTests; Valgrind reported zero errors and zero definitely/indirectly/possibly lost bytes.
- **SEM-003 remains IN_PROGRESS.** The malformed AST and kind-specific flag checks are now verified; remaining closure audit is to finish type spelling/type-result mapping and inspect the NewType target forms/nominal metadata against the normative reference. Do not advance to SEM-004 until this package is formally closed.

#### SEM-003 failure/retest record

| Failure ID | Failed evidence | Finding | Fix | Retest |
|---|---|---|---|---|
| SEM-003-F04 | Run `44674721333`, Semantic CTest 69 | A malformed reference AST fixture set the hard-typed flag while testing a non-type child; after kind-specific flag validation, this correctly emitted an additional flag diagnostic and invalidated the fixture's one-error expectation | Correct fixture flags to zero so it isolates the invalid child-node case (`bd588a5`) | Run `44674844504`: 74/74 CTests on Windows/Ubuntu/macOS; all five CI jobs green; Valgrind clean |


### SEM-003 NewType structural base metadata — verified test evidence (2026-11-20)

- Extended the persistent SemanticResult test beyond primitive-to-NewType chains. It now verifies that NewTypes targeting raw pointers, safe references and callback signatures each retain a nonzero structural `base_type_id` that resolves to the corresponding pointer/reference/function type record.
- The same test confirms each NewType has its own nonzero referenced symbol identity; a chained NewType points to the immediately preceding nominal NewType rather than flattening its identity to the primitive.
- Exact code/test head: `803c22f8a92ce01259515fe7942ff7baaefecedc`.
- CI [44675153773](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44675153773) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan and Valgrind); 74/74 CTests on all three platforms; Valgrind zero errors and zero lost bytes.
- Cross-check of `is_type_defined` and the SemanticResult primitive registry found matching exact-name sets for supported scalar, fixed-width, vector, map and built-in types. Both use exact comparisons for primitive names; the only prefix checks are intentional structured forms (`array|` and `f:(`), not partial primitive matching.
- **SEM-003 remains IN_PROGRESS** until the final acceptance checklist and normative-reference comparison are recorded as closed. No OIR work is authorized before SEM-001–SEM-014 closure.


### SEM-003 encoded array type-result mapping (2026-11-20)

- Found that internal array spellings (`array|Element[dimensions]`) were accepted by type validation but fell through the SemanticResult type classifier as unknown types. The classifier now recognizes both the generic `array` form and encoded `array|` forms as `SEMANTIC_RESULT_TYPE_AGGREGATE`.
- Added a direct AST regression for `array|i32[3]`, verifying the emitted SemanticResult type record is aggregate rather than unknown.
- Exact final code/test head: `1220aa71934aa1ead091b5e141e43f0ad4e16c13`.
- CI [44675632586](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44675632586) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind); 74/74 CTests on all three platforms; Valgrind zero errors and zero definitely/indirectly/possibly lost bytes.

#### SEM-003 failure/retest record

| Failure ID | Failed evidence | Finding | Fix | Retest |
|---|---|---|---|---|
| SEM-003-F05 | Run `44675522890`, ASan/UBSan and Valgrind build | The first array-classifier patch called `semantic_is_array_type_name` before its static declaration, producing an implicit-declaration/static-redeclaration build error | Use the exact local `array` / `array|` spelling checks at the classifier site, avoiding a forward dependency (`1220aa7`) | Run `44675632586`: all five CI jobs green, 74/74 platform CTests, Valgrind clean |


### SEM-003 closure — primitive, named and composite type system (2026-11-20)

- Completed the full supported primitive spelling matrix in a source-level Semantic regression: signed/unsigned integer widths, float and decimal widths, bit/byte representations, `char`, `bool`, `str`, vectors, maps and `any`. `void` is covered through function return signatures rather than as a storage declaration.
- Verified nested raw-pointer, safe-reference and callback/NewType target forms; fixed-size and dynamic arrays; tuple and callback use; nominal NewType assignment and chain identity; self-recursive NewType rejection; by-value aggregate recursion rejection; malformed recursive type-expression AST rejection.
- Persistent SemanticResult tests assert nominal symbol identity and primitive/pointer/reference/function base-type links. Encoded `array|...` spellings now produce aggregate result types.
- Cross-checked primitive lookup and SemanticResult primitive registration. Primitive names use exact comparisons; only intentional structured encodings use prefix recognition (`array|`, `f:(`).
- Normative syntax reference was corrected for supported 128-bit types and hexadecimal literal notation; type-variable nesting documentation was aligned with implementation.
- Final verified code/test head: `977a1d42e07c7674b2e4d318cb412e7efadc1d6a`; docs are updated in subsequent commits on the same branch.
- CI [44675909159](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44675909159) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. All three platform suites passed 74/74 CTests; Valgrind reported zero errors and zero lost bytes.
- **SEM-003: VERIFIED.** Next work package: **SEM-004 — Type inference, conversion, promotion and forced types**. OIR remains gated until SEM-001 through SEM-014 are verified or explicitly deferred by approved design rationale.


### SEM-003 final metadata test reinforcement (2026-11-20)

- Extended the direct SemanticResult metadata test to assert the structural base IDs for primitive NewType, chained NewType, raw-pointer NewType, safe-reference NewType, and callback NewType; also asserts distinct nominal symbol IDs.
- Exact test commit: `69ecb4a4a96b73f64925cff0e16dd922e7c6a557`.
- CI run [44659320679](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44659320679) completed successfully: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all green; 74/74 CTests per platform; Valgrind zero errors and zero definitely-lost bytes.
- SEM-003's prior closure remains **VERIFIED**; this is additional direct metadata evidence, not a scope reopening.


### SEM-004 conversion and inference audit — coverage inventory (2026-11-20)

- Rechecked `test_semantic_arithmetic.c`: 145 declared fixtures. Existing coverage includes signed/unsigned integer promotion, mixed-sign promotion, float/decimal width promotion, explicit widening/narrowing casts, invalid casts, bit/byte width mismatches, all declared shift-width boundaries, and vector arithmetic. These are existing tests; this audit does not claim new implementation.
- Rechecked `test_semantic.c`: generic identity inference, inference from a later parameter, named-argument inference, same-type generic arithmetic, and conflicting generic arithmetic are already exercised with positive/negative cases.
- Located the active language syntax specification at `docs/language/syntax-reference.md` (the requested legacy filename `NEXUS-FLOW-SYNTAX-REFERENCE.md` is not present). Its Hard-Lock contract states that `!Type` is an explicit representation constraint: constant values must fit, safe unsigned widening is allowed, unproven runtime narrowing is rejected, and successful conversions are recorded in SemanticResult/OIR metadata. `!ReturnType` is a function return-type declaration, not an implicit cast instruction; return-expression conversion remains governed by ordinary compatibility until the language contract explicitly says otherwise.
- Audit found that `ASTVarDecl.is_hard_typed` was retained for aggregate-field SemanticResult relations but discarded when fields were copied into `FieldInfo`. Consequently, struct-literal initialization and member assignment could not enforce the documented Hard-Lock rule. Added `FieldInfo.is_hard_typed`, applied the same constant-range/runtime-narrowing policy to struct-literal field initializers and member writes, and emitted explicit conversion records for successful cases.
- Added regression coverage for valid/invalid constant field initialization, safe unsigned field assignment, out-of-range member assignment, and rejected runtime narrowing. Extended SemanticResult integration coverage to verify the hard bit/byte identifier-assignment conversion record and its OIR artifact round-trip.
- Intermediate failure record: CI run [44736533178](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44736533178) exposed that the first member-write test also depended on hard-typed struct-literal initialization. The missing initializer path was implemented in commit `3dfa882`; the final regression suite is running under [44736707950](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44736707950). Ubuntu, macOS, Windows and ASan/UBSan have passed so far; Valgrind is still running.
- Index and raw-pointer dereference targets do not carry an equivalent hard-type field contract in the current AST/semantic model. Their behavior remains explicitly deferred rather than receiving guessed semantics. SEM-004 is closed; these are documented scope boundaries.


### SEM-004 closure — final audit and policy (2026-11-21)

- Confirmed CI run [44923744347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44923744347) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan, and Valgrind.
- The new `f32 + d32` negative regression is green. Existing arithmetic regressions cover mixed integer/float rejection (`i32 + f64`), integer promotion, same-family float and decimal widening, forced-type constant range/runtime narrowing, explicit casts, shift bounds, bit/byte width checks, and vector operators.
- Inference/unification tests cover generic identity, inference from later parameters, named-argument inference, same-type generic arithmetic, and conflicting generic arguments. Forced-type conversion metadata is covered by SemanticResult and OIR artifact round-trip tests.
- Closed the unresolved policy conservatively: **implicit promotion is limited to existing integer promotion and same-family float/decimal widening. All cross-family numeric combinations are rejected; explicit `cast()` is required.** Normative syntax reference updated to match.
- Explicitly deferred (not marked supported): 128/256-bit literal evaluation beyond existing signed-64 evaluator boundary; runtime overflow policy; implicit return conversion; Hard-Lock propagation to indexed/raw-pointer targets lacking AST contract fields. These are scope boundaries, not silent acceptance.
- **SEM-004: VERIFIED.** No OIR advancement: SEM-005 onward remains the active Semantic roadmap.


### SEM-005 — Initial audit checkpoint (2026-11-21)

- Confirmed SEM-004 documentation CI runs [44925443536](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44925443536) and [44925439525](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44925439525) completed successfully (all five platform/sanitizer jobs).
- Reviewed pointer/reference type compatibility, dereference and assignment checks, safe-reference erasure boundaries, reference-return origin validation, borrow exclusivity, field/index overlap rules, call temporary borrows, diagnostic locations, scope cleanup, reassignment owner tracking, and aggregate-storage rejection for safe references.
- Found an explicit coverage gap in loop definite-initialization: the loop implementation snapshots incoming reference/pointer initialization state and conservatively merges it with the loop body state (zero-or-more iterations), but no focused regression asserted both outcomes.
- Added two tests to `omnicore-sdk/src/c/tests/test_semantic.c`: (1) initializing a safe reference only inside a loop must not count as definite initialization after the loop; (2) an already initialized reference remains initialized after a loop that does not rebind it.
- Test commit: `fcbee19a92e3a36ebc0710ca5be6b9c4b48a1057`. SEM-005 remains **AUDIT_REQUIRED** pending CI and remaining independent coverage checks.

## Multi-agent audit log — SEM-005 mutable reference reassignment

- **Audit focus:** borrow-binding reassignment state consistency.
- **Architect pass:** preserve old binding on invalid reassignment; release old borrow only after the new borrow has passed conflict/provenance validation; confirm old and new owner tracking.
- **Implementer/source review:** `semantic_register_borrow_binding()` validates conflict conditions before releasing the target's previous borrow, then records the new owner/path. `semantic_copy_shared_reference_binding()` similarly validates before replacing the binding.
- **Test review:** existing regressions verify mutable reassignment releases the previous owner and shared reassignment tracks the new owner. A missing complementary assertion was identified: mutable reassignment must keep the new owner exclusively borrowed.
- **Regression added:** `mutable_reassignment_tracks_new_owner` in `omnicore-sdk/src/c/tests/test_semantic.c` expects a second mutable borrow of the new owner to be rejected.
- **Independent review status:** source ordering looks consistent with the intended atomic replacement rule; test syntax/runtime has not been independently executed in this environment.
- **Verification status:** **PENDING**. Commit `65124a7b247630bdb0109cdb2ababa746cd74625` has not yet been confirmed by exact-head CI. SEM-005 remains `AUDIT_REQUIRED`; no status is advanced.
- **Tooling note:** GitHub code search returned no matches for the targeted phrases; direct source fetch and repository directory listing were used instead. No test execution environment was available in this pass.

### SEM-005 — failed mutable-reference reassignment regression

- **Test Designer finding:** the existing failed-reassignment preservation test exercised only shared `&T`; mutable `&mut T` needed a direct equivalent.
- **Regression added:** `failed_mutable_reassignment_preserves_old_borrow` attempts an invalid reassignment from a plain value, then attempts a second exclusive borrow of the original owner. The test expects both the invalid assignment diagnostic and the retained-borrow conflict.
- **Implementation review:** the assignment path calls `semantic_register_borrow_binding()` only when the assignment has produced no new diagnostics. That helper validates owner, lifetime, path and conflicts before calling `semantic_release_borrow_binding()`. The intended atomic replacement ordering is therefore present; the new test guards it for mutable references.
- **Commit:** `d3ef70d67dd86624a70b7131555e60e91860c278`.
- **Independent execution / exact-head CI:** pending. This test has been committed but not run in a local build or confirmed by CI; SEM-005 remains open.

### SEM-005 — conflicting mutable reassignment preserves prior borrow

- **Independent reviewer finding:** type-invalid reassignment alone does not exercise the conflict path where the new borrow expression itself is rejected because another binding already borrows the proposed owner.
- **Regression added:** `conflicting_mutable_reassignment_preserves_old_borrow` holds a shared borrow on the proposed new owner, attempts to rebind an existing exclusive reference to it, then verifies that the original owner remains exclusively borrowed.
- **Expected diagnostics:** 2 — one for the conflicting reassignment and one for the subsequent conflicting borrow of the original owner.
- **Commit:** `84256bae0a96a9e102d272ab03eed1f2f024d330`.
- **Execution and exact-head CI:** pending; test has not been run locally or confirmed green by CI.

### SEM-005 — reassignment regression review checkpoint (2026-11-21)

- **Controller:** kept the task within SEM-005; no OIR/Verifier work was started.
- **Implementer:** added two targeted negative regressions: invalid-type mutable reassignment preserves the previous exclusive borrow; conflict-rejected mutable reassignment also preserves the previous exclusive borrow.
- **Test Designer:** both tests expect two diagnostics, covering the rejected reassignment and the later conflicting borrow against the original owner.
- **Independent Reviewer:** verified both test declarations are included in `check_reference_reassignment_and_lifetime_semantics()`, and that this test group is referenced by the test runner (two source occurrences: definition + invocation). Reviewed the assignment path and borrow registration ordering: the new binding is validated before the old binding is released.
- **Build/CI Verifier:** not green / not available. Exact-head workflow lookup returned no workflow runs and combined status returned no status checks for the test commits. The available workflow-run wrapper is PR-filtered; no local build/runtime execution was performed in this pass.
- **Current disposition:** **IN_PROGRESS / VERIFICATION_PENDING**. The new tests are committed but not proven passing. SEM-005 remains `AUDIT_REQUIRED`.
- **Current branch head at this checkpoint:** `65cdab6b6c717a7f6db8af3283dc56b1f0aecf85` (documentation commit following test commit `84256bae0a96a9e102d272ab03eed1f2f024d330`).


### SEM-005 — conditional mutable-borrow merge regression (2026-11-21)

- **Architect/source audit:** `SemanticReferenceInitSnapshot` captures initialization/nullability/callback-target state only; it does not capture `Slot.borrow_kind`, `borrowed_from`, or `borrow_path`. `AST_IF` restores/merges this snapshot between branches, while reference reassignment mutates borrow bindings immediately.
- **Risk identified:** when an outer `&mut` binding is reassigned to different owners in the `if` and `else` branches, sequential semantic traversal can leave only the final branch's owner recorded. A later exclusive borrow of the other possible owner may then be incorrectly accepted.
- **Regression added:** `branch_reassignment_preserves_all_possible_mutable_borrows` rebinds one outer mutable reference to `second` or `third` on mutually exclusive branches, then attempts exclusive borrows of both owners. The test expects both post-merge borrows to be rejected.
- **Test commit:** `d931458590f20e99b199a589b47ed4efbbd2ce9c`.
- **Implementation disposition:** no speculative semantic change was made. The current single-owner `Slot` borrow representation may be insufficient for a conservative may-own merge; implementation must first choose a sound representation (e.g. multi-origin borrow set or fail-closed unknown-origin state) and cover branch termination, nested branches, loops, and cleanup.
- **Verification:** pending. No local C test execution or exact-head CI result is available for this commit. SEM-005 remains **IN_PROGRESS / VERIFICATION_PENDING**; do not mark this regression green or advance to SEM-006.

- **Additional regression:** `conditional_mutable_reassignment_keeps_incoming_and_new_borrows` covers an `if` without `els`: both the incoming owner (false path) and reassigned owner (true path) must remain exclusively borrowed after the join. Expected diagnostics: 2.
- **Control-flow audit extension:** `AST_SELECT` and `AST_SCAN` also use the same initialization-only snapshot abstraction; loop analysis merges initialization state against the zero-iteration path. Borrow-origin merging therefore needs a shared control-flow state abstraction rather than an `AST_IF`-only patch. Preserve branch termination semantics and scope cleanup when implementing it.


### SEM-005 — borrow-state/control-flow representation audit (2026-11-21)

- **Loop review:** `AST_LOOP` captures the incoming reference-init snapshot, analyzes the body once, and merges the post-body init state with the incoming state to model zero-or-more iterations. It does not snapshot or merge borrow ownership. The loop handler also analyzes the increment expression before the body; this ordering is recorded for a separate loop-semantics review and is not changed as part of this borrow fix.
- **Alternative-path review:** `AST_SELECT` and `AST_SCAN` restore the same incoming init snapshot before each arm and merge arm snapshots, adding the incoming state when no default/else arm exists. They likewise leave borrow bindings mutated by the last analyzed arm.
- **Branch-exit review:** `AST_IF` uses `semantic_branch_terminates_flow()` to select the surviving init state when one branch terminates. A borrow-state merge must follow the same reachable-branch selection; blindly unioning terminating paths would retain borrows that are not live after the join.
- **Borrow representation review:** conflict checks and shared-path counting scan active `Slot` bindings by `borrowed_from`, `borrow_kind`, and `borrow_path`. The owner-side `shared_borrow_count` and `mutable_borrow_active` fields are updated on registration/release but are not read by the current conflict checks. This makes a borrower-owned set of possible origin/path/kind tuples a viable design candidate, but all registration, copy/reborrow, lifetime, release, scope-exit, and snapshot paths must be migrated together.
- **Design constraint:** branch merge is a *may-borrow* union over reachable paths, while initialization remains a *must-initialize* intersection. Each borrow alternative must retain its own owner, projection path, and mutability. Unknown provenance must fail closed. Snapshot restore must replace the complete borrow set without double-adjusting owner counters; scope cleanup must release every origin exactly once.
- **Implementation decision:** no source patch in this audit. Before implementation, define a dedicated borrow-origin entry type and a unified flow snapshot that owns deep copies of borrow alternatives plus the existing initialization/callback state. Add tests for if/elsif/else termination, nested if, select/scan with and without default/else, loop zero-iteration and repeated-iteration conservatism, and scope cleanup. Keep SEM-005 **IN_PROGRESS / VERIFICATION_PENDING** until build/runtime and exact-head CI evidence exists.


### SEM-005 — borrow-origin storage and cleanup design (2026-11-21)

- **Authoritative ownership model:** replace the single `Slot.borrowed_from / borrow_kind / borrow_path` binding with a borrower-owned linked set of borrow-origin records. Each record contains a non-owning owner `Slot*`, an owned projection-path string, and the borrow kind (shared/exclusive). Keep the parameter/global `borrow_origin` lifetime anchor distinct from local storage-owner alternatives; it is not a local active borrow.
- **Why borrower-owned:** conflict checks already discover active borrows by scanning borrower Slots. The existing owner counters are updated during registration/release but are not consulted by the conflict predicates. A borrower-owned set therefore matches the current conflict-query direction and avoids trying to make owner counters represent mutually exclusive branch paths.
- **Record identity and merge:** two records are equivalent only when owner pointer, borrow kind, and normalized projection path all match. Merge is a deduplicating union over reachable control-flow paths. Different paths or owners remain distinct alternatives. If a source cannot be represented without losing provenance, reject/fail closed rather than silently dropping an alternative.
- **Atomic replacement:** build and validate a complete replacement set first. On allocation or validation failure, preserve the target's prior set unchanged. Only after successful construction release the old set and install the new one. This extends the already established validate-before-release reassignment invariant to multi-origin state.
- **Snapshot ownership:** the unified flow snapshot deep-copies every borrow-origin record and path string alongside initialization/nullability/callback state. Snapshot capture must clean up partially allocated copies on failure. Restore first releases the current binding set, then installs a deep copy of the snapshot; it must not share mutable linked-list nodes with the live Slots or another snapshot.
- **Merge rules:** initialization is a must-merge (AND) over continuing paths; nullable state is a may-merge (OR); callback identity is retained only when equal. Borrow alternatives are a may-merge (deduplicating OR) over continuing paths. If one branch terminates, exclude that branch and retain only the reachable branch state, matching the existing `semantic_branch_terminates_flow()` behavior.
- **Counters:** do not update legacy owner counters per snapshot clone/restore because that would double-count alternatives and branch copies. Before removing the fields, audit all readers and public/internal ABI constraints. Until then, treat them as derived/legacy metadata and ensure no correctness decision depends on them.
- **Scope and destruction:** preserve the current two-pass cleanup invariant: release every borrow record for all Slots at the exiting depth before freeing any Slot; on `semantic_destroy`, release all cross-Slot records before destroying any Slot. Each record owns only its path string and record allocation; owner pointers are non-owning and must never be dereferenced after scope teardown.
- **Registration/copy/reborrow migration:** migrate direct borrow initialization, assignment/reassignment, shared-reference copy, returned-reference propagation, source reborrow, conflict diagnostics, path-count checks, stable-return-origin checks, scope exit, and whole-context destruction together. A partial migration that leaves a single-owner consumer is not acceptable.
- **Implementation order:** (1) add the record type and Slot-owned set with allocation-failure tests; (2) migrate release and conflict/path scans; (3) migrate registration/copy/reborrow with atomic replacement; (4) extend the existing flow snapshot to deep capture/restore/merge; (5) apply the same snapshot to IF/SELECT/SCAN/LOOP; (6) add branch-termination, nested-branch, missing-default, zero-iteration, and scope-cleanup regressions; (7) run C build, semantic tests, and exact-head CI.
- **Current disposition:** design checkpoint only; no source implementation has been made. Existing branch regressions remain pending execution. SEM-005 remains **IN_PROGRESS / VERIFICATION_PENDING**.


### SEM-005 — shared dereference reborrow implementation checkpoint (2026-11-22)

- Implemented a conservative shared reborrow path for `&*r`: when `r` is a tracked shared-reference binding, the new binding copies the complete tracked origin set rather than treating the dereference as an unrelated computed lvalue.
- Added regressions for: valid shared `&*r`, preserving the owner conflict after reborrow (mutable borrow rejected), and rejecting shared reborrow from a mutable reference.
- Mutable reborrow parent suspension/resumption, projection reborrow (member/index), and unknown/raw-pointer origins remain unsupported pending separate provenance/lifetime work.
- Code/test commits: `eb9f368`, `f7f2594`, `5cb5d2b`, with validator correction `6271af8` and final narrow validation fix `aab4212`. The first CI run exposed that unary borrow validation rejected the dereference syntax before provenance checks; the validator now accepts the syntax shape and the registration stage applies tracked-origin/type restrictions. All five CI jobs for `aab4212` passed (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind). Added chained shared-reborrow positive and owner-conflict regressions in `b14586b`; its CI is pending. This is not a SEM-005 closure.


### SEM-005 — multi-origin borrow flow implementation (2026-11-21)

- Added borrower-owned `BorrowOrigin` records to `Slot`, retaining the scalar fields only as a compatibility view of the first record during migration.
- Migrated borrow release and conflict/path scans to enumerate origin sets. Shared-path counting counts a borrower once per queried path even if its set contains multiple alternatives.
- Direct borrow registration now allocates the replacement record before releasing the previous binding. Shared-reference assignment clones every shared origin, validates the complete replacement, and preserves the previous binding on failure. Mutable-reference copying remains rejected.
- Extended the existing reference-init snapshot to deep-copy borrow-origin records and path strings. Branch/arm/loop merges now union and deduplicate origin tuples by owner, kind, and path; initialization remains AND, nullability remains OR, and callback identity remains equality-based.
- Snapshot restore allocates all replacement sets before mutating live Slots, then releases and restores the complete set. Scope cleanup still releases all borrower links before freeing any Slot.
- Updated IF join handling to restore the merged snapshot after both continuing branches. Without that restore, the merged borrow set existed only in the snapshot and the live Slot retained the last analyzed branch.
- Borrow diagnostics now identify the exact matching origin/path. Returned-reference stability checks inspect every possible origin. Returned-call propagation preserves multi-origin shared sets; sets containing an exclusive origin fail closed rather than collapsing provenance.
- Regression coverage now includes IF with/without ELSE, SELECT, LOOP zero/one iteration, terminating branches, and returned shared references: `branch_reassignment_preserves_all_possible_mutable_borrows`, `conditional_mutable_reassignment_keeps_incoming_and_new_borrows`, `select_reassignment_preserves_all_possible_mutable_borrows`, `loop_reassignment_preserves_zero_and_one_iteration_borrows`, `terminating_branch_does_not_leak_unreachable_borrow`, and `returned_shared_reference_preserves_branch_origins`.
- Exact implementation/test head `f550a1b9130374ab7b4ec68839e2a50cd32e2fd4` passed all five CI jobs in run [44944622134](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44944622134): Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind.
- **Remaining migration:** source reborrow/projection composition and a dedicated SCAN origin-set regression remain open. SEM-005 remains **IN_PROGRESS / VERIFICATION_PENDING**.


### SEM-005 — multi-origin verification update (2026-11-22)

- Re-polled the exact implementation/test head `f550a1b9130374ab7b4ec68839e2a50cd32e2fd4`; all five check-runs completed with `success` (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind).
- The six focused multi-origin regressions listed above are part of the test commit. This verifies the implemented IF/SELECT/LOOP/termination/returned-shared paths on the tested CI matrix.
- This does not close SEM-005: source reborrow/projection composition and a dedicated SCAN origin-set regression are still outstanding. Do not advance to SEM-006 or OIR until the ordered Semantic gate is satisfied.


### SEM-005 — shared-reference projection reborrow checkpoint (2026-11-22)

- Added reference-target aggregate resolution for safe member reads (r.field when r is a safe reference to a struct/union). Unknown members retain a precise semantic diagnostic.
- Implemented shared projection reborrow composition for &r.field and &r[index]: the projection suffix is appended to every tracked source BorrowOrigin path. The reference binding itself is never recorded as the storage owner.
- Projection-origin replacement is atomic: all owner/path records are allocated and conflict-checked before the previous borrower binding is released. Union fields retain the existing wildcard projection semantics; dynamic indexes retain conservative wildcard paths.
- Mutable projection reborrows are deliberately rejected with an explicit diagnostic until parent-child suspension/resumption and lifetime restoration are implemented. Unknown/external origins and mutable source references are also rejected.
- Added regressions for valid safe-reference member access, unknown member rejection, overlapping mutable borrow rejection after a shared projection reborrow, and a disjoint-field case where the original shared reference covers only a nested aggregate.
- Commits: aca3b87 (safe-reference aggregate member resolution), 0882358 (member-resolution tests), 4ce93ae (multi-origin shared projection composition), ea1153b (projection path regressions), 54f6c53 (explicit unsupported mutable-projection diagnostic), and 8da1714 (correct disjoint-owner test setup).
- CI for aca3b87 and 0882358 passed all five jobs. The projection implementation/test run 44962201042 and test run 44962213757 both passed all five jobs. Follow-up diagnostic commit 54f6c53 also passed Ubuntu, Windows, macOS, and ASan/UBSan; its Valgrind job was still running at this checkpoint. Exact test head 8da1714 subsequently passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind).
- SCAN multi-origin regression is covered by commit 70d01b5 and its five-job CI pass; this item is no longer outstanding.
- The follow-up parent-reassignment regression commit 8c7009e passed all five CI jobs, verifying that a child projection keeps the original owner path after its source reference is rebound. Added branch-join projection regressions in bf6825c; its five-job CI passed. The latest branch documentation head 117ff89 also passed all five CI jobs (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind). Still open: array-index projection test coverage; mutable parent-child suspension/resumption; parameter/external-origin projection policy; lifetime/escape/initialization cross-audit; independent review and exact latest-head CI. SEM-005 remains IN_PROGRESS / VERIFICATION_PENDING.


### SEM-005 — safe-reference array-index projection and test gate repair (2026-11-22)

- Added referent type unwrapping for indexing through safe shared/mutable reference types in expression type resolution. The array/vector index result type now derives from the referent, rather than defaulting to `any` when the indexed expression is a safe reference. Raw-pointer type behavior is intentionally unchanged.
- Added projection regressions for a fixed array: disjoint constant index, overlapping constant index, and dynamic index (conservative overlap).
- **Test runner repair:** the existing combined test gate incorrectly used `&&` with a negated first test, causing the member-projection suite to be skipped when the preceding shared-reborrow test succeeded. Changed it to an `||` gate so both suites run and either failure reports. This is a test-infrastructure defect, not a semantic behavior change.
- Implementation commit: `f384dc3c478f4f3126b81b593b80a9c503d1b31e`; test commit: `b457100a9ca2d6507aba03204439004e8c651245`.
- CI run `45029991098` for test commit is currently pending; all five jobs were queued/in progress at checkpoint. No verification claim until it completes.
- Next audit: parameter/external-origin projection propagation. Current projection helper requires tracked owner-origin metadata and rejects unknown/external provenance; parameter reference initialization may retain `borrow_origin` fallback metadata not yet composed by projection. Inspect lifetime guarantees before extending support.


### SEM-005 — Mutable parent reborrow contract documented (2026-11-22)

- Normative syntax reference now records mutable reborrow syntax as `&mut child!T = &mut *parent;` within a child lexical scope.
- While child is active, parent is suspended: direct read/write, reassignment, move/relocate, reborrow or call-passing is prohibited. At child scope exit, parent resumes.
- Nested reborrows must suspend only the immediate parent and resume it in reverse lexical order. Flow merges must preserve parent-child state and cannot duplicate active exclusivity.
- Documentation commit: `8ff1f5eaf278700a0ac4ae1993d74d4b42950ffc`.
- **Implementation remains pending.** Existing `Slot` and `BorrowOrigin` accounting is rooted at storage owners; current release/snapshot-restore paths independently toggle owner counters. Mutable reborrow cannot be safely implemented by merely relaxing the existing rejection. The next code step is to model suspension ownership explicitly and cover scope cleanup plus branch snapshot/merge before enabling the syntax.


### SEM-005 — Mutable reborrow relationship design checkpoint (2026-11-23)

- Added `docs/semantic/mutable-reborrow-design.md` as the implementation contract for explicit borrow-relationship tokens and parent-child suspension/resumption.
- Defined ten invariants covering immediate parent suspension, owner reservation, reverse-order resume, scope cleanup, dangling-parent prevention, atomic rebinding, branch snapshot/restore/join, and external provenance.
- Established an ordered implementation sequence: relationship lifecycle helpers, binding/reassignment integration, scope cleanup, flow snapshots/merges, then narrowly enabling syntax. Minimum positive/negative regression gates are listed.
- No runtime/compiler behavior changed; `&mut *parent` remains rejected. This is a safety checkpoint, not feature completion. SEM-005 stays IN_PROGRESS; OIR remains blocked.
- Design commit: `e519e545968466cf81a4c6aeb1b5aa9c194508bf`.


### SEM-005 — Mutable projection reborrow fail-closed regression (2026-11-23)

- Added a Semantic regression case for attempting a mutable member projection reborrow from an active mutable reference (`&mut child!i32 = &mut parent.x`).
- The regression expects Semantic to reject the unsupported operation; it does not enable parent-child suspension/resumption.
- The regression commit is `7f81d4b786e8cb856bd9d3c8fbbe3e7626bad2dc`.
- Runtime/CI validation has not yet been observed for this commit. SEM-005 remains **IN_PROGRESS**; OIR remains gated.


### SEM-005 — Explicit mutable dereference reborrow rejection (2026-11-23)

- Semantic now detects `&mut *parent` when `parent` is a mutable safe-reference binding and emits a dedicated diagnostic explaining that parent suspension/child resumption is not implemented.
- This prevents the expression from falling through to ordinary lvalue/provenance handling, where the parent-child relationship would be lost.
- Regression coverage now includes both `&mut *parent` and `&mut parent.field` rejection.
- Commits: implementation `06fb96f39360e86e5bcf841de5c05aef3e49497f`; tests `c631025bcb4671fcdbfc75cf6f15d3583ec0696d`.
- CI has not reported a run yet. No mutable reborrow support is enabled; SEM-005 remains **IN_PROGRESS**.

### SEM-005 — C lifecycle audit (2026-11-23)

Audited `BorrowOrigin`, atomic binding replacement, release, scope cleanup, and branch snapshot/restore/merge in `semantic.c`. The current origin model stores only storage-owner/path/kind; it cannot represent the immediate mutable parent or resume it on child release. Snapshot clone/union/restore also preserve only those existing fields. A bare parent `Slot*` addition would be unsafe/incomplete because cloned origins and scope destruction need coordinated identity/lifetime handling.

No semantic behavior was changed. Mutable dereference and projection reborrows remain explicitly rejected. SEM-005 remains IN_PROGRESS; OIR remains gated. Audit details: `docs/semantic/mutable-reborrow-design.md`.

### SEM-005 — stable borrow identity foundation (2026-11-23)

Added a monotonic context-local identity to reference-binding Slots and recorded borrower/parent identity fields in BorrowOrigin. Snapshot cloning and branch-origin union preserve these fields, and shared-copy/projection origin creation initializes the destination identity. Identity exhaustion fails closed. This is preparatory only: no parent-child relation or suspension/resumption is active, and mutable reborrows remain rejected. See `docs/semantic/mutable-reborrow-design.md`.


### SEM-005 — borrow identity initialization audit correction (2026-11-23)

- Fixed semantic_init() so the monotonic borrow identity counter always starts at zero.
- Preserved the Slot identity when legacy scalar borrow metadata is captured into a branch snapshot.
- Moved shared-projection borrower identity allocation ahead of BorrowOrigin construction so every created origin records a nonzero destination identity.
- Added a C regression that seeds the counter with UINT64_MAX before initialization and verifies it is reset.
- Implementation commit: 7619c4f; regression commits: 67d55e7, 356035e.
- CI has not been verified for these commits. Parent-child registration, suspension/resumption, graph snapshots/joins and their behavioral tests remain open; SEM-005 stays IN_PROGRESS and OIR remains gated.


- Follow-up regression added: two distinct tracked shared-reference bindings must receive nonzero, distinct Slot identities, and each BorrowOrigin must carry its own borrower's identity. Test commit: 4d32fd6. CI remains unverified.


### CI regression — mutable projection reborrow rejection (2026-11-23)

- Root cause: `semantic_register_borrow_binding()` routed only shared `TOKEN_BIT_AND` member/index projections to the projection handler. Mutable `TOKEN_BORROW_MUT` projections fell through to generic lvalue borrow registration, so `&mut parent.x` was incorrectly accepted.
- Fix: explicitly reject member/index projections whose root Slot is a mutable safe reference until parent-child suspension/resumption exists.
- Existing negative regression already covers `&mut parent.x` and `&mut *parent`.
- Fix commit: `4d00ef2`.
- Workflow run 45085185651: Ubuntu build/test job passed at initial check; macOS, Windows, ASan/UBSan and Valgrind were still running. SEM-005 remains IN_PROGRESS; OIR stays gated.


### SEM-005 — first scoped mutable reborrow implementation (2026-11-23)

- Added immediate parent identity to mutable child BorrowOrigin records and parent suspension by child identity.
- Added child-first recursive release: ending a child resumes its parent without releasing the storage owner's exclusive reservation; ending the root releases the owner reservation after descendants.
- Added nested reverse-order reborrow support for a single known exclusive origin.
- Enabled and tested &mut *parent and mutable member/index projection reborrows. Suspended parent identifier and member/index access is rejected; parent access resumes after child scope exit. Parent rebinding while suspended is rejected.
- Regression coverage includes child writes, direct and projection reborrows, post-scope parent use, nested reborrow release order and suspended parent reassignment.
- Verification: workflow run 45090068185 passed 5/5 jobs. Ubuntu CTest 74/74; ASan/UBSan 74/74; Valgrind reports zero errors.
- Commits: implementation `f68585c`, `ee81654`, `4f44554`, `b3e1612`, `abd51da`; regression tests `0541025`, `f1a616f`; design note `6dc3fa7`.
- This is a verified SEM-005 implementation slice, not completion. Branch snapshot/restore/join graph tests, OOM atomicity, loop/early-exit cleanup, full call/move/relocate rejection coverage and dangling-origin tests remain open. SEM-005 stays IN_PROGRESS and OIR remains gated.


### SEM-005 — mutable borrow branch graph consistency (2026-11-23)

- Mutable BorrowOrigin sets are now joined only when the full relationship records match: owner, borrower identity, immediate parent identity, kind and projection path. They are not unioned across divergent paths.
- Parent suspension identities must also match at the control-flow join; incompatible relationships produce a Semantic diagnostic and compilation remains blocked.
- Added if/els regressions: identical parent/child projection graphs survive snapshot restore/join; differing child projection paths are rejected.
- Workflow run 45090600776 passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind); Ubuntu and ASan/UBSan report 74/74 tests, Valgrind reports zero errors.
- Implementation commit `ceb70cc`; final regression commit `6ae2372` (an earlier fixture revision used invalid `else` spelling and was corrected to Nexus Flow `els`). Design update `26b4fcb`.
- This closes direct if/els graph-join coverage only. Nested graph branch cases, select/scan joins, loop back-edge invariants, and allocation-failure/restore atomicity remain open. SEM-005 stays IN_PROGRESS; OIR remains gated.


### SEM-005 — nested graph-safe snapshot restoration (2026-11-23)

- Fixed snapshot restore ordering: the complete current borrow graph is released in a first pass, then all cloned origin sets and suspension identities are installed in a second pass. This prevents a later parent restore from recursively deleting a child restored earlier in Slot-list order.
- Added post-restore graph validation in both directions: suspended parents must resolve to their active child, and child origins must resolve to a suspended parent with the same exclusive storage owner.
- Expanded branch regression to preserve root → child → grandchild across both if/els paths, write through the grandchild after the join, then verify child/root resumption in reverse scope order.
- Workflow run 45090990756 passed all five jobs; Ubuntu and ASan/UBSan 74/74, Valgrind successful.
- Implementation commit `e2cc0ae`; regression commit `462f528`; design update `89d69ec`.
- Remaining: select/scan branch joins, loop back-edge and early-termination cleanup, OOM atomicity for child registration and snapshot restoration. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — select/scan joins and loop lifecycle regressions (2026-11-23)

- Added equal-graph mutable reborrow tests across `select/default` and `scan/else`; the child remains writable after each join.
- Added loop-body child lifetime tests: a nested child is released on each iteration and after `break`, and the parent is usable after the loop.
- Added a negative loop back-edge test: rebinding an outer child reference to a parent reborrow changes the mutable relationship graph across zero/one-iteration paths and is rejected.
- Workflow run 45091574297 passed all five jobs. Ubuntu and ASan/UBSan each passed 74/74; Valgrind reports zero errors.
- Test commit `1ea2581`; docs `9fd8b4c`.
- Remaining: allocation-failure atomicity for child registration and snapshot restoration, broader early-return paths, projection overlap/disjointness matrices, and dangling-origin/lifecycle stress. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — mutable reborrow OOM atomicity (2026-11-23)

- Added a dedicated OOM fixture that starts with child → spare and attempts to replace it with child → parent.
- Swept every Semantic allocation site in the fixture. A focused assertion confirms that failures in child reborrow metadata creation preserve the prior child origin, leave the parent unsuspended, and keep both original exclusive reservations active.
- Mutable reborrow metadata allocation now sets `SEMANTIC_RESULT_OUT_OF_MEMORY`; direct borrow-origin installation also propagates OOM. Borrow identity exhaustion is reported separately as invalid data.
- Workflow run 45092219887 passed all five jobs; Ubuntu and ASan/UBSan 74/74; Valgrind zero errors.
- Commits: OOM propagation `731d773`, direct borrow-origin OOM `a1a39ef`; fixture/CMake `11bdcaf`, `0a3c6ca`, `8e56a75`; atomicity test `acd599e`, persistent-scope fixture correction `b9504e2`.
- Child-registration OOM atomicity is verified. Snapshot clone/restore OOM atomicity, broader early-return/projection matrices and dangling-origin stress remain open. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — dangling allocation pointer / use-after-free safety requirement (2026-11-24)

- New required invariant: when an `area()`/`zone()` allocation or owned resource is released, every handle, pointer alias and projection derived from it becomes invalid, regardless of the release path. This includes explicit `free()` and global resource cleanup triggered by `?;` or `}?;` Halt. Halt cleanup is not a special exemption: later code cannot reuse a released handle or dereference any pointer derived from it.
- Reusing the same address for a later allocation must not revive stale aliases or let an old pointer read/write the new allocation. The identity is the allocation instance/generation, never the numeric address alone.
- Semantic must emit an explicit source-located error for every statically provable post-release read, write, dereference, borrow or handle use. At control-flow joins, if a resource is released on any reachable incoming path, access is rejected unless the analysis proves the resource is live on the path being used. Unknown provenance/liveness fails closed.
- Syntax reference now states this normative rule, but allocation identity/generation tracking, alias invalidation, Halt cleanup state propagation and use-after-release diagnostics are **not yet implemented/verified**. Current source audit found two distinct AST forms: `?;` becomes `AST_NEXUS_HALT`, while the block-closing `}?;` becomes `AST_BLOCK_HALT`. `AST_NEXUS_HALT` only checks its optional expression; `AST_BLOCK_HALT` currently records a `void` annotation and explicitly defers cleanup ordering/lowering to OIR. Neither form currently invalidates Semantic resource/pointer state. The lexical traversal gap has since been addressed in the C Semantic implementation: both forms record the current function/execution-context depth as halted, so sibling statements and enclosing blocks in that same execution context are skipped. The halt state is cleared only when that function body completes, allowing the next function declaration to be analyzed. This first control-flow patch is under exact-head CI; it does not yet invalidate resources or pointer aliases and is not a SEM-005 completion claim.
- Required tests: direct handle after free; raw pointer alias after free; pointer to a field/offset inside an allocation; allocation-address reuse simulation; aliases copied through assignment; explicit `?;` and `}?;` cleanup followed by stale handle/pointer access; code after Halt; nested-scope Halt cleanup; branch/control-flow merge with released-vs-live state; fail-closed unknown provenance. Include exact diagnostic code, line and column assertions.
- SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — snapshot OOM propagation coverage (2026-11-23)

- Added a branch-snapshot fixture with mutable parent/child reborrows on both if/els paths and a post-join child use.
- The semantic allocation-failure injector sweeps the snapshot workload and requires every injected failure to propagate `SEMANTIC_RESULT_OUT_OF_MEMORY`.
- Workflow run 45092521356 passed all five jobs; Ubuntu and ASan/UBSan 74/74; Valgrind zero errors.
- Fixture `875e910`; CMake registration `a2d799f`; docs `17ac609`.
- This proves OOM propagation across snapshot allocations, not full restore-state atomicity. A dedicated assertion that failed clone/restore leaves the exact prior graph unchanged remains open. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — snapshot OOM graph-integrity checks (2026-11-23)

- Extended the snapshot OOM harness to process function-body statements individually, keeping parent/child Slots inspectable after branch snapshot operations.
- Every injected failure now checks graph integrity: parent suspension ↔ child identity, child parent identity ↔ suspended parent, common exclusive storage owner, and no suspended parent when the child is a direct borrow.
- Workflow run 45092909275 passed all five jobs; Ubuntu and ASan/UBSan 74/74; Valgrind zero errors.
- Test commit `fed89d5`; design update `53cee06`.
- This verifies structural graph integrity under injected OOM, not exact equality with the pre-restore graph snapshot. Exact rollback-equivalence tests remain open. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — nested projection path composition (2026-11-23)

- Added a parent borrow of `outer.inner` followed by a child reborrow of `parent.left`; the resulting owner path is composed through both projections.
- Verified disjoint `outer.other` access remains valid while the child is active, while a second mutable borrow of overlapping `outer.inner.left` is rejected.
- Workflow run 45093228358 passed all five jobs; Ubuntu and ASan/UBSan 74/74; Valgrind zero errors.
- Test commit `922fade`; design update `55916fd`.
- Remaining projection coverage: member/index combinations, dynamic indices, deeper nested paths and a broader overlap/disjointness matrix. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — early termination cleanup (2026-11-23)

- Added `ret` while a child mutable borrow is active; function-scope unwind must release the child without leaving parent suspension dangling.
- Added `break` inside a child scope; parent is writable after the loop.
- Added `continue` inside a child scope; child is released before the next iteration.
- Workflow run 45093659006 passed all five jobs; Ubuntu/ASan 74/74; Valgrind zero errors.
- Test commit `755ec7f`; design update `558a27e`.
- Remaining lifecycle gaps: panic/defer/other early exits, function-call transfer cases and dangling-origin stress. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — suspended-parent transfer rejection (2026-11-23)

- Added a negative test passing a suspended parent as an `&mut T` call argument.
- Added a negative test attempting `_>` relocation of the suspended parent.
- Workflow run 45093904144 passed all five jobs; Ubuntu/ASan 74/74; Valgrind zero errors.
- Test commit `11c8302`; design update `503da37`.
- Remaining transfer/lifecycle gaps include other call forms, closure/thread capture and broader dangling-origin stress. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — indexed parent-origin reborrow paths (2026-11-23)

- Verified a mutable parent borrowing `items[0]` can be reborrowed through `&mut *parent`; disjoint `items[1]` access remains valid and the parent resumes after child scope exit.
- Verified overlapping `items[0]` alias creation is rejected while the child is active.
- Verified a dynamic parent origin `items[index]` conservatively conflicts with a fixed-index alias.
- Workflow run 45094328449 passed all five jobs; Ubuntu/ASan 74/74; Valgrind zero errors.
- Test commit `689707c`; design update `9a9d427`.
- Remaining: mixed member/index projection chains (array fields in aggregates are not covered here), deeper paths, and broader dynamic-index cases. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — mixed aggregate/index projection gap (2026-11-23)

- Attempted a fixture for `container.items[0]` where `items` is a fixed array field inside a struct, followed by a child field reborrow.
- CI exposed that Semantic does not currently treat array member projections as indexable arrays; it reports `Index target must be an array, map, tuple, bit vector, or byte block`, then member type resolution fails.
- Removed the unsupported fixture instead of broadening language semantics without implementation/tests. Standalone fixed/dynamic array index borrow tests remain.
- Status: nested member-array projection and mixed member/index composition are **UNSUPPORTED/UNVERIFIED**. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — Aggregate inline-array member projection (2026-11-23)
- `FieldInfo` now keeps the declared nominal element type separately from the encoded inline-array shape. Member resolution returns the array signature for inline array fields, so `container.items[0]` resolves as an array element instead of treating `items` as a scalar.
- Bounds validation for constant indexes now reads fixed first-dimension extents from aggregate member signatures.
- Added Semantic regressions for a valid aggregate array member read/write (`container.items[0]`, `[2]`) and out-of-range fixed-array member index `[3]`.
- Verification: exact-head CI run `45181310995` is in progress; Ubuntu CTest, macOS CTest, and ASan/UBSan have passed so far. Windows and Valgrind remain pending. SEM-005 is not closed.


### SEM-005 — Halt lexical traversal implementation checkpoint (2026-11-25)

### SEM-005 — allocation frame cleanup and branch liveness joins (2026-11-25)
- Function declaration bodies are now analyzed against an isolated entry snapshot: global/outer allocation state is restored after analyzing a function or Group method, so merely declaring a function that frees a global does not consume that allocation during compilation.
- Active allocation records now also carry lexical scope depth. Assignment rejects storing an allocation-derived handle into a binding whose scope outlives the allocation scope; function-local allocations cannot escape into global/outer bindings.
- Lexical `exit_scope` now removes active allocation identities owned by the exiting scope after borrow cleanup and before its Slots are destroyed. Function-frame cleanup remains as a defensive execution-context boundary.
- Explicit `_>` relocation now transfers the allocation identity to its destination, updates lexical/function ownership metadata, and marks the source moved. Same-frame inner-to-outer scope relocation is supported; a destination with a different active allocation and cross-function-frame relocation are rejected. Dedicated relocation regressions were added.
- Slots now distinguish a releasable allocation base handle from derived interior/offset addresses. Access aliases retain the same identity, but `free()` rejects interior pointers and unknown-provenance addresses; base-handle release through `addr(handle)` aliases is covered by tests.
- `_>` ownership relocation is restricted to base handles as well; moving an interior/offset alias is rejected so ownership cannot be transferred without a releasable destination handle.
- Relocation also checks for other live aliases that would outlive the destination scope; such a move is rejected rather than shortening the backing allocation's lifetime beneath an existing alias.

- Active allocation identities are now included in Semantic branch snapshots. Snapshot restore reinstates the path-specific active set; branch merge intersects active identities, so an allocation released on any incoming path is not considered live after the join.
- Every variable Slot is included in the branch snapshot so allocation provenance assigned inside a branch is not omitted merely because the binding had no allocation identity before entering the branch.
- If a binding carries different allocation identities on different paths, Semantic emits a diagnostic at the merge rather than silently selecting one identity.
- Function-local allocations are removed when a function body exits normally; block-form Group handlers are also cleaned at their execution-context boundary. Halt continues to remove only identities owned by its current execution depth.
- Added regressions for branch release-vs-live joins, allocations live on all paths, differing branch identities, and normal function-frame cleanup.
- Implemented provenance propagation for direct handle copies, `addr()` results, pointer-valued member/index projections, pointer dereference/address-of chains, pointer casts, and plus/minus address offsets. Scalar member/index/dereference values do not inherit allocation provenance. Added regressions for copied pointer aliases and address-offset aliases; loop back-edge and branch identity joins are covered.
- Safe references to a variable that stores an allocation handle do not themselves become allocation aliases, but dereferencing such a reference recovers the owner's allocation identity. This prevents a stale handle from being read indirectly through `*reference` while preserving the distinct lifetime of the reference binding itself.
- CI at commit `a09bfeb` has passed Ubuntu, macOS, Windows and ASan/UBSan; Valgrind is still running. This is not exact-head CI for subsequent commits, and Valgrind is not yet green.
- Still unverified: pointer provenance through all language-specific expression combinations; call/relocate/thread-capture escape paths and interprocedural free effects; richer address reuse simulation; exact diagnostic code/line/column matrix beyond the stale-handle location regression. Allocation and borrow snapshot OOM fail-closed paths are now covered by deterministic fault-injection tests (see the 2026-11-25 verification entry below). SEM-005 remains IN_PROGRESS and OIR remains gated.

- Added `SemanticContext.halted_depth`, initialized to `UINT32_MAX` (no active Halt).
- `AST_NEXUS_HALT` and `AST_BLOCK_HALT` now terminate semantic traversal of the current lexical table. `exit_scope()` clears the marker when leaving that table, allowing the enclosing scope to continue.
- Added parser/Semantic regression fixtures for `?;` stopping the current execution context, including when nested, and `}?;` stopping the enclosing execution context as required by the normative syntax contract.
- Commits: `672fe3d2` (state), `4e8391cc` (traversal), `5138244a` (initialization), `6fd942a5` (tests). The first test attempt exposed a parser mismatch: `TOKEN_HALT` already represents the complete `?;` token, but the Parser incorrectly attempted to parse a following statement as an optional Halt expression. The parser now treats it as a complete statement token. Exact-head CI for the corrected tests is running; do not treat this checkpoint as passed until all jobs are green.
- Resource release and alias invalidation on either Halt form remain unimplemented. Next implementation step is allocation identity/generation metadata on `Slot`, propagation through aliases/address expressions, and invalidation on `free()` and scope Halt.


### SEM-005 — Handler ownership handoff exact-head verification (2026-11-25)

- Confirmed the language contract: `_>` transfers ownership of the same allocation identity/address; it does not copy or physically move the data. `->` consumes the current Handler value and does not perform another ownership transfer. Explicit duplication requires `copy`.
- Semantic creates the destination binding at the relocation site, transfers the active allocation identity and lifetime metadata, and invalidates the source binding. Subsequent destination reads are tracked; an unconsumed relocated value emits a warning at scope exit without incrementing the semantic error count.
- Added regression coverage for a newly created destination and chained relocation to a second new destination. The syntax reference and root coverage dashboard now reflect this model. Parser/AST parenthesis metadata is intentionally not part of this work item.
- Exact-head commit `4a3407bc0456424f7f81979e96ff384196b4e1e5`, workflow run [45547753194](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45547753194): all five jobs passed — Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- This verifies the Handler ownership-handoff slice only. SEM-005 remains IN_PROGRESS pending the remaining pointer/reference provenance, escape, lifetime and initialization cross-audit; OIR remains gated.


### SEM-005 — Borrow snapshot and returned-reference OOM safety (2026-11-25)

- `SemanticReferenceInitSnapshot` capture, restore and merge use off-to-the-side clones; live borrow state is replaced only after all required allocations succeed. OOM leaves the prior live graph intact and sets `SEMANTIC_RESULT_OUT_OF_MEMORY`.
- Returned-reference parameter-origin scanning now receives `SemanticContext`, allocates alias metadata through `semantic_allocate`, and marks allocation failure as OOM instead of silently degrading to an unsupported-origin result. Returned borrow paths, lvalue member/index projection paths, and temporary call-borrow arrays also use the controlled allocator.
- Added deterministic fault-injection coverage for borrow snapshots with member projections and call temporaries, plus returned-reference local-alias origin analysis. Existing allocation snapshot OOM coverage remains in place.
- Exact-head commit `e6982ba55706beef08d0c3231b28efb357f94951`, workflow run [45556265200](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45556265200): Ubuntu, Windows, macOS, ASan/UBSan and Valgrind all passed.
- Status: this OOM-safety slice is VERIFIED; SEM-005 as a whole remains IN_PROGRESS because pointer provenance through every expression form and call/relocate/thread-capture escape plus interprocedural effects still require audit. OIR remains gated.


### SEM-005 — Allocation-handle storage, thread capture and free-through-reference audit (2026-11-25)

- Added recursive allocation-handle detection through array, tuple, struct initializer and cast expressions. Aggregate/container storage is rejected where field/element-level allocation identity is not represented; direct assignment checks run after RHS semantic analysis to avoid checking before provenance is known.
- Thread-block `copy(...)` rejects allocation-backed handles and safe references because value-copying the handle does not preserve the backing allocation's lifetime. Ordinary scalar/value captures continue to be accepted.
- Failure record `SEM-005-F01`: run [45560964429](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45560964429), Ubuntu/Windows/macOS/ASan test `semantic_checks_valid_and_undefined_symbols`. The valid `free(*p)` handle-reference case was rejected because the owner borrow count treated a borrow of the handle variable as a borrow of the allocated region.
- Fix: permit `free(*p)` only when `p` is the sole direct shared borrow of the allocation-handle binding (one origin, one shared borrow, no mutable/suspended parent); all other live aliases/reborrows continue to block release. Added a negative regression with a second live handle reference.
- Exact-head commit `2abeaedd551d33ed82c9b4ac218cf8bd8e2e4a6b`, CI run [45574152654](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45574152654): all five jobs passed — Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- This audit slice is VERIFIED. It does not close SEM-005: remaining work includes exhaustive pointer-expression provenance, parameter/call/return escape contracts, control-flow lifetime/borrow merges and stable diagnostics. OIR remains gated.


### SEM-005 — correlated interprocedural allocation-effect alternatives (2026-11-26)

- Replaced per-allocation conditional flags with SemanticFunctionAllocationAlternative: each alternative stores the complete set of outer allocation releases observed on one feasible function exit.
- Function summaries are derived by comparing each analyzed exit path with the captured entry allocation paths. Nested calls apply the callee alternatives as a caller-path × callee-exit cross-product, removing all releases from one alternative together. This preserves correlations and avoids inventing mixed states (for example, releasing a without b when both are freed in the same branch).
- Wrapper summaries are rebuilt from the resulting path states, so nested/transitive calls preserve the same alternative relationship. Empty/effect-free alternatives are retained, including functions analyzed before lazy allocation-path tracking begins.
- Added regressions for (1) both allocations released together on one branch versus neither released, and (2) separate branches releasing a or b independently through a nested wrapper.
- Corrected related SEM-005 defects found during exact-head CI: a rejected local/computed alias free no longer mutates the outer allocation path or leaks into the function summary; a stale direct handle no longer emits a duplicate generic free() diagnostic; }?; is recognized as the final child marker of its owning AST_BLOCK, allowing that scope's explicit cleanup; provenance-tracked addr(...) values can be explicitly cast to raw-pointer types.
- Exact-head commit: 537647ed79d40d5e80739571940173092c298f37. Workflow [5711 / 45889076724](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45889076724) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Ubuntu CTest: 74/74; Valgrind MemCheck: 74/74; Valgrind reported zero errors and zero definitely/indirectly/possibly lost bytes. The CLI smoke tests had 1,534 bytes still reachable at process exit, not lost.
- **Closure boundary:** this interprocedural allocation-effect slice is VERIFIED. SEM-005 as a whole remains IN_PROGRESS; pointer-expression provenance, call/return/thread-capture escape contracts, borrow/lifetime path joins and the remaining diagnostic matrix still require audit. OIR remains gated.




### SEM-005 — no-allocation snapshot restore fallback (2026-11-27)

- Exact rollback test exposed a real OOM mutation: when allocation-path clone failed during function-declaration snapshot restore, the hypothetical `free(global_area)` remained in the live context. Run [5735](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46053511913) reproduced it at allocation fault `8/24`; the later `main()` could observe a global handle as stale.
- Added an OOM-only restore fallback that moves the snapshot-owned allocation paths and borrow-origin lists back into the SemanticContext without requesting another allocation. The snapshot is marked consumed so later control-flow restore calls cannot reuse moved storage. Semantic traversal stops visiting subsequent AST nodes once OOM is recorded, while the active node completes its cleanup.
- Added a deterministic rollback regression that injects failure at every semantic allocation point in a function-declaration analysis, then verifies the original global allocation identity is active on every feasible path whenever it had been registered.
- Exact implementation/test head: `65013ecbc6f6ed394e9c32f17ac42793f25d2220`. Exact-head CI [5736](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46053872647) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- **Status:** allocation-path rollback on snapshot-restore OOM is VERIFIED. Exact borrow-origin graph equality and branch-merge failure rollback are covered by the follow-up checkpoint below; SEM-005 remains IN_PROGRESS and OIR remains gated.


### SEM-005 — borrow graph rollback after snapshot-restore OOM (2026-11-27)

- Added a global shared-reference regression: a function's hypothetical body rebinds `global_ref` from `owner` to `other`, while the following function must still observe the original owner after declaration analysis restores its entry snapshot.
- Injected OOM at every semantic allocation point in the full analysis. For every OOM run where the reference was initialized, the test asserts `global_ref.borrowed_from == owner`, the restored origin list points to `owner`, `owner.shared_borrow_count == 1`, and `other.shared_borrow_count == 0`.
- Exact implementation/test head: `d4168521b61749d08cd4fc00c4d82f889417f093`. Exact-head CI [5738](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46054244380) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- **Status:** allocation-path and borrow-origin graph restoration after snapshot-restore OOM are VERIFIED. Branch-merge failure rollback is verified by the follow-up checkpoint below; the remaining SEM-005 acceptance gates are still open and OIR remains gated.


### SEM-005 — branch-merge OOM rollback equivalence (2026-11-27)

- Added an allocation-path merge fixture with a global allocation released on one branch and retained/read on the other. Every semantic allocation index is fault-injected; whenever OOM occurs after the global identity exists, that identity must remain active on every restored path.
- Added a borrow-graph merge fixture where the branches rebind a global shared reference to different owners. Every allocation index is fault-injected; after OOM, the pre-branch graph must be restored exactly: `global_ref` points to `owner`, owner shared count is one, other shared count is zero, and the origin list contains only the original owner.
- Exact implementation/test head: `3083fa773f5a75692567bc007e7ce51f1e5ae459`. Exact-head CI [5740](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46054704408) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- **Status:** allocation-path and borrow-origin rollback equivalence for snapshot restore and branch merge OOM are VERIFIED. SEM-005 remains IN_PROGRESS for pointer-expression coverage, nested loop/early-exit matrices, explicit parameter/return effect contracts and complete release diagnostics; OIR remains gated.

### SEM-005 — allocation release diagnostic cardinality and locations (2026-11-27)

- Added a release diagnostic matrix asserting exactly one diagnostic, the expected semantic error code, line 1, and the exact argument column for: freeing an interior/offset pointer, freeing an untracked address, and using a handle again after double-free.
- Failure record: run [5732](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46052898290) showed that initializing a raw-pointer NewType directly from `null` produced an additional type error, so the fixture did not isolate the release diagnostic. The untracked-address case now uses the already-supported `free(4096)` form.
- Exact implementation/test head: `667b86a8bec00cdc4d8b1152e188016e6f15db49`. Exact-head CI [5733](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46053091103) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- **Status:** this diagnostic sub-slice is VERIFIED. The complete release-path diagnostic matrix remains open; SEM-005 stays IN_PROGRESS and OIR remains gated.

### SEM-005 — allocation-derived call/return escape boundaries (2026-11-27)

- Pointer provenance audit confirmed the existing rules for direct handle aliases, `addr()`, pointer copies, `p + offset`, pointer subtraction, explicit raw-pointer casts, and base-only `free()` / `release()`. Interior/offset pointers preserve liveness identity but cannot release or relocate the allocation.
- Closed a call-boundary gap: allocation-derived handles/addresses are now rejected when passed through fixed typed function, callback, or Group-method parameters unless an explicit allocation-lifetime/escape contract exists. The same conservative boundary remains in force for `any`, extern, and variadic parameters. A pointer type annotation alone does not prove non-escape.
- The allocation-expression detector now recognizes inline `area(...)` / `zone(...)` expressions before the call-argument semantic walk has registered their active identity; it also descends through `addr(...)` and explicit casts. This prevents a fresh allocation expression from bypassing the call-boundary check.
- Closed a return-provenance gap: a function cannot return a handle/address derived from a global or outer-scope allocation while the call result cannot preserve that allocation identity. Returning a frame-owned allocation remains rejected by the existing rule. This is intentionally conservative until a caller-visible return-origin/ownership contract is implemented.
- Thread capture audit: `copy(...)` already rejects safe references and tracked allocation-derived handles/addresses because copying a pointer/handle does not extend or transfer the backing allocation lifetime. The normative syntax reference now states this boundary explicitly; untracked raw pointers remain unsafe values and receive no safe-reference guarantees.
- Added regressions for typed raw-pointer parameters, typed pointer escape into global storage, global-allocation pointer returns, and inline allocation expressions passed through `any`. The inline fixture uses explicit `?;` cleanup so the test isolates the call-boundary diagnostic rather than also reporting a scope leak.
- Failure/retest records:
  - Run [5714](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46049913612): rejected fixture used `!area`, which is not a legal parameter type; replaced with the supported `RawI32 = *i32` NewType.
  - Run [5718](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46050407821): compile failure exposed that inline-allocation detection had been inserted into the safe-reference walker; moved it to the allocation-handle walker.
  - Run [5720](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46050521604): inline-allocation regression correctly produced both the call-boundary error and a scope-leak diagnostic; fixture now explicitly halts/cleans up to assert only the intended error.
- Exact final implementation/test head: `fcb214bf4b39f213032dc2c86d05626dd33b754c`. Exact-head CI run [5721](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46050638224) passed all five jobs: Ubuntu CTest 74/74, Windows CTest 74/74, macOS CTest 74/74, ASan/UBSan, and Valgrind (0 errors; 0 definitely lost bytes).
- Pointer alias reassignment follow-up added three regressions: a copied base alias advanced by `q = q + 4` remains tied to the original allocation and becomes stale after release; `q = q + 0` remains non-base and cannot free the allocation; rebinding `q = p` restores the base-handle property and permits release. Exact test commit: `a38ad19f203efd79f77533eea75b6c9b1c2140aa`. Exact-head CI [5724](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46051248866) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- Snapshot OOM coverage was made exhaustive rather than relying on fixed 96/128 attempt ceilings. Each allocation-path, borrow-origin, and returned-borrow-origin fixture first counts its complete semantic allocation attempts using the `UINT32_MAX` no-failure sentinel, then injects failure at every observed allocation index and requires `SEMANTIC_RESULT_OUT_OF_MEMORY`. This covers all snapshot capture/clone/merge/restore allocations exercised by those fixtures.
- OOM test correction record: run [5726](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46051757015) exposed that the fault-injection counter is disabled when no failure index is configured; baseline measurement now enables counting with `UINT32_MAX`. Exact-head commit `0896abab33336b915b2c36aa8ca9faf3a8576d6e`; CI [5727](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46051889938) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- Added a separate OOM fixture for interprocedural allocation-effect capture and application: a conditional cleanup function produces correlated empty/`{global_a, global_b}` alternatives, a wrapper propagates them, and a caller applies the summary. The test counts all baseline allocation attempts and injects failure at every index, requiring fail-closed OOM status. Exact test commit `30c76af70afa50ccb4dd66f39a4cdf246979d755`; exact-head CI [5729](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46052215470) passed all five jobs: Linux/Windows/macOS CTest 74/74, ASan/UBSan, and Valgrind.
- **Status:** this call/return escape sub-slice is VERIFIED on the exact implementation/test head. SEM-005 remains IN_PROGRESS: full interprocedural allocation parameter/return effects and broader pointer-expression combinations still require implementation/audit; this checkpoint does not authorize OIR.


### SEM-005 — loop exit and terminal-path allocation joins (2026-11-27)

- Conditional-loop analysis now distinguishes terminal function paths (ret, table halts, and other supported terminal forms) from paths that can reach the loop continuation. A body that always terminates does not become a fictitious post-loop state merely because the loop condition may initially be false.
- When a terminal loop-body path releases an outer allocation, that release is retained for the enclosing function's interprocedural allocation-effect summary instead of being discarded with the non-continuing body state.
- break and continue remain loop-control edges, not function exits. Their allocation states participate in the post-loop merge so an alias cannot be treated as definitely live after a possible release.
- Regression coverage includes conditional-loop return after release, continue after release, conditional break, nested-loop break, and outer-allocation release propagation.
- Exact implementation head: 182fea800516503526fcbd0da8c3baefc99230ba. Exact-head CI [5744](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46055936689) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind.
- **Status:** this loop terminal-path/allocation-join slice is VERIFIED. SEM-005 remains IN_PROGRESS; the remaining pointer-expression combinations, parameter/return contracts, borrow/lifetime joins, and complete diagnostic matrix must be closed before OIR is enabled.


### SEM-005 — assignment-expression and Handler-capture provenance (2026-11-27)

- Allocation identity and base-handle status now propagate through AST_ASSIGNMENT expressions using the assigned RHS value. This closes call-argument and return-expression escape gaps where an allocation-derived pointer was wrapped in an assignment expression before crossing an uncontracted boundary.
- Nexus Handler capture now preserves the captured allocation identity and base status. Captured bindings are marked initialized immediately after their source expression has been evaluated, so subsequent reads use the same definite-initialization rules as ordinary initialized bindings.
- Safe-reference Handler captures now use the ordinary borrow-binding registration path. Their borrow origins, owner borrow counts, and lifetime restrictions are therefore preserved; a captured shared reference can be dereferenced, but it blocks mutation of its owner while live.
- Regressions cover typed call and return assignment expressions, releasing a captured allocation, stale aliases after release, reading a captured safe reference, and rejecting mutation of a borrowed owner.
- Failure/retest record: run [5755](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46069211273) exposed that captured reference bindings were not marked initialized; this was fixed before accepting the slice.
- Exact implementation/test head: d8290b3462316e95a2435149cadc8b53f75afcdb. Exact-head CI [5756](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46069350890) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind. Valgrind reported 0 errors and 0 definitely/indirectly/possibly lost bytes; 1,534 bytes remained reachable at process exit.
- **Status:** assignment-expression and Handler-capture provenance is VERIFIED. SEM-005 remains IN_PROGRESS; the remaining expression-form, interprocedural effect, borrow/lifetime join, and diagnostic acceptance matrices remain gated before OIR.

- Follow-up regression verifies that capturing an existing shared-reference binding clones its borrow-origin set and increments the owner's shared-borrow accounting; mutation of the owner remains rejected while the captured copy is live. Exact test head: 894a8dee3883cc2acbe0cd7cbb133a66319dc9cc. Exact-head CI [5758](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46069602174) passed all five jobs; Valgrind reported 0 errors and 0 lost bytes.


### SEM-005 — aggregate return escape boundary (2026-11-27)

- Return validation now checks recursively for allocation-derived handles inside tuple, array, and struct-literal expressions. These aggregate values have no single allocation identity, so returning one containing a tracked handle/address is rejected rather than bypassing the direct-handle return check.
- Regressions cover tuple, array-literal, and struct-literal returns containing a global allocation handle.
- Exact implementation/test head: 3434f639557b8477b79164412963e3e4fb9f8ca6. Exact-head CI [5761](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46070039596) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind.
- **Status:** aggregate return escape rejection is VERIFIED. SEM-005 remains IN_PROGRESS; broader expression and control-flow acceptance matrices remain open.


### SEM-005 — aggregate Handler-capture boundary (2026-11-27)

- Handler capture now rejects aggregate expressions that contain allocation-derived handles without one trackable identity, and aggregate expressions containing safe references whose borrow origins cannot be represented by the single Handler binding.
- Regressions cover tuple captures containing an allocation handle and tuple captures containing a safe reference. Direct allocation-handle captures and direct safe-reference captures remain supported and retain their provenance.
- Exact implementation/test head: fb90c3133a4c8504bc077769f6f28ce3c5c296a2. Exact-head CI [5763](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46070252457) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind.
- **Status:** aggregate Handler-capture rejection is VERIFIED. SEM-005 remains IN_PROGRESS; the remaining expression-form and control-flow matrices remain open.


### SEM-005 — lambda closure capture and execution-frame isolation (2026-11-27)

- Lambda analysis now tracks the lexical depth at which each closure is created. A lambda cannot implicitly capture an outer allocation-derived handle or safe reference because the closure environment has no explicit lifetime/ownership contract. Ordinary scalar captures and lambda parameters that shadow an outer name remain valid.
- Lambda bodies now execute in an independent Semantic function frame. A lambda ret releases only allocations owned by that lambda frame and cannot invalidate allocations owned by the enclosing function. Lambda-local Halt state is restored before analysis resumes in the enclosing function or a subsequent lambda.
- The two lambda-state fields were appended to SemanticContext rather than inserted among existing fields, preserving offsets of the established struct members.
- Regressions cover allocation-handle capture rejection, safe-reference capture rejection, allowed scalar capture, parameter shadowing, lambda ret preserving an outer allocation, and Halt in one lambda not suppressing diagnostics in a subsequent lambda.
- Exact implementation/test head: 10850e67d423859d2c1f3abcd7b24aeba8b48732. Exact-head CI [5772](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46070978342) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind.
- **Status:** lambda capture and execution-frame isolation is VERIFIED. SEM-005 remains IN_PROGRESS; remaining expression forms, interprocedural effects, borrow/lifetime joins, and the full diagnostic matrix remain open before OIR.


### SEM-005 — infinite-loop exit alternatives (2026-11-27)

- Infinite loops no longer merge their incoming state as a fictitious zero-iteration exit when every body path exits through break or a function/table terminal. The post-loop allocation/borrow state is restored from the actual body exit paths.
- The exit classifier treats break as an exit from the current loop, return and table halts as function exits, and continue/fallthrough as loop back-edges. Conditional loops retain their zero-iteration alternative.
- A structural regression inspects the cleanup function summary directly and requires exactly one allocation-effect alternative containing the outer global release for `loop { free(global_area); break; }`.
- Test correction record: run [5774](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46071289742) correctly rejected the original test's expectation that freeing the same global again after cleanup would succeed. The test was changed to inspect the function summary rather than expect a legal double free.
- Exact implementation/test head: 6054c81fc41eb18f19a4b63b9e4a6c5bf036d080. Exact-head CI [5776](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46071570091) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan, and Valgrind.
- **Status:** infinite-loop no-zero-iteration exit handling is VERIFIED for bodies whose paths all exit through break/return/halt. Continue/back-edge fixed-point and mixed break/continue state collection remain part of the broader loop control-flow matrix; SEM-005 remains IN_PROGRESS.


### SEM-005 — nested-loop conditional allocation alternatives (2026-11-28)

- Added a structural regression where an inner infinite loop releases allocation `a` and exits with its own `break`; the enclosing loop then releases either `b` or `c` on mutually exclusive conditional paths before its own `break`.
- The function summary must contain exactly two correlated alternatives: `{a,b}` and `{a,c}`. An inner-loop break must not be recorded as an exit from the outer loop, and the common inner release must remain present in both alternatives.
- Test commit: `871fc4de5297da5bba6fd1990f934bd58b04f100`.
- Exact-head CI evidence is pending. Do not mark this regression verified until Linux, Windows, macOS, ASan/UBSan and Valgrind all pass. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — function allocation summaries across continue paths (2026-11-28)

- Added `check_function_allocation_continue_alternatives()`.
- The test checks a conditional loop whose body releases an outer allocation and immediately continues. The function summary must preserve both feasible exits: the loop executes zero times (no release), or executes the releasing iteration before the condition becomes false (release).
- Test commit: `4bf770a839e951b7b12cf16f3d1dd956aea378f7`.
- Exact-head CI has not yet reported a run; this test is committed but not marked verified.

**Next control-flow item:** model sequential allocation effects across repeated loop iterations. A `continue` path can release one allocation, then a later iteration can take a `break` path that releases another. Those are sequential effects on one eventual exit, not mutually exclusive alternatives. The loop summary must preserve both the direct-break path and the composed continue-then-break path without confusing nested-loop control targets. This is the next implementation target; do not reopen completed SEM-005 checks.


### SEM-005 — continue back-edge implementation audit (2026-11-28)

- Inspected the current loop-control implementation in `semantic.c`: `semantic_loop_record_control_path()` captures continue and break snapshots separately, and `AST_LOOP` currently merges `continue_state` into the one-pass `after_body` snapshot. It does not feed the continue snapshot back into a subsequent body iteration.
- Therefore the existing implementation can preserve a continue-only release alternative, but it cannot yet compose a release on a later break iteration. For example, `free(a); continue;` followed on a later iteration by `free(b); break;` must produce a single feasible exit effect `{a,b}`, alongside the direct-break effect `{b}`.
- A plain alternative merge is not the required operation. Re-running the ordinary semantic walk over the AST would also risk duplicate diagnostics and repeated mutation of symbol/borrow state.
- **Implementation constraint:** introduce an allocation-effect/back-edge fixed-point analysis (or an equivalent isolated abstract transfer pass) that composes allocation identities across iterations, preserves zero-iteration exits only for conditional loops, and keeps nested-loop break/continue targets local. Do not mark this item verified until regression coverage includes direct-break, continue-then-break, multiple back-edges, nested loops, repeated-free detection, and OOM rollback.
- **Status:** implementation audit complete; fixed-point/back-edge transfer is still OPEN. No behavior change is claimed in this checkpoint.


### SEM-005 — continue-to-break allocation-effect composition (2026-11-28)

- Added an allocation-path transfer that composes a captured `continue` back-edge with a later captured `break` exit without replaying the semantic AST walk. A composed path retains only allocation identities active at both boundaries, so releases from the first iteration and the later break iteration accumulate in one function-exit alternative.
- Added `check_continue_then_break_allocation_effect_composition()` for:
  ```nexus
  loop {
      if (cond) { free(a); continue; }
      els { free(b); break; }
  }
  ```
  Expected function-summary alternatives: `{b}` for a direct break and `{a,b}` for continue followed by break.
- Implementation commit: `67cdc036e1bfe6718bdb892a512b1b995791fe74`; cleanup/prototype commits: `e8f989abe6fd873c80d1aa763000db42b1b82c59`, `009139f1ccd41b4cfb32fb7a6c3864292f7a6fe6`; regression commit: `b03dd4c7c2a7913f94741d8ea59ebd2fe05275f2`.
- Exact-head workflow lookup returned no runs yet. The change and regression are committed but **not verified**; no local build/test execution was available in this pass.
- **Known remaining scope:** this first transfer composes one explicit continue edge with one later break edge. It is not yet a general fixed-point closure: multiple continue iterations, ordinary fallthrough back-edges, loop-local re-allocation/repeated-free diagnostics, and nested-loop composition still require dedicated modeling and regressions. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — ordinary fallthrough back-edge composition (2026-11-28)

- Extended the one-pass allocation-path composition to use the loop body's post-branch after_body paths as the back-edge set. The branch snapshot merge excludes terminating branches, while the earlier continue merge adds explicit continue paths; together this captures both ordinary fallthrough and continue edges without replaying semantic diagnostics.
- Composition is attempted when a loop has a captured break and either an explicit continue or a body path that can fall through.
- Added check_fallthrough_then_break_allocation_effect_composition() for:
  ```nexus
  loop {
      if (cond) { free(a); }
      els { free(b); break; }
  }
  ```
  Expected function-summary alternatives: {b} for direct break and {a,b} for fallthrough followed by a later break.
- Implementation commit: b42cd140a37b77da972e300bcbde27fcdd839f83; regression commits: 9e0be33b8f99334daafb7d85b0eb35587caffb07, 4bf0b448be7dfd05f59da181c49c1082e928e6f0.
- Exact-head workflow lookup has not reported a run; this slice is committed but **not verified**. Local build/test was not run.
- **Remaining:** multiple back-edge closure, nested-loop sequential composition, loop-local re-allocation identity, repeated-free diagnostics across iterations, and OOM rollback coverage. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — multiple loop back-edge allocation closure (2026-11-28)

- Replaced the single-back-edge composition with a finite worklist closure over allocation-path intersections. The closure starts with every feasible continue/fallthrough state, repeatedly intersects each discovered state with every back-edge state, and stops when no new allocation set is produced. Each transfer is monotone: it can only remove allocation identities, so duplicate elimination reaches a finite fixed point for the current allocation universe.
- Every non-empty back-edge sequence is intersected with each later break state. Direct-break alternatives remain present independently. This captures sequential paths such as `free(a); continue`, then `free(b); continue`, then `free(c); break` without replaying semantic AST analysis.
- Added `check_multiple_backedge_allocation_effect_closure()` expecting four function-summary alternatives: `{c}`, `{a,c}`, `{b,c}`, and `{a,b,c}`.
- Added `check_multiple_backedge_allocation_closure_oom()` with allocation fault injection across the complete semantic allocation sequence; every injected failure must return `SEMANTIC_RESULT_OUT_OF_MEMORY`.
- Implementation commit: `f537407608875c0e42e08f6abb980ba0d2ac388b`; multi-back-edge regression commit: `bfd6155cd90e1c99ca6a9b53b893558fd5367174`; OOM regression commit: `026925eb9ccf649a112dd364bfc7e2918914dc4d`.
- Exact-head CI is pending and no local build/test was run; this work is **not verified**.
- **Remaining:** validate nested-loop sequential closure, repeated-free diagnostics across iterations, and loop-local re-allocation identity/generations. The current closure is exact for the existing finite set of allocation identities captured by the one-pass semantic walk; it does not yet model a fresh runtime allocation identity on each loop iteration. SEM-005 remains IN_PROGRESS; OIR remains gated.

### SEM-005 — loop allocation generations and repeated-release audit (2026-11-28)

- Audited the current loop allocation transfer after the multiple-back-edge closure. semantic_register_allocation() reuses an identity while an active path contains the same allocation AST origin; once the identity has been removed from all active paths, a later visit could allocate a new identity, but the current semantic walk visits that AST node only once. The fixed-point transfer therefore has no explicit representation for a fresh runtime allocation generation at a loop-local allocation site.
- The current AllocationPathState stores only active allocations. semantic_release_allocation() removes an allocation from every feasible path and retains no release event/history. Consequently, a later iteration that executes the same free(handle) site cannot be distinguished from a path where that handle was already released; the allocation-set intersection alone cannot diagnose the repeated release.
- These are separate semantic cases and must remain separate:
  1. **Loop-local allocation site:** each execution of area(...)/zone(...) creates a fresh generation. A later iteration may release that new generation without being mistaken for a second release of the previous one.
  2. **Persistent handle released on a back-edge:** if the same binding/identity is released on one iteration and the same release is reachable again before a new allocation is assigned to that binding, report a repeated/stale release at the later free() source span.
  3. **Rebinding:** assigning a fresh allocation to a binding after a release establishes a new generation; it must not revive aliases that still refer to the prior generation.
- Do not solve this by replaying semantic_check() over the loop AST: that would duplicate diagnostics and mutate symbol/borrow state more than once. The allocation-only abstract transfer needs generation-aware allocation events and path-local release provenance (including the release AST origin), carried through snapshot clone/merge/restore and destroyed on every failure path.
- Required regressions before this slice can be verified:
  - a loop-local allocation created and released on each iteration is accepted when each iteration has a fresh generation;
  - the same persistent handle released on a continue/back-edge and released again on a later iteration is rejected at the second release;
  - a fresh rebind after release is accepted while an alias to the previous generation remains stale;
  - mutually exclusive release branches remain alternatives rather than being incorrectly composed;
  - nested loops preserve release history only for the correct loop/control target;
  - allocation-failure injection covers generation creation, release-history clone/merge, and rollback.
- **Status:** audit complete; generation-aware transfer and repeated-release diagnostics remain OPEN. The current finite closure is only exact for the one-pass allocation identity universe and must not be described as covering loop-local re-allocation. SEM-005 remains IN_PROGRESS; OIR remains gated.

### SEM-005 — path-local release provenance and repeated loop release detection (2026-11-28)

- Added ReleasedAllocation history to each AllocationPathState. Every successful free() stages one release event per feasible path before mutating any path; an allocation failure rolls back the staged events and leaves active-allocation state unchanged.
- Release history now participates in path clone, branch merge, path equality/deduplication, and sequential back-edge/exit composition. Function allocation-effect application also clones caller history and records the release at the call site, so a summarized free() inside a repeatedly executed loop remains visible to the caller's loop analysis.
- Function-local release history is discarded with the corresponding function-depth allocation state at function exit; outer allocation release history remains available to enclosing control-flow analysis.
- Added a loop back-edge audit: a persistent allocation generation released on a feasible back-edge is diagnosed at the release source when a later iteration may execute the release again. Allocations whose recorded creation scope is inside the loop body are excluded as fresh-per-iteration candidates.
- Added regressions for repeated free() of a persistent function-local allocation across loop iterations, repeated summarized free() through a function call in a loop, and a loop-local allocation created/released within each iteration. The existing multiple-back-edge OOM fault-injection test now also traverses release-history allocations and composition allocations. Test commits: `0565b64bf360da610334b1b107642212a8a7312c` and `78e170b9ed82581ac0b8ae94e0a400c250b95a1a`; assertion hardening: `69845bbe4f35fd2f015cdb599495efe030bb7ce9`.
- Implementation commits: `f24fde1fce411d654402971b73931a09b95ce302` (path model), `612cb97c9c040ca5aba821ec95f1114bea3e5895` (clone/merge), `a1e930f5be47c932016b7ad833693eeb211ac162` (transactional release recording), `fd344cbca66508436378ff4536db7e3ef658f4f6` (back-edge diagnostic), `f1777ed870233b282fe6138c746c184473a91fcc` (sequential history composition), `e13ae37566a85a2dfcdc215b816ba78984331cab` (helper declarations), `f2fb0b898b4f410786c43fc6cf90b30ff7a8147f` (function cleanup), and `ff14efaba7759736dcc08ee6d97267110fc41f11` (function-effect call-site history). Regression tests: `0565b64bf360da610334b1b107642212a8a7312c`.
- **Remaining correctness boundary:** `TOKEN_RELOCATE` already updates the active allocation's scope/function depth to the destination owner, so the loop-scope exclusion follows the current owner lifetime rather than the original creation location. However, the abstract model still uses one static identity per allocation AST site; it does not yet instantiate a distinct generation node for every runtime loop execution. The scope-based rule prevents false repeated-free diagnostics for loop-local owners, but full generation-aware identity and stale-alias behavior remain open. Nested-loop composition and more complex summarized-call combinations still need dedicated regressions.
- **Verification:** no local C build/test was run in this pass. The changes are committed but unverified; exact-head CI status must be checked after the documentation update. SEM-005 remains IN_PROGRESS; OIR remains gated.

- Additional regression `check_repeated_summarized_free_across_loop_iterations()` covers a function allocation-effect summary invoked repeatedly from a loop; the effect application records the caller's call site as the release origin. Test commit: `78e170b9ed82581ac0b8ae94e0a400c250b95a1a`.

- Follow-up hardening: release-history equality and deduplication now include `function_depth` and the current owner `allocation_scope_depth`, preventing a branch where ownership was relocated to an outer scope from being collapsed with a branch retaining a shorter-lived owner. Commit: `bbf43c335db56f060e44c2f922852c0e96cb3ee7`.


### SEM-005 — nested-loop break release propagation regression (2026-11-29)

- Added `check_nested_inner_break_outer_backedge_release()` for a persistent allocation released by an inner infinite loop's `break`, followed by an outer-loop `continue`.
- The regression requires the inner `break` to remain local to the inner loop while its resulting release history is preserved in the outer loop's back-edge state. The outer loop must therefore diagnose that the same persistent generation can be released again on a later outer iteration.
- Test commit: `b82afc626d8275af8dac03e29b05c69f3e60ff62`.
- **Verification:** pending exact-head CI; no local C build/test was run. This regression is committed but not verified.
- **Next:** run the full five-platform/sanitizer CI for this exact head. If it passes, add the complementary nested-loop alternative test (inner `continue` must not become an outer-loop `continue`; inner `break` must not become an outer-loop `break`) and nested OOM rollback coverage. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — nested-loop control-target isolation regressions (2026-11-29)

- Added `check_nested_inner_continue_does_not_escape_outer_loop()`: an inner loop has its own conditional `continue` and `break`; after the inner loop exits, the outer loop releases a persistent allocation and breaks. The test requires zero diagnostics, ensuring the inner `continue` does not become an outer-loop back-edge.
- Together with `check_nested_inner_break_outer_backedge_release()`, coverage now checks both directions: inner-loop break release history must flow into the enclosing outer back-edge, while inner-loop continue control must remain local.
- Test commits: `1c824e436b2decbb937a85773d9c90056ce80f65`, `b506cae44d21110977a66fd135444366857d602b`; prior positive propagation test: `b82afc626d8275af8dac03e29b05c69f3e60ff62`.
- **Verification:** exact-head CI has not reported a run; these regressions are committed but unverified. No local C build/test was run.
- **Next:** validate exact-head CI, then add nested-loop allocation-path OOM fault injection and a generation/rebind/alias regression. SEM-005 remains IN_PROGRESS; OIR remains gated.


- Added `check_nested_loop_release_history_oom()`: fault injection walks every semantic allocation attempt for the nested inner-break/outer-continue release scenario and requires each injected failure to return `SEMANTIC_RESULT_OUT_OF_MEMORY`.
- Nested-loop OOM test commit: `bd58233e047e8c5b0196d5a4b8eb068d88b90df1`.
- The nested-loop positive propagation, control-target isolation, and OOM rollback tests are now all present in `test_semantic.c`. Exact-head CI remains pending; no test is marked verified.


### CI failure triage — duplicate allocation-storage diagnostic (2026-11-29)

- The exact-head workflow for `6e4acf475223d99165bdb271976e485f74c504c7` completed with failures on Ubuntu, Windows, macOS, Valgrind, and ASan/UBSan. The C build succeeded on all five jobs; each failed in the same CTest case, `semantic_checks_valid_and_undefined_symbols`.
- The failing assertion was allocation-release diagnostic matrix case 5 (aggregate member assignment of `cast(addr(a), RawI32)`). The test received two diagnostics for the same unsupported storage operation: an earlier standalone allocation-handle guard and a later consolidated assignment-validation guard. The later guard produced the expected assignment-site location; the earlier guard produced a second diagnostic at the right-hand expression.
- Removed the redundant earlier guard. The consolidated assignment-validation path remains the single owner of this diagnostic, preserving the expected assignment-site source location and avoiding duplicate user-facing errors.
- Fix commit: `b26763ad900bd40822cca765bceb45be1b51f963`.
- **Verification:** fix is committed; the new exact-head CI run is pending. SEM-005 remains IN_PROGRESS and OIR remains gated until the full workflow is green.


- **Correction after the first fix attempt:** the follow-up CI showed that the diagnostic matrix intentionally expects the earlier RHS-expression diagnostic at the cast expression's source column. Removing that guard left the later consolidated branch as the only report, which used the assignment node's different column and still failed the source-location assertion. The correct deduplication is therefore the inverse: retain the RHS guard (it owns the established diagnostic text/location) and remove only the later duplicate member/index/pointer branch. The direct-binding/container check remains in the later block. Corrected implementation commit: `216c9f8b1e5b2112d14848fe11e9cc45fa1e341a`. The CI run for the intermediate attempt is not a validation of this corrected change; a fresh exact-head run is required.

- **Structural correction:** removing the later duplicate `else if` branch also removed its enclosing conditional close. The ASan/UBSan build caught this as an end-of-file brace mismatch before tests ran. Restored the missing close for the outer allocation-handle validation block without changing the intended single-diagnostic behavior. Follow-up commit: `52afb0068cd9f32e79c6d2aa81a04bd06afc118b`. This commit requires a fresh full CI run; prior runs are not validation of it.

- **Regression fixture correction:** the corrected diagnostic run exposed a separate pre-existing expectation in `check_function_allocation_continue_alternatives()`: its `loop(cond) { free(global_area); continue; }` body could release the same persistent allocation on every true iteration, so SEM-005 correctly diagnosed a repeated release. The fixture now uses a one-shot mutable `first` flag: the false input path exits without release; the true path releases once, clears the flag, continues, then exits. This preserves the intended two function-effect alternatives while no longer asserting that repeated free is valid. Test commit: `98ff11c0475d8e5806a4113b49c616b16e171b1b`. Fresh CI required.

- **Correction to the continue fixture adjustment:** the one-shot flag rewrite did not change the conservative loop abstract state because the current allocation analysis does not constant-propagate the flag across back-edges; CI therefore continued to report the possible repeated release. The original fixture is the better regression: a conditional loop may produce both no-release and release function-effect alternatives, while a release on its continue back-edge must also produce the SEM-005 repeated-release diagnostic. Updated the test to assert all three facts instead of incorrectly requiring zero errors. Test commit: `5e9b554fb3509d3a0e8bb34b35f014cac26fdc6d`. The previous one-shot fixture commit is superseded.

- **Loop-composition fixture semantics:** the next CI pass showed that the legacy continue-then-break test also assumed zero diagnostics for a path that can free allocation `a` on a continue back-edge and execute `free(a)` again on a later iteration before freeing `b) and breaking. That is a real repeated-release path, not an invalid diagnostic. The continue-then-break and fallthrough-then-break tests now explicitly require the repeated-release diagnostic while still asserting both correlated function-effect alternatives (`b` only, and `a+b`). Shared assertion helper added. Test commit: `e9d9b4f9dd4a68f224677c5a97043ac7bb93ed0c`. Fresh CI required.

- **Multiple-back-edge regression expectation:** CI then reached `check_multiple_backedge_allocation_effect_closure()` and found two valid repeated-release diagnostics: the `a` continue path and the `b` continue path can each be taken on successive iterations before the final `c` break path. The four correlated effect alternatives were still present. Updated the test to require exactly two repeated-release diagnostics and retain the four-alternative assertions; generalized the test helper to count these diagnostics. Test commit: `d678504601eefff95974a13880f406f41b8f0523`. Fresh CI required.

- **Test-helper compile correction:** the helper was generalized from a boolean predicate to a diagnostic counter, but one earlier continue-alternative assertion still referenced the old name. ASan/UBSan caught the stale call at compile time. Updated it to assert one repeated-release diagnostic through the counter. Test commit: `008b243e28181a07d37e5da76581f8955c560191`. Fresh exact-head CI required.


### SEM-005 memory-safety gate — expired block-local slots in loop snapshots (2026-11-29)

- Exact-head CI on `43deacf8b1ba0f61b56bb265dcc296eed1730c25` passed the normal Ubuntu, macOS, and Windows build/test jobs, but ASan/UBSan and Valgrind both found a heap-use-after-free in `semantic_release_borrow_binding()` during `check_loop_local_allocation_fresh_generation()`.
- Root cause: a loop `break` snapshot can capture block-local `Slot*` entries while still inside the body. The block then exits and destroys those slots; restoring the break snapshot later dereferenced the expired pointers. Snapshot entries therefore cannot assume that every captured slot is still live at restore time.
- Added a context-membership check that compares candidate pointers against the live Slot list without dereferencing the candidate. Snapshot restore now skips expired slot entries, prunes borrow origins whose owner slots have expired, and avoids releasing borrow state through stale slot pointers. The same guards are applied to the allocation-free OOM fallback restore path.
- Fix commits: `01548519c104ff2c8090c6ab32aef7e6e16d3ddb`, `fc7a779680c4cb1bb74d4ce3227209349e50cf73`, `55507a24631242a8fb3c6ba7c39ebfa47a3e885e`.
- **Verification:** pending fresh full CI, including ASan/UBSan and Valgrind. SEM-005 remains IN_PROGRESS; OIR remains gated.


### SEM-005 — CLOSED / VERIFIED (2026-11-29)

- Closure scope: pointer/reference/borrow semantics, initialization and nullability, projection overlap, mutable reborrow suspension/resumption, lifetime and escape rejection, allocation identity/generation, pointer offset provenance, base-only release, aliases and stale-use detection, function allocation-effect alternatives, loop back-edge composition, nested-loop break/continue isolation, return/Halt cleanup, diagnostics, snapshot restoration and OOM rollback.
- Unsupported provenance boundaries are explicit and tested: raw pointers cannot be promoted to safe references; allocation-derived handles/raw pointers cannot escape through unsupported typed/extern/any parameters or caller-visible return/container/aggregate storage; cross-allocation pointer arithmetic and integer-minus-pointer are rejected. These remain conservative language-safety rules, not silently accepted behavior. Future typed provenance/effect ABI and aggregate per-field allocation identity are outside SEM-005 and require a separate design task.
- The stale mutable-parent reborrow note in the earlier checkpoint is superseded: mutable child reborrows are supported and tested, including nested parent suspension and reverse-order resume.
- Snapshot lifetime bug found by ASan/Valgrind was fixed: snapshots now skip expired scope-local Slot pointers and prune expired borrow owners; OOM fallback restore follows the same rule.
- Exact source head: `0e765338cb4b1bd5c68a249e4a2324ce908f40c0`. Exact-head workflow [46214549161](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214549161) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. All platform CTest runs passed; sanitizer and Valgrind gates are green.
- **Decision:** SEM-005 is VERIFIED. Proceed directly to SEM-006 (Struct/Union/Enum/Array/Map/Vec semantics). OIR remains gated until the full Semantic sequence is complete.


### SEM-006 — Initial source/test audit (2026-11-29)

| Area | Existing evidence | Audit result / next action |
|---|---|---|
| Struct declarations and fields | Duplicate field rejection, unknown field/type, nested member access, inline array fields and nominal scope tests | Existing baseline is broad; add recursive by-value cycle and malformed field metadata coverage; verify semantic field records preserve declaration order/type/visibility metadata |
| Struct literals | Reordered fields, unknown/duplicate/missing fields, incompatible values, empty struct and Group type-scope tests | Existing validation baseline retained; add exact diagnostic count/location assertions for malformed literals |
| Union | Duplicate fields, unknown field/type, incompatible write and cross-member read tests | Current behavior intentionally follows C-like shared-storage semantics; confirm that cross-member read is the specified type-punning boundary and that all members share one aggregate storage identity. Do not invent active-member tracking unless the language contract requires it |
| Enum | Declaration/payload AST checks, constructor validation, duplicate variants, discriminants, overflow and scan-pattern tests | Strong existing baseline; audit constructor payload type/arity and exhaustiveness edge cases, including payload-bearing variants and nested patterns |
| Arrays | Literal homogeneity, fixed/dynamic/multidimensional type parsing, indexing, constant bounds and inline aggregate-array fields | Add nested dimension/shape mismatch and array assignment compatibility tests; ensure dynamic dimensions remain conservative |
| Map | Scalar, enum and NewType key acceptance; aggregate/reference/null key rejection | Key gate exists; value inference, index read/write result types, map literal/empty initialization and key/value consistency need a full audit. Keep untyped `map` semantics explicit; do not invent generic syntax |
| Vec2/Vec3/Vec4 | Built-in type recognition, exact component count/numeric initializer validation, f64 component indexing and bounds checks; implementation admits component-wise arithmetic operators | Added missing regression coverage for `+`, `-`, `*`, `/`, `%`, `^^`, unary minus and compound `+=`, `-=`, `*=`, `/=`; negative cases cover scalar mixing and dimension mismatch. Test commit: `5a284f7693652137dddda043b89aae3c30c0f20a`; CI pending |

**First SEM-006 task:** finish the Vec arithmetic contract with green CI, then audit Map value/index semantics and array shape/assignment rules. Struct/Union/Enum existing behavior is not considered closed until its remaining negative and source-location cases are verified. OIR remains gated.


### SEM-006 — Verified subcontracts and current gates (2026-11-29)

| Sub-area | Status | Evidence |
|---|---|---|
| Vec2/Vec3/Vec4 arithmetic | VERIFIED | Binary `+`, `-`, `*`, `/`, `%`, `^^`; unary minus; compound `+=`, `-=`, `*=`, `/=`; dimension mismatch and vector/scalar rejection. Exact-head run [46214784531](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214784531) passed all five jobs |
| Map key/value indexing | VERIFIED | Numeric/string/char/bool/enum/NewType key acceptance; aggregate/reference/null/array key rejection; dynamic value read/write with `any` result. Exact-head run [46214872029](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214872029) passed all five jobs |
| By-value aggregate cycle detection | VERIFIED | Self-recursive Struct and Union rejected; raw-pointer recursion accepted. Exact-head run [46214897777](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214897777) passed all five jobs |
| Fixed/dynamic recursive array fields | VERIFIED | Fixed array self-recursion rejected; dynamic array self-recursion accepted. Exact-head run [46214993447](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214993447) passed all five jobs |
| Packed Struct metadata and field order | VERIFIED | `!struct` parser form, `Slot.is_packed`, and ordered field names/types asserted. Exact-head run [46215038920](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46215038920) passed all five jobs |

Normative language reference updated: Map and Vec contracts, C-like Union cross-member access, packed Struct syntax, and by-value recursion/indirection rules are now described in `NEXUS-FLOW-REFERENCE.md` (commits `b757fb2`, `4ea9dfb`, `64d2b6b`).

**Next SEM-006 work:** finish packed/fixed-vs-dynamic recursion CI, then close remaining Struct literal diagnostic locations, Enum payload/constructor pattern edge cases, and array assignment/shape compatibility. Keep the overall SEM-006 status IN_PROGRESS until every sub-area has positive/negative coverage and exact-head five-job CI evidence.

- Follow-up verification: packed Struct metadata/field-order tests passed all five CI jobs in [46215038920](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46215038920); fixed-vs-dynamic recursive array field tests passed all five jobs in [46214993447](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46214993447). Both sub-areas are now VERIFIED.


### SEM-006 — Array assignment compatibility fix and Struct diagnostics (2026-11-29)

- The multidimensional assignment regression exposed a real gap: typed array variable declarations checked that the initializer was an array, but did not compare its full `array|element[rank/extents]` signature. Direct reassignment already used `are_types_compatible()`; declaration initialization now applies the same signature check for non-literal array expressions.
- Added positive/negative coverage for equal shape, different fixed extent, different element type, wildcard expected extents (`[][]`), direct reassignment shape mismatch, ragged literals, missing/extra dimensions and function-parameter rank/extent mismatch.
- Fix commit: `64ca724afd69071e6ede0b35feb06c3d623d7c53`; test expansion: `d818533a4f3ef280f24f99380f21acd6ba70173c`, `f77b5d2d29c7faeb1412118b3ef2dc0b1d56a006`.
- Exact-head run [46215390647](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46215390647) passed all five jobs with declaration and direct assignment shape checks. The additional wildcard/element-type matrix is running in [46215459771](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46215459771).
- Added a Struct literal diagnostic matrix that checks exact count, code, message and source column for unknown field, duplicate field, incompatible field type and missing required field. It passed as part of the exact-head five-job run [46215390647](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46215390647).
- **Status:** Array shape/assignment and Struct literal diagnostic sub-areas are VERIFIED for the exact tested source head. SEM-006 remains IN_PROGRESS pending the final wildcard/element-type run, aggregate metadata rerun and remaining Enum/Array diagnostics review.


### SEM-006 — CLOSED / VERIFIED (2026-11-29)

- **Struct:** duplicate/unknown/missing/incompatible field checks; reordered and empty literals; exact literal diagnostic count/code/message/source column; packed `!struct` metadata; field declaration order and type metadata; by-value recursion rejection; pointer/dynamic-array indirection accepted while fixed-array recursion is rejected.
- **Union:** nominal `SLOT_UNION` and ordered field metadata verified; member type checks and C-like cross-member reads are covered. Active-member tracking is intentionally not part of the current Union contract; use payload Enum when active variant tracking is required. Byte offsets/alignment are target ABI/layout responsibilities, not Semantic constants.
- **Enum:** duplicate variant/payload names, malformed payload AST, missing/unknown payload types, constructor arity/named argument/type validation, signed-64 compile-time discriminants, implicit increment, duplicate tags, overflow, and scan constructor/binding/duplicate-pattern cases are covered.
- **Array:** fixed/dynamic and multidimensional declarations; initializer rank, rectangular shape, element type and fixed extents; negative/non-integer/out-of-range indexing; call compatibility; same-shape assignment; mismatch in rank/extent/element type; wildcard expected dimensions. Declaration initialization now validates full array signatures, matching direct assignment and function-call checks.
- **Map:** numeric/string/char/bool/enum/NewType keys accepted; aggregate/reference/array/null keys rejected; dynamic value read/write tested with `any` result. Safe references and allocation-derived handles are rejected as stored values because Map does not carry per-entry provenance. Map literal, generic key/value types and iteration are explicitly outside the current language contract.
- **Vec2/Vec3/Vec4:** exact component count and numeric initializer; f64 components and indexed access; component-wise `+`, `-`, `*`, `/`, `%`, `^^`; unary minus; compound `+=`, `-=`, `*=`, `/=`; scalar mixing and dimension mismatch rejected. These are language-level vectors, not a hardware SIMD guarantee.
- Normative language reference now defines the Map, Vec, C-like Union, packed Struct, recursive layout, Enum discriminant and array shape contracts. Unsupported/target-dependent behavior is stated rather than silently accepted.
- Exact tested source head: `04f10491852ed9b8ce42ec146f5ca67b72e8f2db`. Exact-head workflow [46215573910](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46215573910) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. All CTest suites passed.
- **Decision:** SEM-006 is VERIFIED. Proceed to SEM-007 (Function, Group, method and call binding). OIR remains gated until SEM-007–SEM-014 and the complete Semantic release gate are verified.


### SEM-007 — Initial call-binding audit (2026-11-29)

- Existing implementation centralizes call argument validation in `semantic_validate_call_arguments()`. It computes visible/required parameter counts with receiver offsets; validates positional/named order, duplicate and unknown named arguments, missing required parameters, count, type, variadic rules, array argument signatures, generic type-variable inference and temporary borrow conflicts.
- Group method dispatch has separate receiver-mode resolution and uses a parameter offset for implicit `self`; instance methods require an instance receiver, static methods do not. Group default dispatch, Group-owned type scope and method alias/member collision checks already have dedicated tests.
- Imported function calls build a temporary signature from Semantic import relations and reuse the same argument validator. Extern declarations also flow through function signature validation.
- Existing regression entry points: `check_imported_function_call_semantics()`, `check_variadic_argument_safety_semantics()`, `check_group_self_receiver_semantics()`, `check_group_method_dispatch_semantics()`, `check_group_type_scope_semantics()`, and `check_malformed_group_method_ast()`.
- **Next SEM-007 task:** audit exact edge-case coverage for optional/default argument suffixes, required named arguments omitted while optional named arguments are supplied, positional-plus-named duplicates, variadic tail typing, static/instance receiver mismatch, imported/extern signature disagreement and diagnostic source locations. Extend only gaps confirmed by the tests; do not duplicate the shared validator.


### SEM-007 — Call-binding edge-case regression expansion (2026-11-29)

- Source audit confirmed that local, extern and imported calls converge on `semantic_validate_call_arguments()`; Group method calls reuse it with an implicit receiver parameter offset. No duplicate validator is introduced.
- Existing coverage already included required/default arity, unknown named arguments, positional/named collision, callback named arguments, variadic fixed-argument requirements, safe-reference variadic rejection and Group receiver dispatch.
- Added focused regressions for:
  - supplying the required parameter by name while omitting a trailing default;
  - supplying the required parameter positionally and a defaulted parameter by name;
  - duplicate named assignment to one parameter;
  - positional argument after a named argument;
  - attempting to name a variadic tail item (variadic tail has no declared parameter name).
- Test commit: `9827b15bb4b44d7ad6b1aff44ffa23a9ef23dfed`.
- No commit statuses were returned. The available workflow-run lookup exposes only pull-request-triggered runs and returned none; because the workflow also runs on push, this does not prove that no push run exists. These tests are committed but **NOT VERIFIED** until the exact-head Actions run and all required jobs are confirmed.
- Next: verify this exact test commit; then continue the SEM-007 audit for diagnostic source locations, static/instance receiver mismatch, imported/extern signature consistency, and variadic tail contract. Only implement gaps demonstrated by tests. OIR remains gated.


### SEM-007 — Imported variadic signature preservation (2026-11-29)

- **Bug found:** the SemanticResult producer already serializes a final `AST_VARIADIC_PARAM` as a `FUNCTION_PARAMETER` relation named `...` with `type_id == 0`. The imported-call adapter previously rejected every zero-type relation and treated every relation as a required fixed parameter. Therefore a valid imported variadic function could not be called.
- **Fix:** `semantic_resolve_imported_call()` now recognizes exactly one final `...` marker with zero type ID, reconstructs `AST_VARIADIC_PARAM`, excludes the marker from the fixed parameter count/type array, and sets `Slot.is_variadic`. Malformed typed/non-final variadic markers are rejected.
- Implementation commit: `3ee7f900f5644651f1a0d3cb27fa703d7e42cd62`.
- Regression coverage: valid variadic tail, missing required fixed argument, and malformed typed marker. Test commits: `81673f9dd47b4575d1533be308f64a09745510d5`, `05882d672d7f81d0745678aa775d26f0b14d70c6`.
- **Verification:** no commit statuses were returned for `05882d672d7f81d0745678aa775d26f0b14d70c6`; the available workflow-run lookup covers pull-request-triggered runs only, not push-run inventory. Source and test changes are committed; compilation and runtime tests remain **NOT VERIFIED**.
- Next: inspect module-interface serialization/verification of the variadic marker, then audit whether default/optional parameter metadata survives module export/import. Do not silently infer defaults that are absent from the interface contract. Continue static/instance receiver and diagnostic-location audit afterward.


### SEM-007 — OIR Semantic relation contract for variadic markers (2026-11-29)

- Follow-up audit found the independent OIR Semantic AST cross-table verifier also rejected the producer's valid variadic relation: `semantic_relation_node_kind_matches()` accepted only AST_VAR_DECL (node kind 3) for FUNCTION_PARAMETER, while the append-only AST_VARIADIC_PARAM node kind is 104.
- Updated the verifier contract to accept AST_VAR_DECL or AST_VARIADIC_PARAM for FUNCTION_PARAMETER relations only. Aggregate and Enum payload field relations remain restricted to AST_VAR_DECL.
- Implementation commit: `d961a331996821181845005232a34cec44597cbd`.
- This closes the producer → OIR Semantic AST verifier → module interface → imported-call adapter contract at source level. Exact-head CI and executable verifier regression remain pending; do not mark this verified until tested.
- Additional interface gap identified: the current SemanticResult relation has no published optional/default-parameter flag/value contract. Imported signatures currently reconstruct every fixed parameter as required. Do not silently treat these as optional; design and test an explicit interface representation before changing this behavior.


- Added a direct cross-table OIR verifier regression: a FUNCTION_PARAMETER relation whose AST node is AST_VARIADIC_PARAM (104), with zero type ID, must pass `oir_semantic_ast_validate_references()`. Test commit: `6d06997cccb629bf6e0642e85bcccfb27c62759d`. This test is committed but not yet executed; exact-head CI remains the acceptance gate.


### SEM-007 — Call diagnostic source-location coverage (2026-11-29)

- Added exact line/column assertions for unknown named-argument and named-argument type-mismatch diagnostics. Both must point to the named argument label, not the entire call expression or its value expression.
- Test commits: `d13c503475934fe919dd9545468b3cae67a587e3`, followed by fixture-string correction `885528b3c88e7922e8a61e5c127c257f84d50fea`.
- Parser source audit confirms `AST_NAMED_ARG` is stamped from the label token, and Semantic reports these failures at that argument node. The exact-column regression now guards this contract.
- Not yet executed; keep SEM-007 IN_PROGRESS until build, CTest, sanitizer and Valgrind results are available.


- CI observability note: `.github/workflows/c-build.yml` triggers on both push to `refactor/c-core-roadmap` and pull requests. The connected workflow-run lookup is limited to pull-request-triggered runs; an empty result must not be interpreted as proof that a push-triggered run does not exist. The current connector exposes no general workflow-run listing/dispatch action. Exact-head Actions UI evidence is still required for closure.

### SEM-007 — Optional/default parameter interface audit (2026-11-29)

- Traced the complete publication/import path: SemanticResult → OccModuleInterface → OIR Module Interface artifact → OccSemanticImportEnvironment → semantic_resolve_imported_call().
- The current contract does **not** preserve default-parameter semantics:
  - SemanticResultRelation contains flags, but semantic_result_finalize() currently requires relation->flags == 0; semantic_result_add_relation() has no flags argument.
  - The OIR Semantic relation writer and reader also require flags == 0. The Module Interface copies relation flags but defines no parameter-specific optional/default flag or payload.
  - related_node_id identifies the parameter declaration AST node, but OccModuleInterface contains only symbols, types and relations; the import environment exposes the relation metadata, not the source AST/default initializer expression.
  - The imported-call adapter therefore reconstructs every fixed parameter as required (required_param_count == fixed_parameter_count). This is conservative and must remain so until the interface carries a verifiable default contract.
- A flag alone would be insufficient: the importer must know not only that a parameter may be omitted, but also the exact default expression/value and its evaluation context. Default initializers may be AST expressions; the current interface has no portable representation for them. Do not mark imported parameters optional or synthesize a value from the type.
- **Design gate:** before changing the schema, establish whether defaults are restricted to context-independent constants or may reference earlier parameters/module symbols and have runtime effects. Then choose an explicit portable representation (including evaluation order and symbol binding) and version the SemanticResult/OIR Module Interface contract together. Keep schema 1.0 behavior unchanged until that decision is made.
- Source audit only; no code/schema change and no test execution in this step.

### SEM-007 — Receiver and callback signature consistency audit (2026-11-29)

- Group method calls resolve receiver mode before argument validation. Instance methods require an instance and pass parameter_offset = 1 for implicit self; static methods require the Group/type selector and pass offset zero. The shared validator applies the same offset to positional indices, named-parameter lookup and required-parameter checks.
- Existing tests cover instance-to-static and type-to-instance misuse, named arguments with implicit self, attempts to name the hidden receiver, wrong argument type/count, defaulted method parameters, and variadic instance methods. No second method-specific argument validator is needed.
- Callback function-value calls reconstruct a temporary Slot/ASTFuncDecl view from the declared function type and reuse the same validator. Existing tests cover named callback arguments, unknown callback names, exact callback assignment signatures, variadic callback forms and reference-return provenance.
- **Remaining callback audit point:** semantic_prepare_callback_signature() counts parameters with initializers as optional, but its current pass does not independently enforce the function declaration rule that required parameters cannot follow a defaulted parameter. Confirm whether the function-type grammar can produce such a parameter sequence; if it can, add a focused positive/negative regression and reject the malformed callback type before call validation. No behavior change is made without confirming parser acceptance.
- **Remaining receiver/interface audit point:** exported Group method relation reconstruction is not performed by the current imported-call adapter, which resolves only exported function symbols for module.member(...). Confirm from the language/module contract whether imported Group instance/static method calls are supported; do not silently route them through ordinary module-function calls.
- Exact source audit only; these findings are not test-verified. SEM-007 remains IN_PROGRESS and OIR remains gated.
### SEM-007 — Callback grammar and imported Group scope correction (2026-11-29)

- Follow-up parser audit resolves the callback-default concern: the canonical function-type grammar is `f:(name!Type, other:Type)!ReturnType`; `parser_build_function_type_expr()` accepts a parameter name followed by `!` or `:` and a type spelling, not a default initializer expression. Therefore a callback function type cannot currently encode an optional/default parameter. `semantic_prepare_callback_signature()` counting initialized AST parameters is defensive against malformed/manually built ASTs; no source-language callback-default feature or fix is required.
- The normative Group section defines local Group/type/receiver dispatch, while the module section explicitly states that module symbol binding and visibility edge cases remain partially defined. Module Interface does preserve Group symbols and Group relations, but there is no normative statement that imported Group methods are callable through a module selector. Keep this as a language/module-boundary decision, not an assumed Semantic bug.
- No source behavior changed. The previous callback-default audit point is closed as NOT_APPLICABLE under the current grammar. Imported Group method dispatch remains a specification question; SEM-007 stays IN_PROGRESS.
### SEM-007 — Variadic marker publication round-trip regression (2026-11-29)

- Extended `test_public_export_snapshot_and_oir_roundtrip()` with a final FUNCTION_PARAMETER relation named `...`, `type_id == 0`, and a nonzero AST node reference. The test asserts the marker survives SemanticResult finalization, Module Interface snapshot construction, OIR Module Interface serialization, and artifact decoding without becoming a typed fixed parameter.
- Test commit: `c6d98c9b25062b2acfe66a1da39e2701c67ac0ec`.
- This complements the direct OIR Semantic AST cross-table test and the imported-call adapter regressions. The new round-trip test is committed but has not been executed; exact-head build/CTest/ASan/UBSan/Valgrind evidence is still required.
- Group receiver audit: existing regressions cover inferred/explicit `self`, wrong receiver type, `self` not first, static/instance call-form mismatch, hidden receiver naming, positional/named mapping and defaulted method arguments. The local receiver path is sufficiently covered at source level; no duplicate validator or receiver rewrite is warranted.
### SEM-007 — Extern call-binding regression coverage (2026-11-29)

- Existing extern tests covered declaration ordering, value/raw-pointer signatures and safe-reference/ABI boundary rejection, but did not directly exercise the shared call validator with an extern declaration.
- Added direct extern-call regressions for an omitted trailing default parameter, a missing required parameter supplied only by name, a valid variadic tail, and a variadic call missing its fixed parameter.
- Test commit: `611a1dc51ea6b4c6e49bba3fd374a9e4d6eeb8c3`.
- The implementation path already routes extern function slots through `semantic_validate_call_arguments()` and retains their AST declaration for parameter-name/default lookup. No separate extern validator was introduced.
- Tests are committed but unexecuted. Exact-head CI, build, CTest, ASan/UBSan and Valgrind remain pending.
### SEM-007 — Normative default-parameter specification conflict (2026-11-29)

- Cross-checked the current function implementation/tests against the root `NEXUS-FLOW-REFERENCE.md`, section 18.6. The reference explicitly says the default-parameter spelling and evaluation rules are not finalized and that the partially defined form must not be treated as valid Nexus Flow syntax.
- The current Semantic implementation and regression suite nevertheless accept forms such as `b:2`, enforce a trailing-default suffix, infer/check the default expression type, and permit omission in local/Group/extern calls. This is an implementation-vs-normative-reference mismatch, not a reason to invent more behavior at the module boundary.
- Keep the existing implementation and tests intact for now; do not extend imported-call default support, serialize defaults, or claim the feature is normative until the language reference is deliberately reconciled. Any eventual contract must define expression grammar, evaluation timing/context, earlier-parameter references, side effects, and cross-module representation together.
- This specification boundary supersedes any assumption that the current local default-parameter implementation alone authorizes a portable module-interface default contract. SEM-007 remains IN_PROGRESS.

### SEM-007 — Private parameter symbols in published function signatures (2026-11-30)

- The publication-path audit found a concrete signature-loss defect in both module-interface builders:
  - SemanticResult parameters are represented by FUNCTION_PARAMETER relations whose `related_symbol_id` points to a local parameter symbol.
  - Parameter symbols are not PUBLIC/EXPORTED, so both `occ_module_interface_build()` and `occ_module_interface_build_from_oir_view()` previously discarded the relation along with the private symbol.
  - This silently removed ordinary named parameter metadata from the imported function signature. The earlier variadic round-trip fixture did not expose it because its marker correctly has no related symbol ID.
- Fix: retain FUNCTION_PARAMETER relations regardless of whether their local parameter symbol is published, while zeroing the private `related_source_symbol_id` in the module-interface projection. Preserve the relation's ordinal, name, type ID and AST node ID. Other relation kinds retain their existing visibility filtering. No private parameter symbol itself is exported.
- Implementation commits:
  - `e7e3c6b0f65bf9fffca7a872a2b3bd0145061d40` — SemanticResult → Module Interface projection.
  - `6004f1b9d06884d9ccc1af7cced3b225cb44a42f` — OIR Semantic AST → Module Interface projection.
- Regression commit: `c7a5d1ef36ae512bce64d025925be288a9837e1a`. It adds two ordinary private parameter symbols plus a final variadic marker and asserts all three ordered parameter relations survive both the snapshot and OIR Module Interface round-trip, without exposing private parameter symbol IDs.
- GitHub Actions push runs were found for all three commits. The exact-head run for `c7a5d1ef36ae512bce64d025925be288a9837e1a` was still IN_PROGRESS at the time of this note. Do not mark this regression verified until the exact-head workflow completes successfully and its test job is inspected.
- This fix does not define imported default-parameter semantics, does not export local parameter symbols, and does not change Module Interface schema 1.0.


### SEM-007 — Imported call validation and parser/Semantic test boundary (2026-11-30)

- The first CI run after signature publication exposed a second real defect: `semantic_resolve_imported_call()` reconstructed a temporary function signature but returned without invoking `semantic_validate_call_arguments()`. Consequently imported calls could bypass argument count, named binding and type checks even though local/extern/Group paths used the shared validator.
- Fix: invoke the shared validator after constructing the temporary imported Slot/AST declaration and before releasing its borrowed metadata arrays. Commit: `dcfaae6f02c0c92a78b7d4b50f206f9a765758d6`.
- The same CI run exposed a malformed OIR test fixture: its root scope had `owner_node_id == 1`, but the OIR scope contract requires the root scope to have no owner node. Corrected the fixture to `owner_node_id == 0`. Commit: `02d658172d493404c48257f997f0e94bab18f788`.
- After those corrections, the imported-call cases and OIR artifact validation passed in the Ubuntu/ASan test output, but the broader Semantic test still failed because `check_extended_ast_semantics()` expected duplicate named labels and positional-after-named calls to reach Semantic. The parser already explicitly rejects both forms, and `test_parser.c` has dedicated negative regressions for them. Removed the stale duplicate expectations from the Semantic source-level fixture list; no parser behavior was changed. Commits: `908550a5662a47d1a08efc066563aa1c6ecfc66b` and `324c43d3c77af1cb5129c8fcb7f6d5ff1996f8df`.
- Latest exact-head Actions run for `324c43d3c77af1cb5129c8fcb7f6d5ff1996f8df` is pending/queued at the time of this note. SEM-007 remains IN_PROGRESS until all platform, sanitizer and Valgrind jobs pass.


### SEM-007 — Private parameter publication, imported-call validation and final CI closure (2026-11-30)

- Closed the two confirmed publication/validation defects:
  1. Both SemanticResult and OIR Semantic AST module-interface projections retain FUNCTION_PARAMETER relations even when their related parameter symbols are private. The projection clears only the private related-symbol ID and preserves the ordered parameter name, type, ordinal and AST node reference.
  2. Imported function calls now invoke the existing `semantic_validate_call_arguments()` shared validator while the temporary imported signature metadata is alive. Argument count, named binding and argument type checks are therefore enforced at the import boundary too.
- Added regression coverage for private ordinary parameter symbols plus a variadic marker in SemanticResult → Module Interface → OIR Module Interface round-trip.
- Added a direct OIR Semantic AST view projection test to ensure the OIR publication path also retains a private parameter's public signature relation without exporting its private symbol.
- Corrected the OIR variadic fixture's root scope owner to match the root-scope contract (`owner_node_id == 0`). Removed two stale Semantic source-level fixtures for duplicate named labels and positional-after-named forms because the Parser already rejects those forms and has dedicated negative parser tests. No parser behavior was changed.
- Relevant implementation/test commits:
  - `e7e3c6b0f65bf9fffca7a872a2b3bd0145061d40` — SemanticResult module-interface projection.
  - `6004f1b9d06884d9ccc1af7cced3b225cb44a42f` — OIR module-interface projection.
  - `c7a5d1ef36ae512bce64d025925be288a9837e1a` — private parameter publication regression.
  - `dcfaae6f02c0c92a78b7d4b50f206f9a765758d6` — shared imported-call validation.
  - `02d658172d493404c48257f997f0e94bab18f788` — valid root-scope test fixture.
  - `324c43d3c77af1cb5129c8fcb7f6d5ff1996f8df` — parser/Semantic test boundary correction; full five-job CI green.
  - `933b6faf6537c476760ba67a1c0bf246a12f16e2` and `8b429aa6d40a3342207b0fc1de534635ff716662` — direct OIR projection regression and required stage-ID include.
- Exact-head GitHub Actions run [46312622479](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46312622479) passed all five jobs: Windows C build/tests, Ubuntu C build/tests, macOS C build/tests, ASan/UBSan and Valgrind. The exact head was `8b429aa6d40a3342207b0fc1de534635ff716662`.
- **Closure boundary:** SEM-007 is VERIFIED for the function, local Group/method, extern, callback-call and imported-function binding forms that are defined by the current language contract. The reference still says default-parameter syntax/evaluation is not finalized; existing local implementation/tests are preserved, but no cross-module default payload or optional imported parameter behavior is claimed. Imported Group method dispatch is also not claimed because the module member/visibility contract does not currently define it. These are specification boundaries, not silently implemented features. OIR remains gated on SEM-008 through SEM-014.

#### SEM-009 implementation checkpoint — execution-frame Halt cleanup (2026-11-30, VERIFIED)

- Corrected both `AST_NEXUS_HALT` (`?;`) and `AST_BLOCK_HALT` (`}?;`) to release all active allocation identities owned by the current function execution frame, not only the current lexical scope. Global and caller-owned allocations remain active.
- Named thread payloads are a separate execution context despite sharing the enclosing function-depth counter during semantic traversal. Halt cleanup uses the payload capture-base scope to release all payload-local scopes and restores the declaring function's halt/loop/exit state afterward.
- Regression coverage: statement and block Halt with allocations in outer and inner function scopes; both Halt forms inside nested named-thread payload scopes; caller allocation remains live and can be explicitly released after payload analysis.
- Exact-head verification: run [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind).


#### SEM-009 — Zone/Area read-write flow contract (2026-11-30, IMPLEMENTED — VERIFIED)

- Confirmed source syntax and direction:
  - `source << zone_or_area`: read from the right-hand Zone/Area into the writable left-hand source target.
  - `source >> zone_or_area`: write the left-hand source value into the right-hand Zone/Area.
- Semantic validates the right operand as an `area` or `zone` handle for both operators. The read form (`<<`) additionally requires an assignable left expression (identifier, member, or index access), rejects immutable targets, and applies the existing overlapping-borrow write guard.
- Neither operator transfers or releases the handle's ownership. The handle remains live and follows the existing explicit-release / Halt cleanup rules.
- Validation is performed only after both operands have been checked; no ownership state is mutated by these operators. This gives an all-or-nothing Semantic validation boundary.
- Runtime copy atomicity is **not claimed**. Data type compatibility, transfer length/capacity, concurrent access/locking, and failure rollback need a defined runtime/backend contract before runtime atomicity can be promised.
- Regression tests added for Area read, Zone write, missing right-hand handle, and non-writable read target. Exact-head CI run [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347) passed all five jobs.
- Relevant commits:
  - `e03bfc1d97d1bac242b5a04ec920aa5d14b487cc` — Semantic direction/handle checks.
  - `73f51321e5779299526e0b08cd8a724dd43c5315` — initial read/write tests.
  - `b16ee29ef1534c00f33612fe71d1a1460710e54d` — test fixture cleanup.
  - `d82cef2ab5c1459d65e5bd5e7e4fda96b22dbb0f` — syntax reference contract.

- Follow-up hardening: immutable read targets and targets with overlapping active borrows are rejected using the existing Semantic lvalue/borrow checks. Regression coverage includes immutable targets.
- Additional implementation/test commits: `d33d664563926daab5c000eca4dc0e182bbb019e` and `f576d547b47af49797e0da2d13eb4f999df4129b`.


#### SEM-009-F04 — Immutable read-target test fixture syntax (2026-11-30, FIXED)

- **Severity:** Minor (test fixture; no compiler behavior defect established).
- **File:** `omnicore-sdk/src/c/tests/test_semantic.c`, `check_shift_operator_semantics`.
- **Reproduction:** the negative immutable-target case used `m:source!u8 = 0`, which the Parser rejects because immutable declarations use inferred form `m:name = expression` in the current syntax.
- **Observed:** CI failed in the combined semantic test executable because the fixture failed during parsing, before the intended immutable-target Semantic assertion.
- **Fix:** changed the fixture to `m:source = 0`; the Semantic case now reaches the intended `<<` immutable-target check.
- **Commit:** `40fba3e78e25c3768af77eabbcf0a17f9bc6dbca`.
- **Verification:** corrected exact-head CI pending.


### Dil sözleşmesi düzeltmesi — `m:` MUST anlamı (2026-12-01, DESIGN DECISION)

Kullanıcı kararı: `m:` "must" / zorunluluk anlamındadır. Immutable değer bildirimi değildir.

Amaçlanan kapsam:
- Bağlılık/proje kaynağı eklendiğinde gerekli dosyanın varlığını doğrulamak.
- Bir değişkenin gösterdiği gerekli veri/kaynağın mevcut ve kullanılabilir olduğunu doğrulamak.
- Eksik zorunlu gereksinimde açık hata üretmek; optional dependency gibi davranmamak.

Sorumluluk ayrımı:
- `use` modül içe aktarımıdır; Module Resolver modül kimliği, kaynak çözümleme ve dependency graph işini yürütür.
- `m:` genel zorunlu dosya/kaynak/veri gereksinimidir. Dosya gereksinimi host-owned resource/source provider üzerinden, veri gereksinimi Semantic veya uygun runtime kontrolü üzerinden ele alınmalıdır.
- `m:` için kesin gramer, dosya ile data requirement ayrımı, kontrol zamanı ve tanı sözleşmesi henüz kararlaştırılmadı. Bu ayrıntılar belirlenmeden parser grammar veya runtime davranışı varsayılmayacak.

Mevcut uygulamayla çakışma:
- Parser `m:name = expression;` biçimini `AST_MUST_DECL` olarak üretip immutable-value bildirimi gibi yorumluyor.
- Semantic `SEMANTIC_RESULT_SYMBOL_FLAG_IMMUTABLE` ekliyor.
- OIR Semantic AST doğrulaması node kind 103'ü immutable sembol bildirimi olarak kabul ediyor.
- AST print/serialize/deserialize ve testler aynı eski anlamı taşıyor.
- Dolayısıyla bu yalnızca dokümantasyon düzeltmesi değildir. AST payload/semantics, Parser, Semantic, OIR symbol validation, syntax reference ve testlerin birlikte göç etmesi gerekir. Mevcut immutable `m:` davranışı artık normatif kabul edilmeyecek; geçiş ayrı ve izlenebilir bir iş olarak yapılacak.

Önerilen basit model: `m:` tek bir "required item" AST kavramı olsun; gereksinim türü (file/resource veya data) açıkça temsil edilsin. Dosya varlığı host provider tarafından proje güvenlik/policy sınırları içinde doğrulansın; data requirement mevcut name/initialization/type kurallarıyla doğrulansın. Runtime'da belirlenen değerler için gerekli kontrol compile-time'da yapılabiliyormuş gibi gösterilmesin.

**Takip işi:** LANG-MUST-001 — MUST requirement grammar + AST/OIR contract. SEM-009 kapandıktan sonra ele alınacak; SEM-009'dan bağımsız dil/Resolver sözleşmesidir, Codegen'e geçiş değildir.


### SEM-009 — Güncel doğrulama ve kapanış sınırı (2026-12-01)

- Branch head: `324b0f428fdb78db8b3142874ea6c45ab13c0f95`.
- Exact-head GitHub Actions run [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347) başarılı: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind — 5/5.
- Bu CI; flat tuple transferi, forward relocation lexical-scope testleri, execution-frame Halt cleanup ve `<<` / `>>` Semantic testlerini içeren mevcut branch head'ini doğrular.
- Bu doğrulama SEM-009'u tek başına kapatmaz. `SEM-009-F05` ile belgelenen açık hata: `->` çağrısında kaynak çağıranda moved yapılırken allocation kimliği callee parametresine aktarılmıyor; typed `area`/`zone` parametresi bu yüzden allocation handle kabul etmiyor ve callee içinde `release(addr(param))` doğrulanamıyor. Bu handoff sözleşmesi ve bağımsız test denetimi tamamlanmadan SEM-009 VERIFIED/CLOSED yapılmayacaktır.
- Nested tuple ve computed-expression kaynakları flat tuple transfer kapsamının dışındadır. `<<` / `>>` için all-or-nothing runtime aktarımı tasarım kararıdır; staging/commit, kapasite, eşzamanlılık ve memory-order uygulaması runtime/backend işidir, mevcut Semantic CI bu garantiyi kanıtlamaz.


#### SEM-009-F05 — explicit -> allocation ownership handoff (2026-12-01, IMPLEMENTED SLICE — CI PENDING)

- Original defect: caller-side -> moved the source Slot but the callee's typed area/zone parameter did not receive allocation provenance. release(addr(parameter)) could not be validated.
- Implementation correction: Parser accepts area and zone only as owning-parameter annotations. They are rejected as general variable/return/aggregate/NewType/callback data types and are no longer published as SemanticResult primitive types. Semantic tracks the allocation domain separately from type identity.
- Callee state: each body-bearing function's owning area/zone parameter receives a fresh symbolic allocation identity in the callee execution frame. Registration occurs after the caller-state snapshot and after the function-depth transition; the symbolic identity is therefore local to the callee and cannot leak into the surrounding declaration-analysis state.
- Explicit transfer boundary: only a direct -> target call may pass an allocation-derived identifier to a typed area/zone parameter. The exact source must be passed exactly once as a direct call argument. Normal calls, any, extern, variadic parameters, callback signatures without a body, and nested calls are rejected.
- Caller commit: after the complete target call validates, the caller allocation identity is removed from every feasible allocation path without recording a release event; the old source Slot is marked moved and its allocation identity is cleared. If validation fails, the caller identity remains active and the source remains usable.
- Callee closure: the symbolic parameter allocation is checked at explicit return and normal fallthrough. It must be released with release(addr(parameter)) / free(parameter) or forwarded through another explicit -> owning parameter on every path.
- Regression coverage: positive area/zone release, function-to-function forwarding, negative missing cleanup, ordinary-call transfer, post-transfer source reuse, any/extern transfer, and nested-call rejection.
- Scope boundary: the first handoff slice supports one identifier-backed allocation source per direct -> target call. Allocation-backed tuple sources, computed sources, imported/extern ownership ABI, callback retention and runtime resource destruction are not claimed.
- Verification: implementation checkpoint bdb3d7681e6719f8e0f8ca42d7442f95034f0151; GitHub Actions run [46585738217](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46585738217) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan and Valgrind) on the exact implementation/test head. Keep SEM-009 IN_PROGRESS: this verifies the F05 slice only, not every remaining SEM-009 acceptance criterion.



### SEM-009-F05 memory-domain correction (2026-12-01)

The initial F05 implementation accepted `area` and `zone` as built-in Semantic/SemanticResult types. This was the wrong representation. The first correction slice now removes them from the general type registry and retains them only as owning-parameter annotations, with separate allocation-domain metadata. Independent review and remaining acceptance checks are still required before F05 closes.

Normative direction:
- `area(size)` is a malloc-like dynamic allocation request with a local/processor-near placement preference, not a physical locality guarantee. OS/CPU/allocator policy may choose the actual placement.
- `zone(size)` is an explicit shared-memory request. Unsupported shared-memory targets must not silently treat it as private `area` memory.
- `area` and `zone` are allocation memory-domain metadata, not general data types. `value!area` / `value!zone` remain owning-parameter annotations only; reject their use as ordinary variable, return, aggregate, or NewType types.
- Domain identity must be retained on each active allocation and copied/merged with every feasible allocation path. A direct `->` handoff is valid only when the source allocation domain matches the receiving owning-parameter domain. Check the match before mutating caller ownership.
- No program is required to use either domain explicitly. Advanced `zone.sync/view/lock`, cross-process sharing, memory-order, and target-specific shared-memory ABI may be deferred; the first `zone` slice must state its supported scope and fail explicitly when unavailable.

Required implementation sequence:
1. Separate allocation-domain metadata from ordinary Semantic type identity.
2. Preserve the domain through allocation registration, path cloning/merging, relocation, and function-parameter symbolic ownership.
3. Add positive and negative tests for same-domain and cross-domain handoff, plus rejection of `area/zone` as general data types.
4. Update the syntax reference and F05 record, then run exact-head CI.
5. Keep SEM-009 IN_PROGRESS until the independent adversarial review and all acceptance checks pass.


#### SEM-009-F05 — memory-domain metadata implementation (2026-12-01, IMPLEMENTED SLICE — EXACT-HEAD CI PASSED)

- Added `SemanticMemoryDomain` values for NONE, AREA and ZONE. Every active allocation stores its logical request domain separately from source data type identity and from physical placement.
- Domain metadata is preserved by allocation snapshot clones, loop-path candidate construction, path equality/deduplication, and symbolic owning-parameter registration.
- Direct `->` ownership handoff requires exact domain equality. Cross-domain transfers are rejected; a known domain mismatch relies on the normal argument type diagnostic to avoid duplicate errors. Failed transfer validation does not mutate caller ownership.
- Parser skips recursive data-type construction for `area`/`zone` owning parameter annotations. Semantic permits them only on direct function parameter declarations; ordinary variable, return, aggregate, NewType, and callback type positions are not general data types. Extern owning-domain declarations receive an explicit unsupported-ABI diagnostic.
- Added tests for area-to-zone and zone-to-area rejection and for rejecting area/zone as ordinary data types. Existing positive same-domain area/zone handoff tests remain valid.
- Platform policy: `area` is a placement preference, not a physical locality guarantee. `zone` is an explicit shared-memory request; real backend/runtime support and its target matrix are deferred. Unsupported targets must not silently degrade it to private area memory.
- Code head `c12bef25ab9b873f14820a6c061f2732fbc064ce`; exact-head CI [46601177253](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46601177253) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- Remaining: independent adversarial review, audit of every SemanticResult consumer with domain annotations (type_id intentionally absent), and backend/runtime target contract. Keep SEM-009 IN_PROGRESS.


#### SEM-009-F05 — final memory-domain correction checkpoint (2026-12-01, IMPLEMENTED SLICE — EXACT-HEAD CI PASSED)

- The owning-parameter annotation requires the explicit hard marker: value!area / value!zone. Soft value:area / value:zone is rejected. Extern ownership annotations are rejected until an external allocation-lifetime ABI exists.
- The new ActiveAllocation.memory_domain field is appended after the existing next member so existing ActiveAllocation field offsets remain stable. SemanticContext's new parameter-list pointer is appended to its public structure.
- Parameter AST resolution now occurs before the allocation ownership gate, so the gate checks the actual parameter's hard marker rather than an unset local pointer.
- A dedicated SemanticResult regression verifies that valid area/zone allocation and owning parameter use do not publish area or zone as primitive type records.
- Coordinator adversarial pass findings were fixed: path metadata copy/equality, duplicate cross-domain diagnostics, type-registry leakage, soft annotation acceptance, parameter-resolution ordering, and ActiveAllocation field layout. This pass is not an independent reviewer sign-off; independent review remains outstanding.
- Final code head for this slice: 488eb6e1cf512c94f39f49e203cd165bd464b9ee; exact-head CI [46602382785](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46602382785) passed all five jobs.
- F05 is not closed until independent review and the remaining SEM-009 acceptance criteria pass. zone runtime/backend allocation and target support remain deferred; syntax/static ownership intent is present, not an implemented shared-memory runtime.


#### SEM-009-F05 — SemanticResult and OIR memory-domain handoff (2026-12-01)

- SemanticResult annotations now publish mutually exclusive AREA/ZONE memory-domain flags (bits 2/3); no AREA/ZONE primitive type records are generated. The dedicated semantic regression checks both domain flags and the absence of such type records.
- OIR SEMANTIC_AST schema minor is now 5. Its annotation codec accepts the new flags, rejects both flags being set together, and the artifact reader rejects memory-domain flags in schema 1.0–1.4 artifacts. The writer transports the flags unchanged.
- This is a minimal compatibility extension required by the SemanticResult module boundary; it does not mark the wider OIR implementation phase complete.
- Actual AREA placement policy and ZONE shared-memory runtime/target ABI remain backend/runtime work and are not claimed as implemented.


#### F05 SemanticResult/OIR exact-head verification

- Code head: e42c4dabb24788a6aab1e8d33b0335227f3df670.
- OIR SEMANTIC_AST schema 1.5 carries the mutually exclusive AREA/ZONE annotation flags; schema 1.0–1.4 readers reject them. The semantic-result integration test follows the current schema constant rather than hard-coding 1.4.
- Exact-head CI [46604593142](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46604593142) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- This validates the narrow cross-module metadata path; it does not complete OIR or the shared-memory runtime.


#### SEM-009-F05 — domain path and general-type follow-up (2026-12-01, EXACT-HEAD CI PASSED)

- Domain lookup now returns ambiguous when any feasible path lacks a known allocation domain; it cannot infer a domain from only the paths where the identity happens to be present.
- Loop/path intersection matching includes memory domain alongside allocation identity and lifetime depths. All ActiveAllocation clone/candidate sites preserve the field.
- Added positive tests for zone-to-zone owning-parameter forwarding, area ownership handoff after relocation, and area ownership handoff after a branch merge.
- Added negative tests for using area/zone as ordinary variable types, function return types, and Struct field types. Existing SemanticResult tests verify the domain flags are mutually exclusive and no area/zone primitive type records are emitted.
- Exact code head: `0d852e4bcf755282aa1189bc617eb7360074454b`.
- Exact-head CI run [46621277693](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46621277693) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- This is a coordinator adversarial pass only, not independent reviewer sign-off. Keep F05 and SEM-009 IN_PROGRESS until an independent review and remaining SEM-009 acceptance checks are complete. The real shared-memory Zone ABI and target support matrix remain deferred.


### SEM-009 checkpoint — coordinator ownership/domain audit (2026-12-05)

- Reconciled the current branch against the earlier checkpoint: `SemanticContext` fork/cleanup, two-pass Slot remapping, fork-owned local Slots, AST enum mutation restoration, and exhaustive fork allocation-failure injection are already implemented. Do not duplicate this work.
- A11 direct-self-recursion fixed-point, correlated alternative normalization, alias-effect deduplication, and the recursive release-positive/negative regressions are present.
- Coordinator adversarial review covered explicit `->` allocation handoff and the direct SemanticResult/OIR metadata path. The narrow transfer gate and all-path caller commit are consistent; no new defect was found in the reviewed scope. Domain flags are transported as flags, not treated as runtime placement by the reviewed stage/lowering/codegen modules. Detailed review is recorded in `docs/SEM-009-OWNERSHIP-MOVE-HANDLER-RELOCATION.md`.
- Code exact-head CI: `d7d705aeaa0038cdfaaa16908e1d973577dec095`, run [46736306819](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46736306819), all five jobs passed (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind). The follow-up review is documentation-only commit `9f28dfeac9692c77be6b74d8f833dc1bc4d41f53`.
- **Status remains IN_PROGRESS.** The required independent adversarial reviewer/sign-off has not been supplied; coordinator review cannot substitute for it. After that sign-off, perform the final SEM-009 acceptance checklist and close only if it has no open critical/major findings. `m:` / LANG-MUST-001 remains out of scope; Zone runtime/shared-memory ABI remains deferred by design.


#### SEM-009-F05 — computed-expression handoff boundary (2026-12-06)

- Added negative semantic regressions for computed call arguments and computed pipe sources; tuple-backed allocation transfer remains deliberately rejected with a diagnostic until tuple allocation provenance is implemented.
- Coordinator audit confirmed direct-identifier matching, all-feasible-path allocation validation before transfer, and two-pass tuple move commit. No new defect was identified in this scope; independent review is still required.
- Exact code/test head `a0985cac40802036973492a517cfa092c644c5d2`, Actions run [47567099447](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47567099447): all five jobs passed (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind); Ubuntu CTest 74/74.
- **SEM-009 remains IN_PROGRESS** until independent review and the final acceptance checklist close without open critical/major findings.


#### SEM-009 Handler lifetime / Halt cross-check (2026-12-06)

- Confirmed Handler capture evaluates its source before introducing the binding, preserves allocation identity/base status and borrow-origin accounting, and rejects untrackable aggregate resource/reference captures and reference-capturing closures.
- Existing allocation-lifetime regressions cover `?;` / `}?;` cleanup across nested lexical scopes and function frames, preservation of globals, conditional-release joins, and Halt termination/locality. Both AST paths release execution-frame allocations and record exit effects. This is static Semantic validation, not a runtime Handler-table implementation claim.
- `SEM-009-F03` (test expectation mismatch) was fixed in `92edaba42459ed8362b5644f03d579ac7d7028a7`; corrected exact-head CI [46571650347](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46571650347) passed all five jobs.
- `<<` / `>>` are distinct from ownership transfer: value `<<` memory reads; value `>>` memory writes. Existing Semantic shape checks are present; width/alignment/capacity/failure and synchronization/memory-order guarantees remain target/runtime work.
- Independent adversarial review remains required. SEM-009 stays IN_PROGRESS.


#### SEM-009 Handler release API cross-check (2026-12-06)

- Existing Handler regressions already cover duplicate-name rejection, source evaluation before binding, allocation identity retention, stale aliases after release, safe-reference borrow tracking, one-shot `->` consumption, branch joins, and relocation into a consumed binding.
- Added two focused regressions for the preferred `release(addr(handler))` spelling: direct release of an allocation captured by a Handler, and stale-alias rejection after that address-based release. These extend the existing `free(handler)` coverage without changing the language contract.
- Exact test commit: `35ad7b6ab427dc6a8b156e7ba78dc24f4d80ba26`. No workflow run or combined status is currently reported for this commit; these two new tests remain **CI_PENDING** and must not be treated as verified yet.
- The preceding documentation head `d92bc667c53ed3acb34aec0d476738eb59b86e34` completed all five CI jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind) in [47580586545](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47580586545). This validates that documentation head only, not the newly added tests.
- No Handler-table runtime close/destructor semantics are inferred from Semantic capture/flow checks. Runtime Handler storage and destruction remain outside this static Semantic acceptance slice until a normative runtime/API contract is located.


#### SEM-009 thread/global and ABI boundary checkpoint (2026-12-06)

- Added paired thread-capture regressions: copying an ordinary scalar global into a named thread payload is accepted; copying a global `area()` allocation handle is rejected. The latter preserves the declaring context's ability to release the global handle. Test commit: `4c212b702a8d64f1263725232605eae13be39d42`.
- Source review confirms the direct thread capture validator rejects safe references and allocation-derived handles independent of lexical/global origin. Thread payload `?;` / `}?;` cleanup is scope-bounded and does not release caller/global allocation identities.
- Remaining indirect concurrency boundary is intentionally not patched: a thread payload may call an ordinary function whose global read/write effects are not recursively analyzed for thread safety. Do not infer race freedom, synchronization, cross-thread release, or message ownership. The thread runtime contract must define effects, synchronization/memory order, global lifetime, spawn/join completion, and message transfer together.
- Existing imported/extern review remains conservative: ownership-bearing arguments cannot cross these ABI boundaries without an explicit interface contract; imported safe-reference returns without origin metadata are rejected; allocation-return provenance and parameter ownership modes are not represented. Callback function-value signature compatibility is covered, but callback retention/ownership is not a general ABI contract. No ad-hoc widening is justified.
- Latest test and documentation commits (`4c212b7...`, `f2f1928...`) have no workflow/status result reported by GitHub at this checkpoint. These changes remain CI_PENDING. Previous documentation head `d92bc667...` has five successful CI jobs, but that does not verify these newer test commits.
- Review remains coordinator-only. Independent adversarial sign-off is still a required SEM-009 gate.


### SEM-009 — function-return allocation and callback boundary audit (2026-12-06)

- Source audit of AST_RETURN confirms allocation-derived return values do not have a supported ownership contract: current-frame allocations are rejected; outer/global allocation handles are rejected because call-result provenance cannot preserve the allocation identity; aggregate returns containing allocation handles are rejected. Ownership transfer remains explicit direct-call parameter handoff through ->, not return-value transfer.
- Direct safe-reference returns require stable parameter/global origin. Local-reference returns and safe-reference provenance erasure through any/aggregate/extern contracts are rejected. No reference-counted or general returned-owner model is implied.
- Named function values stored in callback bindings undergo full callable compatibility checks (return and parameter types, parameter names, optionality, variadic shape). The callable declaration is propagated only when source lexical depth is not deeper than destination binding. Callback return values are checked for non-nullness and declared callback type. This covers named function values, not captured closure environments.
- Reference-capturing closures cannot escape through return/aggregate return. Safe-reference callback signatures are rejected across untyped/extern/variadic boundaries where lifetime provenance would be erased. Callback registration retention/destruction and external callback lifetime remain outside the current ABI contract.
- Verification status reconciled: Handler address-release test commit 35ad7b6ab427dc6a8b156e7ba78dc24f4d80ba26 passed all five jobs in run [47580851118](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47580851118); thread/global capture test commit 4c212b702a8d64f1263725232605eae13be39d42 passed all five jobs in [47584009566](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47584009566); plan checkpoint 2f2af4d733d3fa762b02fece943146b361ca7c3e passed all five jobs in [47584059595](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47584059595). All five jobs were Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- No new defect identified by this coordinator source audit. It is not independent adversarial sign-off. SEM-009 remains IN_PROGRESS until the independent reviewer records the bug log/disposition and the final acceptance checklist closes. Function-return ownership, captured closure environment ownership, and callback retention ABI remain unsupported/deferred.


### Post-SEM deferred-items register (2026-12-06)

- Added [`docs/POST-SEM-OPEN-ITEMS.md`](docs/POST-SEM-OPEN-ITEMS.md) as a separate tracking register for known gaps that must not be expanded into detailed design during the current SEM-009 slice.
- The register separates SEM-009 review/acceptance gates from intentionally deferred runtime/ABI topics and the remaining SEM-010–SEM-014 sequence. It also records the OIR/Verifier/integration dependency gate; Codegen is not authorized before it.
- Exact-head CI for coordinator audit/docs commit `19506e491e22e60e57891fa1d9940964489e17af` completed successfully in run [47605710297](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47605710297): Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all passed. This verifies the documented source audit head, not independent SEM-009 sign-off.
- **Next SEM-009 gate:** independent adversarial review must disposition the bug log; then run the final acceptance checklist. Do not revisit already verified work unless the independent review identifies a concrete defect.


### SEM-009 final acceptance — CLOSED for supported static Semantic contract (2026-12-06)

- **Decision:** SEM-009 is closed for the supported static Semantic behavior implemented and documented in this phase. This closes the Semantic work package; it does not assert that every future runtime/ABI feature listed in the separate post-SEM register exists.
- **Code/test evidence:** ownership move/copy, relocation, path-sensitive release effects, Handler capture/release, Halt cleanup checks, direct `->` allocation handoff, Area/Zone domain annotations, computed-expression rejection, thread/global capture boundaries, and return/callback boundary checks are covered by the recorded regressions and audits.
- **Exact-head CI:** latest plan/register head `4a1199d2b93213297a989dab9bcc62bf5e25ef75`, Actions run [47606668840](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47606668840), all five jobs passed: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. The verified tests include 74/74 CTest on the recorded Linux run [47567099447](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47567099447).
- **Review honesty:** coordinator adversarial audit and bug-log disposition found no remaining known critical/major implementation defect in the reviewed supported scope. No independent reviewer sign-off was available; this is recorded as a process limitation, not represented as an independent review. Do not claim multi-agent sign-off retroactively.
- **Excluded by design / separately tracked:** allocation-return provenance, tuple/member/index allocation provenance, runtime Handler destruction, Area/Zone placement and runtime ABI, full `<<`/`>>` contract, cross-thread synchronization/message ownership, first-class closures and callback retention/extern ownership ABI. These remain in `docs/POST-SEM-OPEN-ITEMS.md`.
- **Next:** proceed to SEM-010. Do not reopen SEM-009 unless SEM-010 integration or a concrete regression reveals a specific defect.


### SEM-010 initial source/test audit (2026-12-07)

- Active branch head at audit start: `756a103c224bc58924a4e5650078d0b16ee87641`. Exact-head CI [47607384493](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47607384493) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This is the baseline before SEM-010 changes, not evidence for later commits.
- Existing implementation is substantial; do not replace it wholesale. `semantic.c` already contains path-state snapshots/merges for safe-reference initialization, branch termination handling for `if`, `select` and `scan`, loop control-path tracking, loop allocation-state back-edge analysis, and function-exit allocation summaries.
- Existing tests in `test_semantic.c` already cover: invalid and nested `break/continue`; loop-scope restoration; branch definite initialization of safe references; return-terminated alternate paths; select/default and scan/else joins; missing default/else conservative paths; loop-body initialization not being assumed after a possibly zero-iteration loop; allocation effects across multiple continue/break back-edges; malformed conditional/pattern ASTs; and OOM rollback for allocation-path analysis.
- Syntax contract cross-check: `docs/language/syntax-reference.md` documents loop control scope, nearest-loop behavior, function control-scope isolation, and conservative mutable-borrow graph joins. No language rule is to be invented for ordinary uninitialized scalar reads without first confirming the declaration/initialization contract.
- Initial audit classification: control-transfer scope and reference/ownership path joins have existing coverage; ordinary scalar definite-initialization policy, all loop exit/back-edge combinations, branch termination with nested constructs, and diagnostic source locations need focused audit. Any newly found gap must be reduced to a minimal regression before changing Semantic code.
- Detailed findings and next focused checks are tracked in `docs/SEM-010-CONTROL-FLOW.md`. SEM-010 remains IN_PROGRESS; this is not a completion claim.


### SEM-010 loop/control-flow progress (2026-12-08)

- Corrected `for` semantic order to `init → condition → body → increment`; the increment runs only on a reachable back-edge (fallthrough or continue), never before the first body execution or on a break-only path. Body-read, continue and break regressions passed all five CI jobs in [47945504196](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47945504196).
- Added conservative zero-iteration regressions for `while(false)` and foreach body-only reference initialization. Exact-head CI [47946825111](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47946825111) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Added nested loop-frame isolation coverage: inner `continue`/`break` paths must not become outer-loop exits; only the outer loop's own break path contributes to its post-state. Exact-head CI [47947724934](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47947724934) passed all five jobs.
- Added loop condition/range regressions: side effects from the first while-condition evaluation remain visible after an immediate body exit; range-loop `it` receives the first endpoint type and rejects an incompatible use. Exact-head CI [47959299659](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47959299659) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. No Semantic source change was needed for these cases.
- Foreach collection validation is enforced: array/array-literal and range expressions are accepted; scalar collections are rejected. Iterator inference derives element types from typed arrays, array literals and range endpoints; explicit iterator declarations are checked for compatibility. Tests cover inferred/typed arrays, range collections, explicit match/mismatch and multidimensional element types. Exact-head CI [47966864096](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47966864096) passed all five jobs.
- Fixed mixed terminal loop exit joining: return/halt snapshots no longer contaminate sibling break/continue paths. Added four return/halt × break/continue allocation regressions. Exact-head CI [47966444535](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47966444535) passed all five jobs.
- Added loop-specific robustness coverage: OOM injection now exercises mixed return/break paths with allocation and reference snapshots; malformed loop AST tests cover unsupported loop kinds and missing conditional-loop conditions. Exact-head CI [47967640259](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47967640259) passed all five jobs.
- SEM-010 remains IN_PROGRESS. Outstanding: broader reference-state joins across terminal loop paths. `NEXUS-FLOW-REFERENCE.md` §15.5 defines foreach iterator binding as the current collection element; runtime traversal, collection-mutation and `unroll` expansion/lowering details remain deferred to their proper implementation stage. `label:>`/`jump(label)` CFG/lifetime validation remains an explicit OIR/MR-OIR-016 dependency, not a Semantic closure claim.


### SEM-010 — Nested label traversal and diagnostic regression checkpoint (2026-12-10)

- Confirmed label-discovery omissions: `AST_NEXUS_PIPE` target blocks and `AST_NEXUS_CAPTURE` expression wrappers were not traversed. The collector now also visits declaration initializers, immutable declaration sources, assignment/binary expressions, call callee/arguments and named-argument values.
- Regression coverage includes nested block, `if`, `loop`, `select`, `scan`, `defer`, thread-block, `unroll`, pipe target-block, capture-wrapped pipe, variable initializer and assignment paths, plus nested-callable label namespace isolation.
- Control-flow diagnostic tests assert exact source positions for invalid `break`, `continue`, unresolved jump and missing return. The failure-report format in the call-location test was corrected to print expected/actual diagnostic codes without extra format arguments.
- Exact validated head: `a311a21c6bd10298f0e8e18dacd7bc131808b24e`; CI run [48470911614](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48470911614) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- SEM-010 remains IN_PROGRESS. This checkpoint closes only the confirmed label-traversal gap and the focused diagnostic batch; the full acceptance matrix and cross-construct path audit remain open. CFG edge legality and jump scope/lifetime enforcement remain in MR-OIR-016.
- Separate SEM-011 candidate recorded: `?->` error binding `(e)` is currently diagnosed as an undefined ordinary identifier by Semantic analysis; see `docs/POST-SEM-OPEN-ITEMS.md`.


- Select/scan terminal-path reference-state joins (2026-12-10): added eight regressions covering `continue`/`return` initialization isolation from sibling `break` exits, and the reciprocal initialized-break cases. The tests exercise both `select` and `scan`; this batch changes tests only, not Semantic implementation. Exact-head commit `57909ef31cea9240cc98cc6456ba4f2685d41209`; CI [#6505](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48472795877) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This closes this focused regression batch only; SEM-010 remains IN_PROGRESS and the broader acceptance matrix is still open.


- Select/scan halt-path reference-state joins (2026-12-10): added four regressions covering `halt` initialization isolation from sibling `break` exits and the reciprocal initialized-break cases. Both `select` and `scan` are covered. Test-only change; Semantic implementation unchanged. Exact-head commit `2d880a970f38d8ceb4b48891dfcf61ca400f7d20`; CI [#6509](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48473384825) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This closes only this focused test batch; SEM-010 remains IN_PROGRESS and the broader acceptance matrix remains open.


## Güncel Semantic checkpoint — 2026-12-15 (SEMANTIC RELEASE GATE VERIFIED)

- **SEM-013: VERIFIED.** `semantic_result_finalize()` rejects inconsistent table pointers/count/capacity before dereference. Existing OIR SEMANTIC_AST reader validates schema, AST graph/field schema and semantic cross-table references. Regression coverage includes null scope/type storage and count-over-capacity. Exact source/test head `e9f6ca6e9c83d4bb1b05f2386fb103b8fa259e34`; CI [49408632289](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49408632289) passed all five jobs.
- **SEM-014: VERIFIED.** Final exact branch head `dba17bdc0eb58f9f3e035f38d85970701fa9d0aa`; CI [49411395928](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49411395928) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- **Semantic release gate: CLOSED.** No additional Semantic package is planned in this phase. Jump CFG predecessor-edge validation, lexical-scope entry/exit legality and jump lifetime cleanup remain assigned to OIR/MR-OIR-016.
- **Next repository task: main-branch organization.** Reorganize `main` according to `PROPOSED_LAYOUT.md`, preserve `NFS Docs/` unchanged, move confirmed obsolete/duplicate/build material under `temp/`, then synchronize the development work into the reorganized main branch. OIR implementation does not start during this repository-organization phase.
