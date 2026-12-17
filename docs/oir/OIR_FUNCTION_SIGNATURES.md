# OIR Function Signatures — Schema 1.3

**Status:** Schema 1.3 signature/CALL contract remains stable; schema 1.5 block-parameter SSA representation is implemented in the codec and independent Verifier. CI run `49933804777` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).  
**Scope:** Function type signatures and the prerequisites for verified `CALL` instructions  
**Related:** [OIR_MODULE.md](OIR_MODULE.md), [OIR_OPCODE_REGISTRY.md](OIR_OPCODE_REGISTRY.md), [OIR_VERIFIER_SPEC.md](OIR_VERIFIER_SPEC.md)

## 1. Problem

OIR_MODULE 1.2 represents a function type as an `OIR_MODULE_TYPE_FUNCTION` type record with zero bit width and zero flags. The function record refers to that type ID, but the type record carries no return type, parameter types, calling convention or function attributes.

The schema 1.3 signature table supplies the missing function contract. The independent Verifier now checks the callee, argument count and types, return/result presence and calling convention for schema 1.3 CALL instructions. Parameter SSA origins remain a separate prerequisite for lowering parameterized function definitions; this increment does not claim that parameter values are represented in function bodies.

## 2. Compatibility decision

These records are implemented in OIR_MODULE schema **1.3**. The writer emits 1.3 only when `OirModuleInput.schema_minor` is explicitly set to 3; legacy/default writers remain on 1.2 until their producers provide signatures. Keep the existing 1.2 type, function, block, value, instruction, operand and string record layouts unchanged. A 1.3 reader must continue to accept 1.1 and 1.2 payloads under their existing rules. A 1.2 reader must reject 1.3.

The 1.3 payload header grows from 36 to 44 bytes by appending two counts after the existing seven counts:

| Offset | Width | Field |
|---:|---:|---|
| 36 | 4 | function_signature_count |
| 40 | 4 | parameter_type_count |

The new tables are serialized after the existing string table, in this order:

1. Function signature records.
2. Parameter type ID records.

All fields are little-endian. No native C struct serialization is permitted.

## 3. Function signature record

Each signature record is 24 bytes:

| Offset | Width | Field | Rule |
|---:|---:|---|---|
| 0 | 4 | function_type_id | Unique ID of an existing FUNCTION type record |
| 4 | 4 | return_type_id | Existing non-FUNCTION type ID; zero means void |
| 8 | 4 | first_parameter_type | Zero-based index into the parameter type ID table |
| 12 | 4 | parameter_count | Number of parameter type IDs |
| 16 | 4 | calling_convention | Stable OIR calling-convention ID; zero is reserved/invalid |
| 20 | 4 | flags | Registered generic function attributes only |

Exactly one signature record must exist for every FUNCTION type used by a defined or declared function. A FUNCTION type without a signature is invalid in schema 1.3. Duplicate signatures for one function_type_id are invalid. Non-FUNCTION types must not have signature records.

The return type is either void (ID zero) or a valid non-FUNCTION type. Parameter types must be valid non-FUNCTION types. Function types are not accepted as direct parameter or return types in this first increment; function pointers/closures require an explicit later representation rather than implicit recursion.

## 4. Parameter type table

Each entry is one 32-bit type ID. Parameter lists are slices into this table.

- Every range must be in bounds using checked arithmetic.
- Signature parameter ranges must not overlap.
- Every parameter type ID must resolve to an allowed non-FUNCTION type.
- Unreferenced entries are invalid; the table is the canonical compact storage for signature parameters.
- A zero-parameter signature has `parameter_count = 0` and `first_parameter_type = 0`.

This table stores signature types only. Schema 1.5 pairs these types with entry-block parameters whose value origins and indices are explicit; the independent Verifier checks exact count and type correspondence.

## 5. Initial calling-convention registry

Schema 1.3 initially defines:

| ID | Name | Meaning |
|---:|---|---|
| 1 | `nexus_internal` | Target-neutral NEXSUS Flow language calling convention |

