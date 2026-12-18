# OIR Verifier Specification

**Document ID:** OC2-OIR-VERIFIER-001  
**Status:** Independent stage implements validation for OIR_MODULE schemas 1.1–1.6. Schema 1.6 pointer/access/direct and transitive effect proof, recursive CALL-chain positive/negative fixtures and codec malformed-input cases are CI-verified. CI run `50045286247` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Schema 1.5 block-parameter/edge-argument SSA checks were CI-verified by run `49933804777`.  
**Date:** 2 November 2026  
**Related:** [OIR_MODULE.md](OIR_MODULE.md), [OIR_FORMAT.md](OIR_FORMAT.md), [OIR_SSA_PARAMETERS.md](OIR_SSA_PARAMETERS.md), [COMPILER_PIPELINE.md](../compiler/architecture/COMPILER_PIPELINE.md), [OCC_MODULE_ABI.md](../abi/OCC_MODULE_ABI.md)

## 1. Purpose

The OIR Verifier is an independent compiler stage that checks whether an `OIR_MODULE` artifact satisfies the structural, control-flow, SSA and type rules defined by the active OIR payload schema.

The verifier is a validation boundary between IR lowering/optimization and target-specific code generation. It does not repair, rewrite or silently normalize invalid OIR.

## 2. Pipeline contract

The required stage order is:

```text
Semantic AST
    |
    v
OIR Lowering
    |
    v
OIR Verifier
    |
    +---- if optimization is not requested ----+
    |                                          |
    |                                          v
    |                                        Codegen
    |
    +---- if --o1 / --o2 / --o3 / --o4 --------+
                         |
                         v
                   OIR Optimizer
                         |
                         v
                    OIR Verifier
                         |
                         v
                       Codegen
```

The first verification is mandatory. The post-optimization verification is mandatory whenever an optimizer transformation has produced a new OIR artifact. With no optimizer level specified, OCC skips optimization; there is no need to write an explicit `--o0` option.

## 3. Module identity and ABI

The verifier is an independent shared module:

- Module: `occ_oir_verify_stage`
- Module ID: `0x00010006`
- Stage ID: `OCC_STAGE_OIR_VERIFY`
- Common ABI: `OccStageModuleV1`
- Export: `occ_get_stage_module_v1()`

The verifier MUST use the shared OCC stage-module ABI documented in `OCC_MODULE_ABI.md`. It MUST NOT introduce a parallel verifier-specific public ABI such as a separate `OIRV_Verify()` entry point, report handle, allocator contract or export symbol.

The host owns input and output artifact buffers. The module may use private temporary allocations during processing, but must release them before returning and must not retain caller pointers. Diagnostics are sent through the invocation-scoped host diagnostic interface. The output is returned through the caller-owned output buffer and standard stage result.

Every public ABI structure follows the common ABI versioning and `struct_size` rules. ABI compatibility is checked by the OCC loader before invocation.

## 4. Input and output

### Input

Exactly one OIR container carrying:

- Artifact kind: `OIR_KIND_MODULE` (stable kind ID 5)
- Payload schema: OIR_MODULE 1.2 through 1.6; schema 1.3 signature records receive codec-level structural validation and CALL argument/return signature semantics are checked by the independent Verifier; schema 1.4 runtime-check obligations are validated against executable guards; schema 1.6 typed pointer, memory access and function-effect contracts are validated by the independent Verifier.
- Validity: `VALID`
- Matching compilation job identity

**Producer-stage gate:** the verifier accepts only explicitly registered OIR_MODULE producers: `OCC_STAGE_OIR_LOWERING` and `OCC_STAGE_OIR_OPTIMIZER`. The allow-list is centralized in `module/occ_stage_registry.h`; arbitrary, unknown and Verifier-produced input artifacts are rejected. The Optimizer DLL and host pass loop are still pending.

The verifier independently validates the envelope and payload, including schema 1.3 signature-table structure, schema 1.4 runtime-check obligation provenance and schema 1.5 block-parameter/edge-argument SSA contracts. Schema 1.6 validation includes pointer/pointee and LOAD/STORE access type equality, address-space capability checks, atomic metadata constraints and producer-declared effect upper-bound validation against direct and transitive effects. It validates CALL callee references, argument arity/types, return/result compatibility and calling convention. A host-provided artifact-kind hint is not a substitute for reading the artifact.

### Output

One OIR container carrying the same OIR_MODULE payload and sections, with producer-stage metadata identifying the verifier stage. The verifier must not silently repair or mutate the module.

The host validates the output envelope, kind, schema, producer stage, validity and job identity before passing it to Codegen or another consumer.

