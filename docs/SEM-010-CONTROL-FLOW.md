# SEM-010 — Control-flow and path-sensitive validation

**Status:** IN_PROGRESS  
**Branch:** `refactor/c-core-roadmap`  
**Scope:** C Semantic implementation only. No OIR or Codegen work is authorized by this task.

## 1. Existing baseline

The current Semantic implementation already has meaningful control-flow machinery. The first audit found:

- `if/elsif/els` snapshots and merges reference initialization state, and preserves the non-terminating path when another branch returns.
- `select/default` and `scan/else` merge branch states; absent a catch-all arm, the unchanged incoming state is retained as a possible path.
- `loop` tracks break/continue control paths and allocation effects across back-edges. Safe-reference initialization performed only inside a loop is not assumed after the loop, because the body may execute zero times.
- Function bodies establish their own loop/control scope; nested functions do not inherit an enclosing loop's break/continue authority.
- Function return completeness, malformed conditional/pattern AST checks, and OOM rollback paths have existing regression coverage. A concrete omission was found and fixed: statement/block halts were not recognized as terminating paths by the function-return completeness helper.

Baseline source files:
- `omnicore-sdk/src/c/parser/semantic.c`
- `omnicore-sdk/src/c/tests/test_semantic.c`
- `docs/language/syntax-reference.md`

Baseline commit: `756a103c224bc58924a4e5650078d0b16ee87641`  
Baseline CI: [47607384493](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47607384493) — Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all passed.

## 2. Acceptance matrix

| Area | Existing evidence | Remaining audit / action |
|---|---|---|
| if/elsif/els path joins | Reference-init snapshot merge tests | Check nested branch + terminating-path combinations and location assertions |
| select/default | All-path and missing-default reference initialization tests | Check invalid/duplicate/default ordering and termination combinations |
| scan/else | All-path, missing-else, guarded false-path and terminating-arm joins | Enum exhaustiveness is not yet source-reliable: the scan subject loses nominal enum identity in the active Semantic function context; see the finding below |
| loop zero-iteration | `while(false)` and foreach body-only initialization are rejected after the loop | Range-loop and condition-side-effect trace remains; loop-else only if supported by syntax |
| break/continue | Outside-loop, nested-loop, nested-function, nested inner continue/break isolation and scope-restoration tests | Continue mixed allocation/reference exits and verify each path updates loop exit state exactly once |
| return/halt | Return branch joins and function return completeness tests | Audit nested blocks/loops and unreachable suffixes |
| allocation/borrow joins | Existing path-state and back-edge allocation tests | Confirm all exit classes (fallthrough, break, continue, return, halt) merge conservatively |
| diagnostics | Existing Semantic diagnostics | Assert source location for representative control-flow errors |
| malformed AST / OOM | Existing malformed conditional/pattern and allocation OOM tests | Ensure new paths fail closed and clean up snapshots |

## 3. Rules for this phase

1. Do not add a second control-flow engine; extend existing snapshots and loop state only when a concrete defect is reproduced.
2. Do not assume ordinary scalar definite-initialization semantics from pointer/reference checks. First reconcile the language reference and current declaration contract.
3. A loop may execute zero times unless its condition/construct semantics prove otherwise; no body-only assignment or ownership action becomes definite after the loop.
4. A branch join includes every reachable predecessor. Terminating predecessors do not contribute a post-branch state; a missing default/else contributes the unchanged incoming state.
5. Any OOM or state-merge failure must fail closed and must not publish partial SemanticResult state.
6. Every confirmed defect receives a minimal positive/negative regression, focused test, full exact-head CI and a failure record if a run fails.

## 4. Next focused checks

