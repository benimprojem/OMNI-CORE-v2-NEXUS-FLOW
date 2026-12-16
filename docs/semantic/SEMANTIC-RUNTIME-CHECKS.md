# Semantic Runtime-Check Requirements

**Status:** Normative Semantic-side requirements. OIR execution, schema and rejection behavior are specified in [OIR_RUNTIME_CHECKS.md](../oir/OIR_RUNTIME_CHECKS.md). This document remains the source-language/Semantic contract and does not authorize Codegen work.

## 1. Purpose

Some Nexus Flow operations are valid for all compile-time constants in range but can fail for values known only at runtime. Semantic analysis must preserve those obligations for downstream stages instead of allowing them to disappear between the AST and OIR lowering.

This draft covers two independent operations:

1. Checked scalar conversion to `char` or `rune`.
2. Runtime bounds checking for `str[index]` byte access.

They share the need to preserve a runtime precondition, but their conditions and operands are different. They must not be collapsed into one vague "conversion" or "memory access" rule.

## 2. Current implementation evidence

- `SemanticResultConversion` already records the AST cast node, source type ID, destination type ID, explicit/implicit conversion kind and operand ordinal.
- The Semantic pass rejects compile-time constants outside the `char` or `rune` target range.
- A non-constant value is currently accepted by the scalar range predicate; the conversion record preserves source and destination types, but it does not explicitly say that a runtime check is mandatory.
- `AST_INDEX_ACCESS` receives a Semantic annotation whose result type is `byte` for `str` targets.
- Constant negative string indexes and known-length out-of-range constant indexes are rejected.
- A runtime-computed string index currently has no explicit SemanticResult runtime-bounds-check record.
- Annotation flags and conversion flags are closed sets in both the SemanticResult validator and SEMANTIC_AST codec. Adding a new bit without updating both contracts would be rejected. These fields must not be repurposed implicitly.

## 3. Checked scalar conversion

### 3.1 Required value rules

| Conversion target | Runtime-valid values |
|---|---|
| `char` | Integer/scalar value in 0..255 |
| `rune` | Unicode scalar value U+0000..U+D7FF or U+E000..U+10FFFF |

A value in U+D800..U+DFFF is never a valid `rune`.

- A compile-time constant outside the target set is a Semantic error.
- A compile-time constant inside the target set requires no runtime range check.
- A value not proven constant requires a runtime check before the narrowed/typed value is committed.
- `char -> rune` is range-safe because every byte value is a Unicode scalar.
- Runtime `rune -> char` requires a check that the value is at most U+00FF.
- Runtime integer -> `char` and integer -> `rune` require their respective checks.
- The check must not silently wrap, truncate, clamp, replace with zero, or substitute U+FFFD.

The ordinary explicit integer-cast rules for conversions whose destination is an integer type are outside this checked-target contract. Floating-point conversions to/from `char` and `rune` remain excluded by the language contract.

### 3.2 SemanticResult representation requirement

The existing conversion record identifies the cast and its source/destination types. It is useful and should remain the canonical conversion record. However, downstream code must not have to guess whether a checked target conversion needs a runtime guard solely from an implementation-specific type-name heuristic.

The proposed extension is a separate, deterministic runtime-check record associated with the same AST cast node. It should identify:

- the operation node ID;
- the operand ordinal (the cast value);
- the runtime input type ID;
- the constraint/target type ID (`char` or `rune`);
- a stable check kind identifying scalar-range validation.

A record is emitted only when the value is not proven constant and the target conversion can fail at runtime. The type pair and check kind define the exact allowed value set. No AST pointers or transient SemanticContext addresses may be stored.

## 4. String byte-index access

For `str[index]`, the language operation is a byte read, not Unicode-scalar indexing.

- The index must be a non-negative compile-time integer constant, or a runtime unsigned integer value (`u8`, `u16`, `u32`, `u64`, `u128`, including NewTypes over these).
- If the runtime index is signed, it must be non-negative before any unsigned conversion.
- The normalized index must be strictly less than the current string byte length.
- The check must happen before the byte load.
- An out-of-range access must produce an observable runtime failure. It must not clamp, wrap, or return a fabricated zero byte.
- The string remains read-only through indexing.
- The bound is the runtime value's byte length, including the fact that embedded NUL bytes are ordinary data. C `strlen` is not a valid source of the bound.