## 5. Validation layers

Validation is dependency-aware. A prerequisite failure must prevent unsafe downstream interpretation, while independent checks may continue when their inputs remain safe. Skipped checks must not be reported as successful.

### 5.1 Input and envelope validation

- OIR magic, container version and header size
- Artifact kind and payload schema version
- Total length, section bounds and required payload count
- Artifact validity and producer/job identity
- Unsupported required flags or sections
- Payload count, table bounds and string-table bounds

### 5.2 Structural validation

- Module table consistency and bounded counts
- Unique and valid function, block, value and instruction IDs
- Function/block ownership
- Entry-block ownership and validity
- Complete, non-overlapping instruction ranges
- Instruction-to-block ownership
- Valid operand references and opcode shape
- Required terminator placement and block termination

### 5.3 CFG validation

- Branch targets exist
- Edges remain within the owning function
- Predecessor/successor relationships are consistent
- Conditional branch operands have the required type and shape
- Terminators are valid and no ordinary instruction follows a terminator
- Reachability is distinguished from structural validity

### 5.4 SSA validation

- Every SSA value has one valid definition
- Every use references a defined value
- Same-block definitions precede their uses
- Cross-block definitions dominate their uses
- Unreachable blocks are not treated as reachable dominators
- Values whose dominance cannot be proven are rejected

### 5.4.1 Schema 1.5 block-parameter SSA

Schema 1.5 represents function parameters and CFG merge values through one block-parameter model. A block parameter defines its SSA value at block entry; function entry block parameters correspond one-to-one with the function signature. Every incoming branch edge supplies ordered edge arguments for the target block parameters.

The independent Verifier enforces:
- Each parameter value has exactly one definition origin and no instruction result may also define it.
- Entry parameter count and exact value types match the schema 1.3 function signature.
- The entry block has no CFG predecessor; its values are supplied by invocation.
- Every non-entry parameterized block has at least one structural predecessor.
- Each BRANCH/COND_BRANCH successor edge supplies exactly the target block's parameter count, in zero-based order.
- Each edge argument type exactly matches its target block parameter type.
- Edge argument values are available at the predecessor terminator: instruction results must precede the terminator in the same block, while block parameters must dominate the predecessor block.
- Structural predecessor edges are checked even when a predecessor is unreachable.
- Detached edge records, non-branch terminator references, invalid successor ordinals, missing/excess arguments and type mismatches are rejected.

The codec performs bounded table/range/canonical-order checks. The Verifier performs CFG, function-signature, type and SSA proof checks. The two responsibilities remain separate; Codegen does not perform or replace these checks. Parameterized lowering stays disabled until schema 1.5 tests pass on all CI platforms.

### 5.4.2 Schema 1.6 memory and effect contracts

Schema 1.6 is accepted only after its bounded codec checks. The independent Verifier then enforces:
- Every LOAD/STORE address operand is a POINTER value with exactly one pointer descriptor and a registered address-space descriptor.
- The pointer pointee type equals the memory-access type; LOAD result and STORE value types must equal that type.
- Access types must have byte-addressable representations. Boolean/bit, function and pointer types are not valid LOAD/STORE payload types in this increment.
- READ/WRITE capabilities must permit the operation. ATOMIC accesses additionally require the address-space ATOMIC capability.
- Atomic order/scope/type-width/alignment rules are enforced by the codec; the Verifier confirms that the selected address space permits atomic access.
- Function effect summaries are producer-declared upper bounds. Direct opcode and check-descriptor effects are derived, then propagated from callees to callers with a worklist that handles recursive call-graph components. A summary that omits any inferred effect is rejected; conservative over-approximation is accepted.
- Unknown external callees remain unsupported until an import effect contract exists.

The Verifier remains read-only. The 1.6 pass runs after structural, CFG, SSA/dominance and runtime-check prerequisites. Memory-sensitive optimizer transformations and executable LOAD/STORE lowering remain disabled until provenance/lifetime and target-support contracts are separately complete.

### 5.5 Type validation

- Opcode operand and result types are compatible
- Boolean conditions are boolean
- Scalar operation types match the active opcode contract
- Invalid signedness/type-kind combinations are rejected
- Schema 1.5 entry-block parameters match function signature parameter count and exact types
- Every non-entry parameterized block has at least one structural predecessor
- Every incoming CFG edge supplies exactly the target block parameter count and exact value types
- Edge arguments are available at the predecessor terminator under SSA same-block ordering and dominance
- Function entry blocks have no CFG predecessors; function invocation supplies their parameters