- Trace all AST_LOOP forms (condition, unconditional, range/collection) from parser construction through Semantic exit-state handling.
- Cross-check loop condition side effects and zero-iteration behavior.
- Exercise mixed exit paths: break vs fallthrough, continue vs break, return vs fallthrough, halt vs ordinary exit.
- Verify nested loops and nested functions preserve the active loop frame.
- Added line/column assertions for invalid `break` and `continue` diagnostics (2:5), and a regression asserting missing-return diagnostic location at the function declaration (1:1). An initial test-source formatting error (literal `\\n`) was corrected in `68f3b670b51e82563fedc1a59b1d413d14408575`; its rerun passed all five CI jobs in [47931724592](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47931724592).
- Confirmed defect: function return completeness omitted `AST_NEXUS_HALT` (`?;`) and `AST_BLOCK_HALT` (`}?;`) even though both terminate the execution context. Added positive regressions for non-void functions ending in each halt form; the helper now recognizes both as terminating paths.
- Confirmed defect: `semantic_statement_contains_break()` inspected only the first statement of an AST block. A later `break` inside an otherwise infinite loop could be missed, incorrectly classifying the loop as divergence and allowing a non-void function to omit its return. The helper now walks every statement in the block; a regression requires the function to report missing return when a later `break` makes the loop exit possible.
- Nested-loop termination regressions: `break` hidden under `if` and `select` must make the outer infinite loop fallthrough-capable; a `break` owned by a nested loop must not make the outer loop fallthrough-capable. Added in `042f74fab8b7011ccb9632a239c771f00401213f`; exact commit CI [47934078151](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47934078151) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind).
- Loop-order regression: a `for` increment must execute after the body, not before its first execution. Added body-read, `continue`, and `break` cases; implementation and all five CI jobs passed in [47945504196](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47945504196).
- Zero-iteration regressions: initialization performed only inside `while(false)` or foreach body is not definite after the loop. Exact-head CI [47946825111](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47946825111) passed all five jobs.
- Nested loop-frame isolation: an inner loop's `continue`/`break` paths must not be recorded as exits of the outer loop; the outer loop's own break path initializes the reference used after the infinite loop. Regression commit `bab432644f61fd619daded45e7b7a40340393550`; exact-head CI [47947724934](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47947724934) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Condition/range loop coverage: a side effect in the first while-condition evaluation is preserved even when the body exits immediately; a range loop binds `it` using the first endpoint's type and rejects an incompatible use. Exact-head CI [47959299659](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47959299659) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Confirmed foreach collection validation gap: Semantic previously accepted a scalar as the collection because it checked only that iterator and collection AST fields existed. It now accepts array/array-literal or range collections and rejects scalar collections. The body-only reference-initialization regression now uses a real array. Exact-head CI [47959585739](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47959585739) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Foreach iterator typing: implicit iterator identifiers infer the element type from typed arrays, array literals and range endpoints; explicitly declared iterator types are checked against the collection element type. Multidimensional arrays consume one dimension per iteration. Regressions cover typed/inferred arrays, range collections, matching/mismatched explicit iterator types and nested array element types. Exact-head CI [47966864096](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47966864096) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Mixed terminal loop exits: found and fixed a path-join defect where a `return`/`halt` branch's allocation snapshot could be merged into a sibling `break`/`continue` exit. Loop post-state now uses only recorded back-edge and break snapshots; terminal function exits stay on their own exit records. Four regressions cover return/halt crossed with break/continue. Exact-head CI [47966444535](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47966444535) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Loop robustness: OOM fault injection now traverses a mixed return/break loop that mutates both allocation and reference snapshots; malformed-AST tests cover unsupported loop kinds and missing conditional-loop conditions in addition to missing bodies/foreach fields. Exact-head CI [47967640259](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/47967640259) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Added six reference-state join regressions at `09df8b04548dfa8b94401464a5e3a94154851128`: continue-only initialization must not leak into a break exit; initialization on a break exit must remain independent of continue, return, and halt snapshots. Positive and negative cases cover each terminal-path pair. These are regression tests only; the exact-head CI result is pending. The initial run failed because two fixtures used unsupported `return` spelling; Nexus Flow uses `ret;`. Corrected those fixtures in `87cee5a771948d8684c56c500d11acfbbf7b0468`; this was a test-source syntax issue, not a semantic implementation failure. Exact-head CI [48257140636](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48257140636) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Reference-state joins across the terminal loop paths were exercised by the six regressions from `09df8b04548dfa8b94401464a5e3a94154851128`. Exact-head CI [48257140636](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48257140636) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This closes that focused test batch; the broader matrix and remaining SEM-010 closure gate are still open. The normative `NEXUS-FLOW-REFERENCE.md` §15.5 defines the foreach binding as the current collection element; runtime traversal details, collection mutation behavior and `unroll` expansion/lowering remain outside this Semantic static-type check and must be settled before their implementation stage.
- Unreachable suffixes are intentionally skipped by the Semantic walker after a terminating statement (`AST_BLOCK` stops when `control_flow_terminated` is set). This preserves the existing rule that unreachable expressions do not emit ordinary Semantic diagnostics; parser syntax errors are still handled before Semantic. Structural input validation is covered at the Semantic DLL boundary: `semantic_stage_module.c` reconstructs the AST through `oir_ast_artifact_read_frontend_ast()`, whose reader validates the field schema, graph structure and scalar ranges; the stage then builds its node index before calling `semantic_check()`. `ast_validate()` is not called directly by `semantic_check()`, but this is not a pipeline gap because the OIR frontend reader performs the relevant input checks. Audit disposition: closed; no duplicate recursive validator added to SEM-010.
- Foreach extension commit `7a3e24f875b649588c05a33f774399ac53a6d603` added typed dynamic-array and Map value iteration. Map values remain heterogeneous (`any`); explicit narrowing is rejected. Regression commit `06981f1784081f678f6a3bdb15901fb17654a45a` added dynamic-array wrong-type and Map narrowing negative cases plus fractional unroll-count rejection. These commits were created by the GitHub ref update API. The later exact-head CI [48257140636](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48257140636) includes the dynamic-array/Map and unroll regressions and passed all five jobs. The malformed-AST regression for a non-loop `AST_UNROLL` target was added at exact head `4a9e3a8420518fdf388bf6ca0fca4f856cb863d3`; the fractional-count source regression is also included. CI run [48073474228](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48073474228) exposed a fixture syntax error: local dynamic-array dimensions belong before the type marker (`data[]!i32`), not after it (`data!i32[]`). The implementation was not implicated by the failure; the fixture was corrected in the follow-up commit. The later exact-head CI [48257140636](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48257140636) passed all five jobs.