A compile-time negative index is rejected. A compile-time index at or beyond a statically known byte length is rejected. A non-constant index requires a runtime bounds check even when the target expression has a statically known length; the runtime guard must be tied to the actual evaluated target value and its byte length.

### 4.1 SemanticResult representation requirement

The proposed runtime-check record identifies:

- the `AST_INDEX_ACCESS` node ID;
- the index operand ordinal;
- the index expression's resolved type ID;
- the target constraint type ID (`str`);
- a stable check kind identifying string-byte bounds validation.

The record describes a precondition on the indexed operation; it does not turn `byte` into a checked pointer type and does not transfer memory ownership.

For `str[index]`, runtime index expressions must have an unsigned integer type: `u8`, `u16`, `u32`, `u64`, or `u128`. NewTypes whose underlying type is one of these are accepted. Signed integer variables and `any` are rejected. A non-negative compile-time integer constant remains accepted without an explicit unsigned type because its value and non-negativity are proven before runtime; negative constants are rejected. This permits concise `str[0]` while ensuring dynamic indexes cannot become negative. Other aggregate/map indexing rules remain independent.

## 5. Proposed common record shape

A future `SemanticResultRuntimeCheck` table is preferred over overloading conversion flags or generic annotation flags.

Proposed logical fields (not yet a public ABI or serialized layout):

- `node_id`: AST operation requiring the check;
- `operand_ordinal`: operand whose value is checked;
- `source_type_id`: resolved runtime value type;
- `constraint_type_id`: `char`, `rune`, or `str`, according to check kind;
- `kind`: scalar-target-range or string-byte-index-bounds.

Records should be sorted canonically by `node_id`, then `operand_ordinal`, then `kind`. Duplicate records for the same operation/operand/check kind are invalid. All IDs must resolve within the owning SemanticResult.

This is a semantic data-model proposal. Exact C field widths, flags, allocation limits, codec section layout, and schema version are intentionally not frozen here.

## 6. OIR boundary

The SemanticResult and SEMANTIC_AST runtime-check records are now implemented. OIR execution and wire behavior are defined in [OIR_RUNTIME_CHECKS.md](../oir/OIR_RUNTIME_CHECKS.md); Semantic records alone still do not prove executable guards.

Before OIR changes:

1. Implement and test deterministic SemanticResult runtime-check collection.
2. Validate record ordering, duplicate rejection, type references, node references, and allocation-failure behavior.
3. Decide the runtime failure contract for each check kind.
4. Extend the SEMANTIC_AST codec and its independent validators together, with an explicit schema compatibility decision.
5. Only then define how lowering represents the check and its failure path.

The Verifier must be able to reject a lowered artifact that omits a required check. A generic `LOAD` or a `MAY_TRAP` bit alone does not prove that a string bound or scalar range was checked.

## 7. Required regression matrix

### Scalar conversion

- constant lower/upper valid boundaries;
- constant negative and above-maximum values;
- surrogate values and values above U+10FFFF for `rune`;
- runtime signed integer -> `char`;
- runtime unsigned integer -> `char`;
- runtime integer -> `rune`;
- runtime `rune` -> `char`;
- safe `char` -> `rune` produces no range-check record;
- dynamic checks appear exactly once and refer to the cast value operand.

### String byte access

- constant valid first/last byte;
- constant negative and byte-length boundary errors;
- runtime unsigned indexes across supported widths and NewType aliases;
- runtime signed and `any` indexes are rejected;
- empty string and embedded-NUL string values;
- target held in a mutable string binding;
- dynamic index against a target with known initial length;
- no byte load before the bounds guard;
- `any` index behavior explicitly resolved;
- dynamic check record appears exactly once and refers to the index operand.

### Artifact integrity

- deterministic record order;
- invalid node/type IDs rejected;
- duplicate and unknown check kinds rejected;
- truncated/malformed serialized section rejected;
- old SEMANTIC_AST artifacts remain readable according to the chosen schema compatibility policy;
- ASan/UBSan and Valgrind coverage for record growth, cleanup and failure injection.