The verifier must enforce only semantics represented by the active OIR schema and registered opcode contracts. It must not invent missing function signatures, conversions, memory effects or language promotion rules.

## 6. Diagnostics and failure behavior

Source/IR validity failures are reported as diagnostics through the shared OCC diagnostic sink. They are distinct from infrastructure failures such as allocation failure, invalid invocation, incompatible ABI or internal verifier failure.

**Diagnostic code ranges (stable within the OIR Verifier):**

| Code | Meaning |
|---:|---|
| 8601–8606 | Artifact envelope, section, output-size and serialization failures |
| 8607 | Module resource limit or size arithmetic bound |
| 8608 | Verifier workspace allocation failure |
| 8609 | Malformed OIR payload / registered opcode wire-shape rejection |
| 8610 | Type record |
| 8611 | Block ownership or block instruction-range metadata |
| 8612 | Instruction coverage, overlap or instruction/block identity |
| 8613 | Function type or entry-block ownership |
| 8614 | SSA definition record |
| 8615 | Opcode operand shape / result contract (defensive verifier check; the OIR codec also checks this contract) |
| 8616 | Opcode operand/result type or implemented opcode semantics |
| 8617 | CFG edge and cross-function target ownership |
| 8618 | Missing or misplaced block terminator |
| 8619 | Reachability / dominance analysis |
| 8620 | SSA use ordering, undefined use or non-dominating definition |
| 8621 | Warning: defined SSA value has no uses |
| 8622 | Note: additional unused-value warnings omitted |
| 8623 | Additional invalid type-record errors omitted |
| 8624 | Additional invalid SSA-definition errors omitted |
| 8625 | Additional invalid record-local opcode type-contract errors omitted |

Validation diagnostics include numeric function, block, instruction, value and type identifiers in the message when the failing record makes them available. These are message context fields; the common OCC ABI remains unchanged. The shared diagnostic `hint` field carries two kinds of guidance where applicable: (1) which dependent validation passes were skipped after a prerequisite failure, and (2) a code-specific suggested correction beginning with `Suggested fix:`. Suggestions are advisory and describe the relevant OIR invariant; they do not rewrite the artifact or claim that a repair was applied. For example, an SSA-use diagnostic recommends defining the value earlier in the same block or in a dominating block, while a function-entry diagnostic recommends using a valid function type and an entry block owned by that function. Infrastructure failures remain distinct from invalid-source/IR diagnostics. The verifier aggregates independent invalid type records before entering structural validation. It reports up to 32 individual type-record errors (code `8610`) with their type IDs; if more exist, code `8623` reports the omitted count. After type validation succeeds, it independently checks SSA value records and reports up to 32 malformed definitions (code `8614`) with their value IDs; code `8624` reports any omitted remainder. Once the SSA value table passes, the verifier separately scans instruction result links and aggregates up to 32 instructions whose `result_value_id` does not point back to that instruction through the SSA definition record (also code `8614`, with instruction/value context); code `8624` reports any omitted remainder. If a prerequisite table or this reverse-link check fails, dependent structural/SSA/opcode/type/CFG/terminator/dominance/use passes are skipped. After the type and SSA tables and instruction result links pass, a bounded local-type preflight aggregates up to 32 independent constant/arithmetic type-contract failures (code `8616`) with instruction IDs; code `8625` reports omitted failures. This preflight reuses the same `validate_instruction_type_contract()` helper as the main instruction pass, so the rules are not duplicated. Other opcode semantics and CFG-dependent checks remain fail-fast until separately proven safe to aggregate.

Diagnostics should include, where available:

- Stable diagnostic code and severity
- Module/function identity
- Block ID
- Instruction ID
- SSA value ID
- A concise description

The verifier should collect all independent safe-to-check errors. If a structural failure makes a dependent analysis unsafe, that analysis is skipped and the report must not imply that it passed.

A verification failure must prevent the invalid artifact from reaching optimization or Codegen. A module execution failure is returned through the common stage status/result contract.

## 7. Immutability and determinism

- The input artifact is read-only.
- No repair, implicit conversion, reordering or canonicalization is performed by the verifier.
- The output preserves the original OIR sections and payload.
- Equivalent inputs and options produce deterministic diagnostics and output metadata, subject to the common job/provenance fields.
- The verifier is reentrant/stateless as declared by its module descriptor; invocation-local workspaces are not shared between jobs.

## 8. Resource limits

Current implementation limits (not language limits):

- Maximum 8,192 blocks per module
- Maximum 1,000,000 function records
- Maximum 1,000,000 instruction records
- Maximum 1,000,000 value records
- OIR string table maximum 16 MiB

