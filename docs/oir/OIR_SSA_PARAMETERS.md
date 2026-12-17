# OIR Function Parameters and Block-Parameter SSA — Design Study

**Document ID:** OC2-OIR-SSA-PARAMETERS-001  
**Status:** Accepted canonical SSA design; OIR_MODULE schema 1.5 codec/API, independent Verifier invariants and positive/negative test matrix complete. CI run `49933804777` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).  
**Scope:** Incoming function parameter values and SSA merge values at CFG joins  
**Related:** [OIR_MODULE.md](OIR_MODULE.md), [OIR_FUNCTION_SIGNATURES.md](OIR_FUNCTION_SIGNATURES.md), [OIR_VERIFIER_SPEC.md](OIR_VERIFIER_SPEC.md)

## 1. Problem statement

OIR_MODULE schema 1.3 stores function signatures and parameter types, but it does not identify the incoming SSA values inside a function body. The current Verifier therefore cannot prove that a function body receives exactly the values described by its signature.

The same missing concept appears at control-flow joins: the current value model has no block parameters and no edge arguments. A value selected from different predecessor paths cannot be represented as canonical SSA merge data without inventing instructions or relying on undocumented operand conventions.

These are one SSA-model problem, not two unrelated features. Function parameters are the parameters of a function's entry block; merge values are parameters of other basic blocks.

## 2. Goals

- Represent every incoming function parameter as a typed SSA value.
- Represent SSA merge values at arbitrary basic blocks.
- Make the definition point of a block parameter explicit and deterministic.
- Make values supplied along each CFG edge explicit.
- Preserve exact type identity; no implicit conversion is performed by the Verifier.
- Allow the independent Verifier to prove arity, type, ownership, definition and use invariants.
- Preserve schema 1.1–1.4 readers and writers without changing their record layouts.
- Avoid synthetic CONST/PARAM instructions and undocumented branch operand encodings.

## 3. Recommended logical model

Use one canonical block-parameter model for both function inputs and CFG merges:

1. Every block may declare an ordered list of block parameters.
2. A function's entry block parameters are its function parameters.
3. Every incoming CFG edge to a parameterized block supplies one ordered argument for each target block parameter.
4. A block parameter defines an SSA value at the beginning of its block.
5. A function entry block's parameter list must exactly match its schema 1.3 function signature.

This is the conventional block-argument form of SSA. It avoids a separate function-parameter value mechanism and gives the Verifier one uniform rule for entry inputs and merge values.

### 3.1 Block-parameter records

Candidate fixed-width record (16 bytes; candidate only):

| Field | Width | Meaning |
|---|---:|---|
| block_id | 4 | Owning block |
| parameter_index | 4 | Zero-based position in that block |
| value_id | 4 | SSA value defined by this block parameter |
| flags | 4 | Reserved; zero until a registered semantic is defined |

Canonical order is (block_id, parameter_index). Indices are contiguous from zero within each block. A value may appear in exactly one block-parameter record.

The existing value record remains unchanged. A value whose defining_instruction_id is zero is valid only if exactly one block-parameter record defines it. All other values must retain exactly one instruction definition. This preserves the existing value table while making the alternate definition origin explicit in a versioned table.

### 3.2 Edge-argument records

Candidate fixed-width record (16 bytes; candidate only):

| Field | Width | Meaning |
|---|---:|---|
| terminator_instruction_id | 4 | Branch terminator supplying the arguments |
| successor_index | 4 | Zero-based successor position in that terminator |
| argument_index | 4 | Zero-based position in the target block parameter list |
| value_id | 4 | SSA value supplied on this edge |

Canonical order is (terminator_instruction_id, successor_index, argument_index). Records are present only for actual edge arguments. The target block is derived from the corresponding successor operand of the terminator; it is not duplicated in this record.

Successor ordinals follow the existing terminator operand contract:
- BRANCH: successor 0.
- COND_BRANCH: successor 0 is the true target; successor 1 is the false target.

The current branch and conditional-branch operand layouts remain unchanged. Edge arguments live in a separate versioned table, not as an overloaded suffix of the operand array.

## 4. Required invariants

### 4.1 Definition and identity

- Every block-parameter record references an existing block and existing value.
- Block and parameter IDs are in range; per-block parameter indices are unique and contiguous.
- A block-parameter value has defining_instruction_id = 0.
- No instruction-defined value may also appear as a block parameter.
- Every value has exactly one definition origin: one instruction or one block parameter.
- Block-parameter values are owned by the same function as their block.
- A block parameter cannot be defined by more than one block.

### 4.2 Function entry and signature

- Every defined function has an entry block.
- The entry block's block-parameter count equals the function signature's parameter count.
- Entry parameter indices correspond one-to-one to signature parameter indices.
- Each entry block parameter value type exactly equals the corresponding signature parameter type.
- A zero-parameter function has no entry block parameters.
- Function declarations/imports, if introduced later, must not be treated as definitions with missing entry parameters.

### 4.3 CFG edge arguments

