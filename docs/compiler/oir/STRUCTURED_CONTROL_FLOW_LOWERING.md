# OIR Structured Control-Flow Lowering

**Document ID:** OC-OIR-LOWER-CFG-001  
**Version:** 1.0.00  
**Status:** Normative lowering design gate — implementation increment 1 complete  
**Implementation language:** C11  
**Source contract:** NEXUS FLOW AST + SemanticResult  
**Output contract:** OIR_MODULE schema with block parameters and edge arguments

## 1. Purpose

The source-level lowerer supports straight-line scalar expressions/locals, multi-statement if/elsif/else bodies, and fallthrough joins for pre-existing locals. Differing SSA values are merged through typed OIR block parameters and one edge argument per reachable fallthrough predecessor. The first terminating-branch increment passed CI run `50516735297`; the join implementation and independent Verifier integration passed exact CI run `50937716274` on Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Loop AST nodes, break/continue, and foreach remain pending.

This document defines the next OIR lowering increment. It does not change NEXUS FLOW syntax or Semantic rules. Semantic remains the authority for type, ownership, borrow, lifetime and control-flow legality. Lowering converts the validated Semantic AST into explicit OIR CFG and SSA values.

## 2. Scope and order

Implement in this order:

1. [Complete] Multi-statement blocks and if/els with explicit terminating/non-terminating path tracking. The first increment supports branch-local declarations, assignments, nested if/elsif and returns; both arms must terminate. Branch local environments are snapshotted/restored so values cannot leak between arms. Test `multi_statement_if_source` passed exact CI `50516735297` (5/5).
2. [Implemented initial subset] SSA joins for pre-existing locals using OIR block parameters and edge arguments. The current conservative implementation creates join parameters only for pre-existing locals that the branch AST may assign; locals proven untouched retain their existing SSA IDs. Proving identical incoming IDs when assignments occur in multiple branches remains a follow-up canonicalization.
3. Nested conditional branches and early-return paths.
4. loop_type=1 while loops.
5. loop_type=2 for loops, including correct init/condition/increment placement.
6. loop_type=0 infinite loops, including break-only exits.
7. break and continue, including nested-loop ownership and correct continue target.
8. loop_type=3 foreach only after array/map/range/string iteration and runtime-check lowering have an explicit OIR contract.

Unsupported AST forms continue to fail closed. No parser grammar change is part of this work.

## 3. SSA environment

The lowering state is a deterministic mapping from Semantic symbol ID to the current OIR SSA value ID plus its OIR type ID. A lexical declaration creates a new mapping entry; reassignment creates a new SSA value version and updates the mapping for the current control-flow path.

A control-flow edge carries a complete ordered argument vector for the destination block's parameters. Parameter order is deterministic and based on the stable local-environment order, not hash iteration or pointer order.

At a join:
- Consider only reachable incoming edges.
- If every incoming edge carries the same SSA value ID for a local, retain that ID without a block parameter.
- If incoming values differ, create one block parameter with the exact OIR type and one edge argument per reachable predecessor.
- If a local is not definitely initialized on every reachable predecessor, lowering rejects the SemanticResult/AST combination; it must not invent a value.
- A terminating predecessor (return, unreachable, function halt) contributes no join edge.
- Stable block/value/instruction IDs are assigned in source traversal order.

The workspace must own bounded arrays for block parameters, parameter type IDs, edge arguments, local-environment snapshots, predecessor state and loop frames. Every capacity/size calculation is checked before writing. OOM or capacity exhaustion returns a status with no published partial artifact.

## 4. Multi-statement if/els

Each branch starts from an independent copy of the pre-branch local environment. Branches are lowered in source order. A branch may fall through, return, break, continue or terminate through a nested control-flow construct.

A join block is emitted only if at least one branch can fall through. Its current initial implementation creates typed block parameters for pre-existing locals and emits a complete edge-argument vector from each fallthrough predecessor. A branch that returns does not receive a synthetic edge to the join. Locals statically proven untouched by every branch bypass a parameter. More general equivalence of independently produced incoming SSA values is not inferred. elsif is lowered as a deterministic nested condition chain; it must not duplicate evaluation of earlier conditions.

## 5. Loop CFG

### While (loop_type=1)

- Preheader branches to the loop header.
- Header block parameters carry loop-carried locals.
- Condition is evaluated in the header and emits COND_BRANCH(body, exit).
- Body fallthrough and continue flow to the header with a complete back-edge argument vector.
- break flows to the exit block.
- The exit block receives merged values from the condition-false edge and all reachable break edges.

### For (loop_type=2)

- Initializer executes exactly once in the preheader.
- Header block parameters carry values read by the condition/body/increment and modified across iterations.
- Condition executes in the header.
- Body fallthrough and continue flow to a dedicated increment block.
- Increment executes only on those reachable back-edges, then branches to the header.
- break bypasses increment and branches to the exit.
- Return paths do not reach increment or exit.

### Infinite (loop_type=0)

- Preheader branches to the header.
- Header branches to the body.
- Body fallthrough and continue branch back to the header.
- An exit block exists only when a reachable break exists.
- If no reachable break exists, the loop has no normal fallthrough successor.

### Break/continue ownership

A stack of loop frames binds each break and continue to the innermost active loop. For for, continue targets the increment block; for while and infinite loops, it targets the header. Nested loop frames must not leak exits to outer loops. Each edge supplies the exact destination block parameter vector.

## 6. Foreach boundary

loop_type=3 accepts arrays, maps, ranges and strings in Semantic. The current source OIR lowerer does not yet have a complete iteration protocol for these categories. Foreach lowering remains rejected until array/map/string representation, index/iterator advancement, bounds checks, runtime-check obligations, and iteration termination are defined in OIR. Do not lower foreach as a generic pointer loop or silently assume contiguous storage.

## 7. Runtime checks and metadata

- Preserve Semantic conversion records and runtime-check obligations.
- Runtime-check subject/check/branch/trap instruction IDs must refer to emitted instructions after lowering.
- Any runtime-check protocol that cannot be represented exactly in OIR causes lowering to fail closed.
- Preserve source-origin mapping for every emitted instruction, including synthetic CFG instructions; synthetic nodes use the owning AST control-flow node as origin.
- The independent Verifier remains responsible for CFG, block-parameter, edge-argument, SSA dominance and OIR metadata integrity.

## 8. Required tests

- [Implemented/tested] Multi-statement branch with local assignment and post-join return; differing incoming SSA values produce a typed block parameter and complete edge arguments. Exact CI `50937716274` passed 5/5.
- Different values from both arms produce one typed block parameter and complete edge arguments.
- Same value on both arms avoids an unnecessary parameter.
- One arm returns; only the fallthrough arm reaches the join.
- Nested if/elsif/els with deterministic condition evaluation.
- While loop with loop-carried value and correct back-edge/exit arguments.
- For loop proving init executes before the first condition and increment executes only after body fallthrough/continue, never after break/return.
- Infinite loop with and without reachable break.
- Nested loops prove break/continue target the innermost loop.
- Definite initialization and type mismatch fail closed.
- Capacity/OOM failure leaves output unpublished and all workspace counters reset or documented.
- Independent OIR Verifier accepts every successful output and rejects malformed block parameter/edge argument fixtures.
- CLI integration test stops after OIR Verifier; no Codegen is required for this gate.

## 9. Completion gate

The OIR control-flow lowering increment is complete only when items 1–7 in the scope are implemented and tested, the independent Verifier accepts every generated module, source-map/conversion/runtime-check obligations remain valid, and exact CI passes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. Foreach remains a separate explicit gate until its storage/runtime contract is ready.