## 8. Current status

The existing constant checks and static string-index checks remain in place. The `SemanticResult` model has a separate runtime-check table with canonical `(node_id, operand_ordinal, kind)` ordering, duplicate rejection, type/node validation, bounded growth, cleanup, and allocation-failure coverage. Semantic analysis now emits records for non-constant integer-to-char/rune casts, rune-to-char casts, and dynamic unsigned `str[index]` access. The emission tests passed CI run `49737828443` on Windows, Ubuntu, macOS, ASan/UBSan, and Valgrind (5/5). The fixed-width SEMANTIC_AST 1.6 `RUNTIME_CHECKS` codec and artifact writer/reader integration are implemented, including AST-node/type reference checks and rejection of the section in pre-1.6 artifacts. Artifact-level and SemanticResult-to-SEMANTIC_AST writer round-trip CI verification passed run `49760963215` on Windows, Ubuntu, macOS, ASan/UBSan, and Valgrind (5/5). OIR_MODULE lowering, runtime fault behavior, independent Verifier enforcement, and Codegen support remain incomplete.


## 9. Implemented SemanticResult record model

The record table is an in-memory SemanticResult capability only. It does not change conversion flags, AST node IDs, the SEMANTIC_AST payload, or OIR schema. `source_type_id` identifies the checked operand type; `constraint_type_id` identifies the target constraint type (`char`/`rune` or `str`). Operand ordinals are assigned by the semantic producer and must identify the value being checked. The current API validates structural identity and ordering but does not infer source-language semantics from type names.


## 10. Semantic runtime-check emission

Semantic analysis now emits runtime-check records for:
- non-constant integer-to-char and integer-to-rune casts;
- non-constant rune-to-char casts;
- non-constant str[index] byte access with an accepted unsigned index type.

It intentionally emits no scalar guard for char-to-rune, char-to-char, or rune-to-rune. Compile-time-known scalar values and compile-time-known string indexes do not receive runtime records. A record is not a runtime check implementation: the downstream codec, lowering, verifier, and execution behavior remain outstanding.


## 11. OIR boundary re-evaluation — 16 December 2026

The current OIR lowering implementation consumes the validated SEMANTIC_AST view and emits the bounded OIR_MODULE scalar subset. It does not currently lower `str[index]` or checked `char`/`rune` conversions. The module schema has no runtime-check obligation table, and the opcode registry has no dedicated scalar-range or string-bounds operation. Therefore the SEMANTIC_AST records are now preserved in the semantic artifact, but are not yet represented in OIR_MODULE.

The next design increment must define a target-neutral mapping from each semantic obligation to the exact lowered operation and evaluated operand. It must preserve:
- check kind and constraint type;
- the source AST node as provenance;
- the lowered instruction/value identity to which the check applies;
- the requirement that a string bounds check precede its byte load;
- the requirement that a scalar range check precede the narrowed value's use.

A metadata-only obligation is not sufficient evidence that executable checking occurs. The OIR design must distinguish (a) carrying a required-check obligation for independent verification from (b) emitting executable guard/failure control flow. The Verifier must reject missing, detached, duplicated, or incorrectly ordered obligations/guards. The generic OIR execution model and initial stable IDs are now specified in [OIR_RUNTIME_CHECKS.md](../oir/OIR_RUNTIME_CHECKS.md). The independent Verifier proof pass, source lowering and host fault ABI remain incomplete.

The end-to-end SemanticResult writer round-trip is verified by CI run `49760963215` (5/5). The lowering/verifier/runtime portion remains open.

## 12. Extensible check-kind registry direction — 16 December 2026

Runtime checks are a general Semantic-to-OIR contract and must not be permanently limited to the current scalar-range and string-byte-bounds cases. Future candidates include arithmetic overflow, division preconditions, shift-count validity, allocation-size bounds, aggregate indexing, pointer/reference validity and ownership/lifetime constraints. Each must be introduced only with an explicit language rule and runtime failure definition.