The implementation must reject out-of-bound inputs before unsafe allocation or indexing. Limits may change only with corresponding tests and documentation.

## 9. Current implementation status

Implemented and tested:

- Independent `occ_oir_verify_stage` shared module using the common stage ABI
- OIR_MODULE 1.2 envelope and payload validation, including the schema-1.2 bit/byte representation type records
- Function/block ownership and entry-block validation
- Complete non-overlapping instruction-range validation
- Dependency-ordered internal validation passes: independent type-record validation, independent SSA value-record validation, structural records, SSA definition cross-checks, opcode/type plus CFG-edge checks, schema 1.5 block-parameter/edge-argument contracts, terminators, dominance/reachability and SSA uses
- Terminator, same-function CFG edge, opcode-shape and implemented scalar type checks
- OIR_MODULE 1.4 runtime-check proof: supported registry revisions, CHECK descriptor/operand identity, true-success/false-failure branch polarity, protected subject operand, dominance, terminal failure TRAP and exact fault payload mapping
- Unique SSA definitions, block-parameter value origins, same-block use order, edge-argument availability and cross-block dominance
- No silent repair or mutation; regression test proves input-buffer immutability and byte-for-byte preservation of payload plus metadata section data; verifier-produced artifact required by Codegen
- Advisory unused-SSA-value warnings are emitted only after all validity passes succeed; the Verifier still writes a valid OIR artifact, while the existing strict compilation warning gate may suppress final publication
- Independent type-record failures are aggregated (up to 32 individual diagnostics); overflow is reported with code 8623, and dependent validation passes are skipped
- Independent SSA value-record and instruction-result reverse-link failures are aggregated (up to 32 individual diagnostics each); overflow is reported with code 8624, and dependent validation passes are skipped
- Independent local type-contract failures for constant and arithmetic instructions are aggregated (up to 32 diagnostics, code 8616); overflow is reported with code 8625, and dependent structural/opcode/CFG/terminator/dominance/use passes are skipped
- Negative tests for cross-function CFG edges, incorrect entry ownership, missing terminators, duplicate SSA definitions, use-before-definition and non-dominating definitions
- Schema 1.5 tests: missing edge arguments, entry signature type mismatch, edge argument type mismatch, detached edge records and invalid successor ordinal
- Schema 1.5 positive fixtures: entry parameter, one-predecessor edge, diamond merge and loop backedge
- Windows, Ubuntu and macOS CI; Ubuntu ASan/UBSan and Valgrind
- Current input producer gate accepts only registered Lowering and Optimizer producer IDs; Optimizer stage ID 9 is registered, but the Optimizer DLL/driver loop is pending
- Stable verifier diagnostic codes 8607–8625 and numeric function/block/instruction/value/type context are implemented; representative exact-code regression cases are covered; warning code 8621 reports defined-but-unused SSA values with value ID context

Recorded CI runs: `41375777590` and `41382501057` (59/59 CTest in the recorded Ubuntu run); `41387462122` validates the six-pass decomposition across Windows, Ubuntu and macOS, with Ubuntu ASan/UBSan and Valgrind successful; `41389527526` validates the diagnostic-code regression suite across all three platforms and passes Ubuntu ASan/UBSan plus Valgrind; `41389854136` validates multi-section payload preservation and input immutability across all three platforms and passes Ubuntu ASan/UBSan plus Valgrind; `41390062454` validates exact diagnostics for type records, instruction coverage and opcode/result type mismatches across all three platforms, with Ubuntu ASan/UBSan and Valgrind successful. The cleaned test-source revision `41390126322` also passes Windows, Ubuntu and macOS build/test, Ubuntu ASan/UBSan and Valgrind.

Remaining Verifier scope (not represented completely by the current OIR schema or lowering contract):

- Complete source-map validation, including source-span provenance and mapping consistency across all emitted OIR entities
- Full language-wide conversion and numeric-promotion validation. Current CAST record-local type contract is not a substitute for the complete Nexus Flow conversion/promotion matrix.
- Aggregate/array/map layout and access validation, pending their normative OIR and Semantic representations.


## 9.1 Diagnostic severity and advisory warnings

The common OCC diagnostic collector distinguishes notes, warnings, errors and fatal diagnostics. Warnings are advisory diagnostics, not errors: they are retained and surfaced to the caller with warning severity. The current compilation policy applies a strict warning gate, so any warning can suppress final output publication even though the stage itself may successfully produce a valid intermediate artifact. Errors and fatal diagnostics also block output. Collector allocation failure or diagnostic-limit exhaustion remains a host-side failure and blocks output.

