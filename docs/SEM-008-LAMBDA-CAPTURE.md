# SEM-008 — Lambda Capture Contract

**Status:** Parser/AST, Semantic value capture, immediate-call reference capture, and direct lambda-call argument validation are implemented. Stored/escaping reference-capture lifetime analysis and full SEM-008 verification remain open. Runtime/codegen closure materialization is not claimed at this Semantic stage.  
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
- Reference capture is accepted only for an immediately invoked lambda; the borrow is scoped to that invocation. Stored/escaping reference-capturing closures are rejected until closure escape/lifetime tracking is implemented.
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

Target rule: a reference-capturing closure must not outlive the referenced binding. Current implementation accepts only immediately invoked reference-capturing lambdas. Stored/escaping closures remain rejected until escape analysis tracks closure origins through storage, assignment, return, callback passing, and control-flow merges.

## Implementation order

1. Extend AST with an ordered capture-entry node (name + value/reference mode).
2. Parse an optional capture list between `f:` and `(parameters)`; preserve existing empty-capture syntax.
3. In Semantic, resolve each capture against the enclosing scope before entering the lambda-local scope; reject missing/duplicate/non-capturable bindings.
4. Materialize `[name]` as an independent copied binding in the lambda scope.
5. Reject unlisted outer-scope identifier use. Keep lambda parameters local and shadowing. Preserve callback signature metadata when capturing function values.
6. Keep `[&name]` restricted to immediate invocation with a scoped shared borrow. Extend to stored closures only after closure-origin tracking through assignment, return, callback passing, and branch merges.
7. Parser, AST ownership/destruction, Semantic positive/negative, OOM, and cross-platform CI regressions for the current subset are green; broader closure lifetime and ownership rules remain open.

## Verified implementation subset

- Explicit capture parsing and AST serialization roundtrip are covered, including AST destruction and deserialization of the new capture node.
- Semantic value capture creates a separate binding and preserves callback signature metadata.
- Immediate reference capture installs a scoped shared borrow; stored/escaping references, resource handles and safe-reference values are rejected.
- Direct lambda calls validate positional and named arguments, required/default parameters, argument count and argument types.
- Semantic OOM injection covers 38 allocation sites in the lambda-capture fixture. The five CI jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind) passed for [run 46362708033](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362708033); the AST fixture also passed all five jobs in [run 46362809915](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46362809915).

## Acceptance tests

- Value capture sees the creation-time value even if the outer binding later changes.
- Immediate reference capture observes the original binding; the borrow is released at invocation end.
- Stored/escaping reference capture is rejected; reference capture is immutable in this phase.
- Empty list rejects any outer variable reference.
- Duplicate and unresolved capture entries fail with source-located diagnostics.
- Lambda parameter shadowing does not require a capture.
- Allocation handles and safe-reference bindings cannot use ordinary capture modes.
- Nested lambdas require their own explicit captures; no implicit transitive capture.
- Direct lambda invocation validates positional/named arguments, required/default parameters, count and type.
- AST destruction and Semantic OOM injection remain leak/double-free safe.