- Allocation/reference-state joins across `select` and `scan` loop exits: added `allocation_select_break_continue_paths` and `allocation_scan_break_continue_paths`. Each regression checks that a `break` path releasing an allocation is not incorrectly conflated with a sibling `continue` path that reads it, and that the post-loop alias state is rejected conservatively. Exact-head CI [48259089476](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48259089476) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This confirms the latest regression batch; the overall SEM-010 closure gate remains open.

- Range endpoint side-effect coverage: added negative regressions for allocation effects in both the start and end expressions of `loop(start..end)`. The endpoint function `cleanup_global_area()!i32` releases a global allocation and returns a numeric endpoint; using the invalidated alias after the range expression must be rejected. The first run exposed that the test incorrectly expected success: semantic analysis correctly reported the stale allocation handle. Assertions now expect one semantic error. Latest test commit `e7452acb09b5e7933217f8641121a8f07d8f9590`; exact-head CI run [48330138067](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48330138067) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. The range-endpoint regression batch is validated.

## 5. Explicit boundary discovered during audit

- Function-local label existence is now checked by Semantic after the complete function body has been analyzed. Forward and backward references are accepted; labels from another function do not satisfy a jump. This is name existence only, not CFG edge or lexical-scope/lifetime validation.
- **Open Enum-scan finding:** a parser-produced `enum:State` used as a function parameter (`choice!State`) reaches `AST_SCAN` with `get_expr_type()` reporting `!i32`; the active function Semantic context does not expose a matching `SLOT_ENUM` to `semantic_pattern_enum_slot()`. Consequently the current source-level path cannot reliably establish enum exhaustiveness, and exhaustive enum arms must not be treated as a terminal join without `else`. A prototype that reused the coverage helper's result was reverted after the exact-source regression still reported a missing return. Resolve preservation/lookup of nominal enum identity first, then add source-level positive/negative tests for exhaustive coverage and all-terminal arms.

The syntax reference specifies `label:>` and `jump(label)` as general intra-function basic-block transfers, including forward/backward edges, and requires lexical-scope/lifetime validation. It also explicitly points to **MR-OIR-016** for the OIR counterpart and tests. The current Semantic AST handler only checks that the jump target name is non-empty; its comment says a later control-flow validation pass resolves targets, but no such resolver was found in the Semantic source tree during this audit.

Disposition:
- Do not claim label/jump target or lexical-scope validation is implemented by SEM-010's current branch/loop path-state analysis.
- Keep CFG edge resolution and jump scope/lifetime enforcement in the OIR/MR-OIR-016 gate, where basic blocks and predecessor edges can be represented correctly.
- Before OIR work begins, ensure the open-items register explicitly carries this dependency; do not silently broaden SEM-010 into an ad-hoc second CFG implementation.

## 6. Closure gate

SEM-010 may be marked VERIFIED only after the matrix is dispositioned, confirmed defects are fixed with regressions, focused tests and exact-head CI pass, and the completion plan / syntax reference / dashboard agree. Unsupported or target-runtime behavior must be listed as deferred rather than guessed.
- Normative-reference alignment: the Semantic implementation and regression suite already support foreach over fixed arrays, dynamic arrays and Map values. Updated `NEXUS-FLOW-REFERENCE.md` §§8.5 and 15.5 to make that contract explicit: arrays yield their element type (one dimension consumed per iteration), Map yields values as `any` without exposing keys, and ranges derive the iterator type from their endpoints. Map iteration order and mutation-during-iteration behavior remain unspecified; Map literals and generic key/value types remain unsupported. This is a documentation alignment, not a new runtime guarantee.
- Parser-layer ordering regression: `select default` followed by another arm is rejected in Parser and tested in the Parser suite, not Semantic. The stale Semantic fixture was removed. Exact-head CI run [48338365175](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48338365175) passed all five jobs (Windows, Ubuntu, macOS, ASan/UBSan and Valgrind).
