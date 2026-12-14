# SEM-011 — Nexus Flow constructs and module boundaries

**Status:** VERIFIED for the current C Semantic contract  
**Branch:** `refactor/c-core-roadmap`  
**Exact source/test head:** `1061a6785a646e9a51a4fd53167fa7afc38dd30a`  
**CI:** [#6526 / 49376883255](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49376883255), attempt 2 — all five jobs passed.

## Scope audit

This package checks that Nexus Flow-specific AST forms are validated in the Core Semantic layer without absorbing OS/Thread runtime behavior or inventing runtime contracts.

| Area | Existing implementation / regression evidence | Result |
|---|---|---|
| `?-> (e)` catch binding | `semantic.c` catch-local scope and annotation; `check_nexus_catch_error_binding_scope()` covers in-block use, no leakage and outer-name restoration. | VERIFIED; detailed in [SEM-011-CATCH-BINDING.md](SEM-011-CATCH-BINDING.md). |
| Rules / apply / on | `check_extended_ast_semantics()` parses and checks a valid ruleset with barrier, trigger, always/default, `apply rules(...)` and `on Ruleset.Event`; negative cases cover unknown ruleset, unknown handler/event and duplicate event names. `check_malformed_rule_ast()` covers incomplete AST payloads. | VERIFIED |
| Unroll | `check_extended_ast_semantics()` covers valid `unroll(3) -> loop(...)`; fractional count is rejected. Malformed `AST_UNROLL` payload is also covered by the malformed-node checks. | VERIFIED |
| Loop / rolling forms | Parser represents loop variants using `AST_LOOP` with explicit loop-type fields (infinite, condition, three-part and collection). Existing control-flow and allocation-effect regressions cover loop condition, iteration, back-edge, break/continue and cleanup behavior. Rolling's three-part form is not a separate Semantic AST node. | VERIFIED for the represented loop contract; no separate retry runtime guarantee is claimed. |
| Handler / flow / relocation | `check_handler_capture_semantics()` covers capture type, duplicate/self capture, ownership release, borrow restrictions, stream transfer, relocation, tuple transfer and branch joins. | VERIFIED for supported static Semantic behavior |
| Thread block / Thread module | `check_thread_api_is_module_call()` and `check_thread_block_value_captures()` cover named thread blocks, spawn/listen/send/receive/done calls, target resolution, duplicate/invalid targets and prohibited local/resource/reference captures; global capture cases are explicitly tested. | VERIFIED for static Semantic boundary; not a runtime race-freedom guarantee |
| OS / hardware-facing Core intrinsics | `check_intr_semantics()`, `check_irq_reg_semantics()` and `check_intrinsic_semantics()` cover argument count/type, handler resolution, register operation/name/value, memory and port intrinsic constraints. | VERIFIED for declared static argument/shape rules |
| Malformed Nexus / intrinsic AST | `check_malformed_nexus_and_argument_ast()` and `check_malformed_intrinsic_ast()` reject incomplete or invalid node payloads. | VERIFIED |

## Architectural boundaries

- Core Semantic validates syntax identity, operand/type/arity shape, local binding, static ownership/capture rules and references to declared functions/handlers.
- Thread and OS module calls remain module-owned interfaces. Static capture checks do not prove runtime scheduling, synchronization, race freedom, OS privilege, hardware availability or target support.
- The `?-> (e)` binding uses provisional `any` because the normative reference does not define a concrete error payload type. Runtime error representation and ABI remain open design topics.
- Three-part rolling/retry syntax is represented as the existing loop AST. This verification does not claim a runtime retry policy beyond the loop syntax and Semantic rules.
- Jump CFG predecessor edges, lexical-scope entry/exit legality and lifetime cleanup remain assigned to OIR/MR-OIR-016 as recorded by SEM-010; they are not pulled into SEM-011.

## Verification

The exact source/test commit is `1061a6785a646e9a51a4fd53167fa7afc38dd30a`. CI run #6526 attempt 2 passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. The first macOS attempt was cancelled and was rerun successfully; the final attempt is green. The complete CTest suites and sanitizer/memory-check jobs therefore validate the existing SEM-011 regression set at this exact head.

## Closure

SEM-011 is **VERIFIED** for the documented static C Semantic contract. Runtime error ABI, runtime Thread/OS guarantees, target-specific hardware support and other explicitly unspecified runtime behavior remain deferred; they are not hidden Semantic acceptance criteria. Next package: **SEM-012 — Diagnostics**.
