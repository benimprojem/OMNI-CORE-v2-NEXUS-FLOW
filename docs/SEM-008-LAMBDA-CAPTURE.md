# SEM-008 — Lambda Capture Contract

**Status:** Parser/AST, Semantic value capture, immediate-call reference capture, same-or-shorter-scope local reference-capturing closure storage, direct escape rejection, and direct lambda-call argument validation are implemented. Conditional creation/rebinding of closures, aggregate/indirect storage, and full SEM-008 verification remain open. Runtime/codegen closure materialization is not claimed at this Semantic stage. Lambda expressions still have the current `any` expression annotation; this increment validates local storage lifetime, not inferred callback-signature compatibility or invocation through a stored lambda variable.  
**Branch:** `refactor/c-core-roadmap`

## Goals

Provide predictable closure behavior without implicit lifetime extension, hidden copies, garbage collection, or ambiguity with Nexus Flow's existing `_>` relocation operator.

## Syntax

```nxf
f:[value, &borrowed](parameters) > expression
f:[value, &borrowed](parameters) {
    statements
}
```

The capture list is optional. No list means no outer bindings are captured.

## Capture modes

| Form | Meaning | Lifetime |
|---|---|---|
| `[name]` | Copy a copyable value at closure creation | Independent of the original binding |
| `[&name]` | Borrow the original binding | Closure must not outlive the borrowed binding |

Only explicitly listed outer bindings are visible to the lambda. Lambda parameters shadow same-named outer bindings. Duplicate entries are invalid.

## Exclusions in this phase

- No implicit capture.
- Semantic creates a separate lambda-scope binding for ordinary value capture and preserves callback signature metadata; allocation handles, ownership-bearing values, and already borrowed safe-reference bindings are rejected. Runtime closure storage/copy emission remains a later backend concern.
- Reference capture is accepted for an immediately invoked lambda, or for a closure stored directly in a local declaration initializer when every captured binding outlives the destination. The destination Slot retains the shared-borrow origins until its scope ends. Returning, copying, rebinding, or passing such a closure to a call is rejected. Longer-lived/indirect storage remains unsupported.
- No ownership/move capture yet. Closure destruction and deterministic resource release must be specified before adding that third mode.
- No automatic heap allocation or garbage collection is introduced by this contract.

## Examples

```nxf
f:main() {
    v:base!i32 = 10;
    v:delta!i32 = 3;

    v:by_value = f:[base](n!i32) > base + n;
    v:first = by_value(2);
    # Reference borrow exists only during this immediate invocation.
    v:second = (f:[&delta](n!i32) > delta + n)(4);
}
```

Block body:

```nxf
v:limit = 100;
v:clamp = f:[limit](value!i32) {
    if (value > limit) { ret limit; }
    ret value;
};
```

Invalid cases:

```nxf
v:missing = f:() > outer;           # no implicit capture
v:duplicate = f:[x, x]() > x;       # duplicate capture
v:resource = f:[area_handle]() > 1; # ownership handle cannot be copied
```

Target rule: a reference-capturing closure must not outlive the referenced binding. Current implementation accepts immediate invocation and direct local-initializer storage only when the captured owner has an equal or longer lexical lifetime than the destination. Borrow origins are attached to the destination Slot; return, copy, reassignment, and callback argument escape are rejected. Indirect storage and control-flow merges remain closed.

## Implementation order

1. Extend AST with an ordered capture-entry node (name + value/reference mode).
2. Parse an optional capture list between `f:` and `(parameters)`; preserve existing empty-capture syntax.
3. In Semantic, resolve each capture against the enclosing scope before entering the lambda-local scope; reject missing/duplicate/non-capturable bindings.
4. Materialize `[name]` as an independent copied binding in the lambda scope.
5. Reject unlisted outer-scope identifier use. Keep lambda parameters local and shadowing. Preserve callback signature metadata when capturing function values.
6. Allow `[&name]` in a direct local declaration initializer only when the captured owner outlives the destination; attach every capture origin to the destination Slot's shared-borrow graph.
7. Reject direct return, copy, reassignment, and callback-argument escape for closures with reference captures. Keep aggregate/indirect storage and branch-merge propagation disabled until separately modeled.
8. Parser, AST ownership/destruction, Semantic positive/negative, OOM, and cross-platform CI regressions for the supported subset must remain green.