The Verifier currently emits warning `8621` when an SSA value has a valid definition but no uses, capped at 32 individual warnings per module. Independent invalid SSA value records are also aggregated (code `8614`, up to 32 records); omitted records are counted by code `8624`. The message identifies the SSA value ID; the hint recommends removing the corresponding source declaration when the value represents an unused source variable, or removing the dead computation. If more than 32 values are unused, note `8622` reports how many additional warnings were omitted. Because OIR currently has no reliable source-variable name mapping in this pass, the diagnostic deliberately says “SSA value” rather than guessing a source identifier. This warning runs only after structural, definition, opcode/type, CFG, terminator, dominance and SSA-use validation succeeds. It never changes the artifact.

## 10. OCC optimizer profile policy

Optimizer selection is controlled by OCC command-line options:

| Option | Profile |
|---|---|
| no optimizer option | Optimization skipped |
| `--o1` | Basic optimization |
| `--o2` | Standard optimization |
| `--o3` | Advanced optimization |
| `--o4` | Aggressive optimization |

There is no required `--o0` option. If no optimization option is supplied, OCC does not invoke the Optimizer stage.

Only one optimization level may be selected per compilation. Repeated or conflicting optimization-level options are rejected as a CLI argument conflict. Each profile selects a defined set/order of passes. Higher levels permit more costly transformations; they do not promise faster output in every workload.

Optimization must preserve observable program behavior. The OIR Verifier runs after any optimizer-produced artifact and before Codegen. These CLI/profile rules are an accepted design decision; implementation and tests are tracked separately in `TASKS.md`.

## 11. Required test matrix

- Valid OIR_MODULE acceptance
- Invalid envelope, unsupported version and malformed section rejection
- Invalid IDs, references, ownership and table ranges
- Missing/misplaced terminators
- Cross-function CFG edge rejection
- Duplicate SSA definition and undefined use rejection
- Same-block use-before-definition rejection
- Valid dominating cross-block use acceptance
- Diamond-CFG non-dominating use rejection
- Type mismatch and invalid condition rejection
- Resource-bound and overflow cases
- Deterministic diagnostics and exact verifier error codes/context for representative malformed OIR cases
- Input immutability / output payload preservation
- Windows, Linux and macOS builds
- ASan/UBSan and Valgrind where available
- OCC pipeline test `occ_host_verifier_failure_blocks_codegen`, using a deliberately rejecting Verifier module and asserting that OIR_MODULE publication and Codegen outputs remain absent.
- Optimizer integration test proving post-pass verification is mandatory and accepts only the registered Optimizer producer stage (deferred until the Optimizer stage exists).

## 12. Evolution rule

When OIR_MODULE adds function signatures, block parameters, memory/effect metadata, conversions or source maps, this specification and the verifier tests must be extended before those features are accepted by downstream Codegen. Unknown executable semantics must fail closed.


## 13. Bounded record-local type contracts (NEG/CMP/CAST)

The verifier's shared `validate_instruction_type_contract()` helper also covers:

- `NEG`: numeric result and one value operand with exactly the result type.
- `CMP_EQ/NE/LT/LE/GT/GE`: boolean result and two value operands with matching operand types.
- `CAST`: non-function result type, value source operand, and a type operand that resolves to the result type (also non-function).

These checks are safe for bounded aggregation after the type, SSA-value and instruction-result tables pass. The preflight and full instruction pass call the same helper; they must not maintain separate opcode type rules. Up to 32 local errors use 8616; omitted records use 8625. CFG, terminator, dominance and SSA-use passes remain skipped when this preflight fails. CALL callee/signature, calling-convention, argument arity/type and result/return compatibility are validated by the dedicated schema 1.3 call checks. LOAD/STORE semantic contracts remain deferred until explicit memory metadata and effects are modeled.


### Runtime-check type support boundary

- The independent Verifier currently accepts the scalar target-range check only when its source and target are representable by the existing integer/byte OIR types.
- The string byte-index registry descriptor remains reserved, but executable string bounds guards are rejected until OIR defines a length-bearing UTF-8 string value/type. A fixed byte block or arbitrary non-function type is not sufficient to prove runtime byte length or embedded-NUL-safe bounds.
- A failure TRAP block must have exactly one CFG predecessor: the failure edge of its associated COND_BRANCH. This prevents direct or alternate CFG entry into the fault path.
- The TRAP fault ID must match both the selected fault descriptor and the check-kind descriptor's registered fault ID.
