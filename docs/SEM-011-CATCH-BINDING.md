# SEM-011 — Catch-local error binding (`?-> (e)`)

**Subtask status:** VERIFIED  
**Branch:** `refactor/c-core-roadmap`  
**Normative source:** `NEXUS-FLOW-REFERENCE.md` §26.4

## Contract

The error-flow operator `?->` accepts the syntax-level marker `(e)`. The identifier `e` is an implicit binding available inside the associated catch block. It is not an ordinary expression to be resolved in the surrounding scope.

## C implementation

In `omnicore-sdk/src/c/parser/semantic.c`, the `AST_NEXUS_FLOW` path handles `TOKEN_ELSE_FLOW` when a catch block exists and the right-side identifier is exactly `e`:

1. Analyze the left operand.
2. Enter a temporary Semantic scope associated with the flow node.
3. Register an implicit local `e` slot with provisional type `any`.
4. Record the Semantic annotation for the syntax-level identifier.
5. Analyze the catch block while the binding is visible.
6. Exit the temporary scope so `e` cannot leak beyond the catch block.

The AST representation is unchanged. The temporary scope wraps the catch block and is removed immediately afterward.

## Payload boundary

The language reference defines where the error binding is available, but does not yet define a concrete error payload type or runtime error ABI. Therefore `any` is used as a provisional Semantic type. This change does not claim that runtime error values, OS errors or file-operation error payloads have a finalized representation.

## Regression coverage

`omnicore-sdk/src/c/tests/test_semantic.c::check_nexus_catch_error_binding_scope()` contains three Parser-to-Semantic cases:

- `echo(e)` inside `?-> (e) { ... }` is accepted.
- `e` referenced after the catch block is rejected when no outer binding exists.
- An outer `e` remains visible after the catch block ends.

## Verification evidence

- Exact source/test head: `1061a6785a646e9a51a4fd53167fa7afc38dd30a`.
- GitHub Actions run [#6526 / 49376883255](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49376883255), attempt 2.
- All five jobs passed: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- The initial macOS attempt was cancelled; the failed-job rerun executed macOS successfully. The final exact-head attempt is green.

## Scope boundary

This closes the catch-local binding defect only. It does not by itself close every item in the broader SEM-011 package (Core vs OS/Thread module boundaries, intrinsic/module ownership and other Nexus Flow constructs). Those remain subject to the SEM-011 audit. OIR and Codegen remain gated by the full Semantic release sequence.