## Next Semantic increment — closure-origin lifetime analysis

The supported local-storage increment uses the existing borrow graph and a small Slot flag rather than a general-purpose escape-analysis framework. Next extension should remain conservative:

1. Each closure expression records the lexical scope identity/depth of every reference capture. The record is metadata only; it does not own the captured binding or extend its lifetime.
2. When a closure is assigned to a local binding, its capture-origin set is attached to that binding. Reassignment replaces the set; control-flow joins conservatively union the possible origins.
3. A closure may be stored only where every referenced binding is guaranteed to outlive the destination. Returning a closure, storing it into longer-lived/indirect storage, or passing it to a call with unknown retention behavior is an escape sink and is rejected when it contains a reference capture.
4. Passing a reference-capturing closure may be allowed only when the callee's Semantic contract explicitly proves non-retention for that parameter. Until such a contract exists, unknown callback parameters are treated as escaping.
5. Scope exit invalidates origins from that scope. Any surviving closure binding that still contains such an origin is a diagnostic, not an implicit lifetime extension.
6. Value captures do not contribute borrowed origins. Ownership/move capture remains a separate future feature and must define destruction/cleanup before implementation.

The origin set must be copied, merged, and destroyed with the same rigor as existing borrow metadata. OOM injection must cover every allocation point, and branch-merge tests must prove that a reference captured on only one path is still treated as potentially borrowed.

**Next tests:** owner/destination lifetime mismatch; multiple reference captures with one owner and distinct owners; conditional closure creation/rebinding; nested closure propagation; field/index storage rejection; OOM at each appended BorrowOrigin allocation. Do not widen the supported storage boundary until these tests and cross-platform CI pass.

## Verified implementation subset

- Explicit capture parsing and AST serialization roundtrip are covered, including AST destruction and deserialization of the new capture node.
- Semantic value capture creates a separate binding and preserves callback signature metadata.
- Immediate reference capture installs a scoped shared borrow. Direct local-initializer storage installs persistent shared BorrowOrigin entries on the destination Slot and requires the owner to outlive the destination. Return, copy, reassignment, tuple/aggregate storage, callback-argument escape, resource handles, and safe-reference values are rejected. Borrow-origin snapshots preserve the closure marker and union shared origins across control-flow merges.
- Direct lambda calls validate positional and named arguments, required/default parameters, argument count and argument types.
- Semantic OOM injection covers 38 allocation sites in the lambda-capture fixture. The five CI jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind) passed for [run 46362708033](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362708033); the AST fixture also passed all five jobs in [run 46362809915](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362809915).

## Acceptance tests

- Value capture sees the creation-time value even if the outer binding later changes.
- Immediate reference capture observes the original binding; the borrow is released at invocation end.
- Local reference-capturing closure storage is accepted only in a direct initializer with a safe lexical lifetime; return, copy, reassignment, tuple/aggregate storage, and call-argument escape are rejected. Branch snapshots preserve the marker conservatively. Reference capture is immutable in this phase.
- Empty list rejects any outer variable reference.
- Duplicate and unresolved capture entries fail with source-located diagnostics.
- Lambda parameter shadowing does not require a capture.
- Allocation handles and safe-reference bindings cannot use ordinary capture modes.
- Nested lambdas require their own explicit captures; no implicit transitive capture.
- Direct lambda invocation validates positional/named arguments, required/default parameters, count and type.
- AST destruction and Semantic OOM injection remain leak/double-free safe.