IDs 2 and above remain unassigned until their ABI semantics are documented. Host ABI names must not be inferred from the machine running OCC. Target-specific register/stack assignment remains a backend responsibility.

Initial function flags are zero-only. Unknown bits are rejected. Attributes such as variadic, noreturn, purity, unwind behavior and external linkage are not silently inferred; they require separately specified semantics and flags.

## 6. Function records and CALL

The existing function record continues to reference its `function_type_id`. In schema 1.3, that ID must resolve to a FUNCTION type with exactly one signature record.

The existing CALL operand shape remains:

1. Operand 0: FUNCTION reference.
2. Operands 1..N: argument VALUE references.

Verifier rules now implemented for CALL:

- The callee function ID must resolve.
- The callee's function type must resolve to exactly one signature.
- Argument count must equal the signature parameter count.
- Each argument value type must equal the corresponding parameter type ID.
- If the signature return type is void, CALL must have no result.
- If the signature return type is non-void, CALL must define a result whose type ID exactly matches the signature return type.
- The caller and callee calling conventions must be compatible under the explicit OIR rule; initial schema 1.3 permits only convention ID 1.
- Cross-module/external function references remain unsupported until imports/extern declarations have a separate resolution contract.

No implicit conversions are performed by CALL. Required conversions must be explicit CAST/conversion instructions before the call.

## 7. Parameter SSA values are now represented by schema 1.5 block parameters

A function signature describes the contract, not the incoming SSA values. Before lowering functions with parameters, OIR must add an explicit parameter-origin representation for SSA values, including:

- Owning function ID.
- Zero-based parameter index.
- Exactly one parameter value for every signature parameter.
- Matching parameter value type.
- No parameter-origin values in a function without parameters.
- No duplicate or missing parameter indices.

This must be designed with the canonical block-parameter SSA model. Do not encode function parameters as fake constants, synthetic instructions or undocumented entry-block operands.

Schema 1.3 signatures remain backward-compatible. Schema 1.5 adds the canonical entry-block value origins and CFG edge arguments. Parameterized lowering remains disabled until the schema 1.5 Verifier and test matrix pass CI.

## 8. Implementation status and remaining tests

### Codec tests

- Valid void and scalar-return signatures.
- Valid zero-parameter and multi-parameter signatures.
- Unknown calling-convention ID and unknown flags rejected.
- Signature referencing a non-FUNCTION type rejected.
- Missing and duplicate signatures rejected.
- Invalid return/parameter type IDs rejected.
- Function type used by a function but missing its signature rejected.
- Out-of-range and overlapping parameter slices rejected.
- Unreferenced parameter-type entries rejected.
- 1.1/1.2 compatibility preserved; 1.2 reader rejects 1.3.

### Verifier tests

- CALL argument-count mismatch rejected.
- CALL argument-type mismatch rejected.
- Void/non-void result mismatch rejected.
- CALL result type mismatch rejected.
- Invalid callee reference rejected.
- Calling-convention mismatch rejected.
- Valid direct call accepted.
- Parameter SSA origin checks remain gated until their schema increment is implemented.

## 9. Remaining implementation sequence

1. ~~Implement schema 1.3 header/count handling and signature/parameter table codec.~~
2. ~~Add codec-level structural validation and backward-compatibility tests.~~
3. ~~Add signature lookup accessors and exact function-type-to-signature validation.~~
4. ~~Extend the independent Verifier with signature-table checks.~~
5. ~~Add CALL type/arity/result validation.~~
6. ~~Record the final CI result for the CALL result-presence regression cases.~~ CI run 49544495165 passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
7. [x] Accept the canonical block-parameter + edge-argument SSA model and schema 1.5 wire layout; see [OIR_SSA_PARAMETERS.md](OIR_SSA_PARAMETERS.md).
8. [x] Complete independent Verifier invariants and positive/negative schema 1.5 tests; CI run `49933804777` passed across supported platforms.
9. [ ] Only after codec, Verifier and CI closure, enable parameterized direct-call lowering and multi-function modules.

No step may bypass the independent Verifier. Codegen remains downstream and is not changed as part of this schema work.