The OIR design direction is a stable common obligation envelope plus a separately versioned check-kind registry and a kind-specific bounded payload. The envelope binds the Semantic node to the exact lowered subject instruction, operand ordinal, checked SSA value, constraint type and executable guard. Check-specific parameters belong in a versioned payload so new check kinds do not continually expand the common record.

The check-kind registry is independent from both the OIR_MODULE schema and the opcode registry. Stable check IDs are never renumbered or reused. Unknown required check kinds fail closed in the independent Verifier; they are not treated as successfully skipped. Optional non-semantic diagnostic metadata is a separate concern and must not be confused with required obligations.

The Verifier must prove the guard checks the exact runtime value and constraint, that its success path dominates the protected operation, and that its failure path reaches the defined runtime-fault behavior. MAY_TRAP remains only a coarse opcode effect flag; it does not prove a specific check. The existing UNREACHABLE terminator is not a runtime-fault ABI.

This is an architecture direction only. It does not freeze record byte layout, OIR section ID, registry wire format, opcode ID, MAY_TRAP semantics, trap/fault ABI or OIR_MODULE schema version. Those decisions require a single coherent proposal and negative verifier tests before implementation.

## 13. Approved CHECK / COND_BRANCH / TRAP execution model — 16 December 2026

The generic runtime-check execution model is approved:

`CHECK(kind, operands...) -> bool`
`COND_BRANCH(bool, success, failure)`
`TRAP(fault_id, kind_id, payload...)`

The first CHECK operand is the stable check-kind ID. The remaining operands are defined by that kind's registry descriptor. CHECK returns a boolean predicate; false is routed through the failure edge and does not itself dispatch a language fault. The true edge is the only path to the protected operation. TRAP is a non-returning terminator and carries a stable fault ID, originating check-kind ID and fault-descriptor-defined typed payload.

Initial kind/fault mapping:
- Check kind 1, scalar target range → fault ID 1, invalid scalar target value. CHECK operands: source value, target type. TRAP payload: offending source value.
- Check kind 2, string byte-index bounds → fault ID 2, string byte index out of bounds. CHECK operands: string value, unsigned index value. TRAP payload: offending index. The predicate compares against UTF-8 byte length, including bytes after embedded NUL.

Check-kind registry, fault registry and opcode registry are independent. Their explicit wire IDs are immutable and never reused. New kinds/faults use descriptor-defined operands/payloads; they do not require a new opcode when the common execution shape is sufficient. Unknown required IDs fail closed in the Verifier.

The initial CHECK kinds are non-trapping predicates over valid typed operands. Kind-specific effects are declared in the check registry; CHECK is not assumed pure. TRAP dispatch is non-returning. Hosted runtime may terminate the process; embedded runtime may halt using its target integration. Recoverable exceptions and language-level handlers are deferred. The concrete host ABI for fault events remains a separate runtime-interface task.

The subsequent implementation assigns CHECK=100 and TRAP=101 in opcode registry 1.3 and adds the OIR_MODULE 1.4 obligation envelope. See [OIR_RUNTIME_CHECKS.md](../oir/OIR_RUNTIME_CHECKS.md) for the current wire contract and implementation status.

## 14. Initial C registry implementation — CI pending

The C implementation provides separate immutable registries for check kinds and runtime faults:
- `omnicore-sdk/src/oir/oir_runtime_check_registry.h/.c`
- Registry revisions: check-kind 1.0 and fault 1.0.
- Stable IDs 1 and 2 for scalar target range and string byte-index bounds; stable fault IDs 1 and 2 for their corresponding failures.
- Descriptor-driven CHECK operand kinds, checked-value operand positions, optional explicit constraint-type operand, kind effects, fault mapping and TRAP payload source positions.
- Unknown IDs and malformed operand/fault shapes are rejected by lookup/validation APIs.
- CTest fixture: `oir_runtime_check_and_fault_registry_contract`.

The registry remains independent from OIR_MODULE serialization and opcode registration. CHECK/TRAP are registered in opcode registry 1.3, and OIR_MODULE schema 1.4 now carries obligation records. Lowering and Verifier enforcement remain pending. The CMake target and tests are wired; CI must pass before this increment is considered verified.