- Each edge-argument record references an existing terminator and a valid successor ordinal.
- The terminator must actually target a block with the referenced parameter list.
- For each edge, argument indices are contiguous from zero.
- The function entry block is not a branch target; its parameters are supplied only by the function invocation.
- Every non-entry block with parameters has at least one structural predecessor.
- Every incoming edge to a parameterized non-entry block supplies exactly the target block's parameter count.
- An edge to a block with no parameters supplies zero arguments.
- Every edge argument value exists and has exactly the type of its corresponding target block parameter.
- Duplicate, missing, excess, detached or non-canonical edge arguments are rejected.
- An unreachable predecessor is still a structural predecessor and must satisfy the same arity/type contract.

### 4.4 SSA availability and dominance

- A block parameter is available at the beginning of its block.
- Uses within the block may reference its block parameters without an instruction definition.
- A block parameter may be used in blocks dominated by its defining block.
- An edge argument must be available at the end of the predecessor block: an instruction-defined value must be defined before the terminator; a block parameter must dominate the predecessor block.
- Backedges are validated by the same predecessor-end availability rule; no special relaxation is allowed.
- Existing same-block ordering and cross-block dominance rules remain in force for instruction-defined values.

## 5. Wire-format evolution

The accepted wire version is OIR_MODULE schema 1.5. The 68-byte header appends `block_parameter_count` at byte offset 60 and `edge_argument_count` at byte offset 64. The two 16-byte-record tables follow the existing schema 1.4 runtime-check payload, first block parameters then edge arguments. Existing record widths and schema 1.1–1.4 layouts remain unchanged.

The codec must:
- use checked arithmetic for table sizes and offsets;
- reject unsupported flags and non-canonical table ordering;
- validate all table ranges before exposing a view;
- preserve old schema read/write behavior;
- reject new table data when the schema version does not declare it.

The public C view/input structures may gain appended fields, following the repository's ABI/versioning policy. No native C struct is serialized directly.

## 6. Verifier pass ordering

1. Decode and range-check the new tables.
2. Validate block-parameter ownership, ordering and unique value definition origins.
3. Validate entry-block parameter/signature correspondence.
4. Validate edge-argument references, successor mapping, arity and exact types.
5. Build the CFG using the existing CFG analysis.
6. Validate block-parameter availability and edge-argument SSA availability/dominance.
7. Run the existing instruction use/dominance checks with block parameters recognized as definitions at block entry.

If a prerequisite table fails, dependent SSA/CFG checks are skipped and diagnostics must state that they were skipped rather than implying success.

## 7. Required test matrix

### Positive cases

- Zero-parameter function with zero entry block parameters.
- One-parameter and multi-parameter functions with exact signature type matches.
- One block parameter passed from a single predecessor.
- Diamond CFG with a merge block receiving one value from each predecessor.
- Multiple block parameters with exact ordered edge arguments.
- Loop header block parameters with valid backedge arguments.
- Block parameter used in its own block and in a dominated successor block.
- Multiple functions with disjoint parameter/value ownership.

### Negative cases

- Missing, duplicate, out-of-order or non-contiguous block parameter index.
- Block parameter references unknown block/value.
- Same value defined by both an instruction and a block parameter.
- Parameter value with nonzero instruction definition.
- Entry parameter count/type differs from function signature.
- Entry parameter present for a zero-parameter signature.
- Missing, duplicate, excess or detached edge argument.
- Edge argument references an invalid terminator/successor.
- Edge argument type differs from target block parameter type.
- Edge argument is undefined, defined after the predecessor terminator or does not dominate the predecessor.
- Cross-function block/value ownership mismatch.
- Unsupported schema version, truncated tables, integer overflow and non-canonical record ordering.
- Legacy schema 1.1–1.4 fixtures remain accepted unchanged and do not acquire implicit parameter semantics.

All positive and negative cases must run through the independent OIR Verifier. Codec acceptance alone is not sufficient.

## 8. Alternatives rejected or deferred

- Synthetic PARAM instruction: rejected because function inputs become fake executable instructions and complicate ordering/effects.
- Function-only parameter table plus separate phi instruction: deferred because it duplicates SSA definition mechanisms and creates two merge semantics.
- Append edge arguments to the existing operand list: rejected for this increment because it overloads opcode operand counts and risks breaking existing decoders.
- Treat signature parameter types as implicit entry values: rejected because a type does not identify an SSA value or establish its definition/use/dominance.
- Block parameters without explicit edge arguments: rejected because the Verifier cannot prove which predecessor value reaches a merge.

## 9. Accepted decision and implementation gate

The canonical block-parameter + edge-argument model and the 16-byte record layouts are accepted. Schema 1.5 is the selected wire increment. Successor ordinals follow the registered BRANCH and COND_BRANCH operand contracts. Function declarations/imports remain outside this increment; schema 1.5 models defined functions with entry blocks only.

Implementation layers:
1. [x] Append-only schema 1.5 header and table layout plus C input/view/accessor API.
2. [x] Codec structural checks for canonical record order, ranges, unique parameter value origins and exact definition-origin correspondence.
3. [x] Independent Verifier entry signature/type matching, block ownership, incoming-edge arity/type and SSA availability/dominance rules.
4. [x] Positive and negative codec/Verifier fixtures, including diamond and loop backedge coverage.
5. [x] CI on Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; run `49933804777` passed 5/5.

Parameterized lowering remains disabled until all five layers pass CI. This schema increment does not enable general multi-function lowering or imports.
