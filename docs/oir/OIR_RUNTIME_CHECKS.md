# OIR Runtime Checks — Execution and Validation Contract

**Status:** Normative contract for runtime-check records and the generic OIR execution pattern. The SEMANTIC_AST 1.6 codec, OIR_MODULE 1.7 obligation envelope, opcode registry 1.3 and C check/fault registries are implemented. End-to-end lowering and independent cross-artifact verification are implemented for `SCALAR_TARGET_RANGE`; string byte-index lowering and host fault dispatch remain unsupported. Latest code/test CI run 50363474446 passed Ubuntu, Windows, ASan/UBSan and Valgrind (4/5); macOS remains queued.

**Scope:** C implementation of OCC and the Nexus Flow runtime-check semantics. This document is the central explanation of how checks are requested, represented, executed, validated and rejected.

**Related:** [OIR_MODULE.md](OIR_MODULE.md), [OIR_OPCODE_REGISTRY.md](OIR_OPCODE_REGISTRY.md), [SEMANTIC-RUNTIME-CHECKS.md](../semantic/SEMANTIC-RUNTIME-CHECKS.md), [OIR_VERIFIER_SPEC.md](OIR_VERIFIER_SPEC.md)

## 1. Why runtime checks exist

Some source operations can be proven safe at compile time; others depend on values known only while the program runs. Semantic analysis must preserve every required runtime precondition so that lowering cannot silently omit it.

There are two separate things:

1. **Obligation:** the semantic fact that an operation must be checked.
2. **Executable guard:** OIR instructions that evaluate the condition and route failure to a defined fault.

An obligation record is not itself executable. A `MAY_TRAP` effect bit is not proof of a particular check. The independent Verifier must connect the obligation to the exact guard and protected operation.

## 2. End-to-end processing sequence

```text
Nexus Flow source
    |
    v
Semantic analysis
    |  accepts compile-time-safe values;
    |  rejects compile-time-invalid values;
    |  emits a runtime-check obligation for dynamic values
    v
SEMANTIC_AST RUNTIME_CHECKS
    |
    v
OIR lowering
    |  must preserve the obligation and lower the operation,
    |  check predicate, branch and failure path
    v
OIR_MODULE schema 1.7
    |
    v
OIR codec
    |  checks wire shape, bounds, IDs, flags and payload spans
    v
Independent OIR Verifier
    |  proves exact value/type/operation linkage,
    |  CFG polarity, dominance, no bypass and matching fault payload
    v
Verified OIR
    |
    v
Later runtime/backend integration
       dispatches the fault through a separately specified ABI
```

The lowerer emits checked integer-to-`char`/`rune` and `rune`-to-`char` scalar conversions through `CHECK → COND_BRANCH → TRAP / CAST`, with a matching OIR_MODULE obligation. The independent Verifier proves the module-level guard CFG and binds each Semantic runtime-check record to exactly one CONVERSION_MAP entry and one OIR obligation. `str[index]` remains rejected until OIR has a length-bearing UTF-8 string representation. Runtime fault dispatch/host ABI is not implemented.

## 3. What Semantic accepts, rejects and records

### 3.1 Scalar target range

- `char` accepts integer values from 0 through 255.
- `rune` accepts Unicode scalar values U+0000..U+D7FF and U+E000..U+10FFFF. Surrogates U+D800..U+DFFF are invalid.
- A compile-time constant inside the target range is accepted without a runtime obligation, including nested constant `char`/`rune` CAST chains and supported integer arithmetic expressions.
- A compile-time constant outside the target range is rejected during Semantic analysis.
- A non-constant integer-to-`char`, integer-to-`rune`, or `rune`-to-`char` conversion is accepted only with a runtime range-check obligation.
- `char`-to-`rune`, `char`-to-`char` and `rune`-to-`rune` do not need this guard.
- Floating-point conversions to/from `char` and `rune` are outside this contract.
- Runtime conversion must not wrap, truncate, clamp, replace with zero or silently substitute U+FFFD.

### 3.2 UTF-8 string byte indexing

For `str[index]`:

- The result is one `byte`; this is byte indexing, not rune or grapheme indexing.
- A non-negative compile-time integer constant is accepted when within a statically known byte length. Negative or known out-of-range constants are rejected.
- A dynamic index must have an accepted unsigned integer type: `u8`, `u16`, `u32`, `u64`, `u128`, or a NewType over one of them. Dynamic signed and `any` indexes are rejected.
- A dynamic index creates a runtime bounds obligation even if the string's initial length is known.
- The predicate compares the index with the actual evaluated string value's UTF-8 byte length.
- Embedded NUL bytes count as ordinary bytes. C `strlen` is not a valid length source.
- The check must succeed before the byte load. Out-of-range access must not clamp, wrap or fabricate a zero byte.

## 4. Generic executable pattern

The approved instruction pattern is:

```text
%ok = CHECK(check_kind_id, descriptor_operands...)
COND_BRANCH(%ok, success_block, failure_block)

success_block:
    protected operation

failure_block:
    TRAP(fault_id, check_kind_id, payload...)
```

### 4.1 CHECK

- Operand 0 is an `INTEGER_IMMEDIATE` stable check-kind ID.
- Remaining operands are defined by the selected check-kind descriptor.
- It produces exactly one boolean SSA value.
- It does not dispatch a language fault and does not terminate the block.
- Initial registered predicates are total and non-trapping when operands are structurally valid and correctly typed.
- CHECK is not implicitly PURE. Its dynamic effects are declared by its check-kind descriptor.
- The generic opcode shape permits up to eight descriptor operands; the registry defines the actual count and operand kinds for each ID.

### 4.2 COND_BRANCH

- Its condition is the boolean result of CHECK.
- The true/success edge is the only edge allowed to reach the protected operation.
- The false/failure edge must reach the matching TRAP.
- A bypass path that reaches the protected operation without the successful guard is invalid.
- The protected operation must be dominated by the successful guard under the Verifier's CFG proof.

### 4.3 TRAP

- Operand 0 is an `INTEGER_IMMEDIATE` fault ID.
- Operand 1 is an `INTEGER_IMMEDIATE` originating check-kind ID.
- Remaining operands are descriptor-defined VALUE payloads.
- It has no result and is a terminator.
- It performs non-returning fault dispatch. Recoverable exceptions, unwinding and language-level handlers are deferred.
- The opcode is marked `MAY_TRAP`; this effect bit does not replace the specific fault contract.
- The generic opcode shape allows up to four payload values; the fault descriptor determines the exact count and source mapping.

## 5. Initial check-kind and fault registry

Check-kind IDs, fault IDs and opcode IDs are three independent namespaces. IDs are explicit stable wire identifiers, never renumbered or reused.

| Check-kind ID | Name | CHECK operands after ID | Predicate | Rejection / fault |
|---|---|---|---|---|
| 1 | `SCALAR_TARGET_RANGE` | VALUE source, TYPE target | Value belongs to the target's allowed scalar set | Fault 1 `INVALID_SCALAR_VALUE`; payload is the offending source value |
| 2 | `STRING_BYTE_INDEX_BOUNDS` | VALUE string, VALUE unsigned index | Index is less than the string's UTF-8 byte length | Fault 2 `STRING_INDEX_OUT_OF_BOUNDS`; payload is the offending index |

The initial fault registry maps each fault to exactly one originating check kind and defines which CHECK operand supplies its payload:

- Fault 1 maps to check kind 1 and takes CHECK operand 0.
- Fault 2 maps to check kind 2 and takes CHECK operand 1.

The C registry descriptors are in `omnicore-sdk/src/oir/oir_runtime_check_registry.h/.c`. Shape validation checks operand count and operand kinds; it does not prove value types, SSA identity, control flow or semantic range correctness.

## 6. OIR_MODULE schema 1.4+ obligation envelope

Schema 1.4 retains the schema 1.3 tables and appends a fixed obligation table plus a bounded kind-specific payload area.

The schema 1.4 60-byte header adds the following fields; later schemas retain these offsets and append their own fields (the current schema 1.7 header is 84 bytes):

| Offset | Width | Field |
|---:|---:|---|
| 44 | u32 | Runtime-check obligation count |
| 48 | u32 | Runtime-check payload byte length |
| 52 | u16 | Check-kind registry major |
| 54 | u16 | Check-kind registry minor |
| 56 | u16 | Fault registry major |
| 58 | u16 | Fault registry minor |

Each obligation is 52 bytes (13 little-endian u32 fields):

1. `obligation_id`
2. `check_kind_id`
3. `flags` (REQUIRED is the only currently known bit)
4. `source_node_id`
5. `subject_instruction_id`
6. `subject_operand_ordinal`
7. `checked_value_id`
8. `constraint_type_id` (zero when the check kind derives it from a typed operand)
9. `check_instruction_id`
10. `branch_instruction_id`
11. `trap_instruction_id`
12. `payload_offset`
13. `payload_length`

Records are ordered by `(subject_instruction_id, subject_operand_ordinal, check_kind_id)`. Obligation IDs are canonical sequential 1-based IDs. Payload spans are bounded and packed in record order; a zero-length payload uses offset zero. Registry revisions are zero when there are no obligations; a module with obligations must declare non-zero supported major revisions.

The codec exposes decoded records through `oir_module_get_runtime_check_obligation()`. It preserves schema 1.1–1.3 layouts. Those older schemas reject CHECK/TRAP because they cannot carry the required obligation provenance.

## 7. Validation and rejection rules by layer

### Semantic layer

Reject:
- compile-time scalar values outside the destination range;
- negative or known out-of-range constant string indexes;
- dynamic string indexes whose resolved type is signed or `any`;
- invalid conversion pairs or unsupported floating-point scalar conversions.

Emit no runtime obligation for a value already proven safe at compile time or a conversion that cannot fail under the language rules.

### SEMANTIC_AST artifact layer

Reject malformed runtime-check records, including invalid AST/type references, duplicate or non-canonical records, unsupported record kinds and malformed section/version combinations. The record table preserves the Semantic requirement; it does not claim the OIR guard exists.

### OIR codec layer

Reject:
- unsupported schema versions and truncated/overlong payloads;
- counts or payload lengths above configured limits;
- invalid IDs/references, unknown obligation flags and missing required fields;
- non-canonical obligation order or invalid payload offsets/spans;
- CHECK/TRAP encoded in schema 1.1–1.3;
- schema 1.4 obligations without required registry major versions.

The codec is a structural decoder. It does not prove that CHECK tests the intended SSA value, that COND_BRANCH has correct edge polarity, or that TRAP is reachable only from the failure edge. Those are Verifier duties. The current codec's obligation checks must not be mistaken for full guard verification.

### Independent Verifier layer — implemented for the supported scalar guard

The dedicated pass must reject:
- unknown required check-kind or fault IDs and unsupported registry major versions;
- missing, duplicate, detached or incorrectly linked obligations;
- CHECK with wrong check-kind ID, operand count, operand kinds or resolved types;
- a checked value or constraint type that differs from the Semantic obligation;
- a scalar-range CHECK whose constraint type does not exactly match the protected CAST target type;
- CHECK whose boolean result is not the condition used by the linked COND_BRANCH;
- reversed success/failure edge polarity;
- a protected operation reachable through a path that bypasses the successful check;
- a failure TRAP block with any predecessor other than the linked COND_BRANCH failure edge;
- a guard that does not dominate the exact protected operation;
- TRAP with mismatched fault ID, check-kind ID, payload count, payload type or payload SSA identity;
- an obligation whose check, branch, trap or subject instruction IDs do not resolve to the exact expected instructions.

The pass reuses the validated CFG, predecessor, reachability, dominator and SSA data produced by earlier Verifier passes. It does not create a second CFG/dominance implementation. The supported scalar guard also binds the obligation's constraint type to the exact type operand of the protected CAST. Cross-artifact validation additionally requires the Semantic `(node_id, operand_ordinal, source_type_id, constraint_type_id)` record to match exactly one CONVERSION_MAP record and exactly one OIR obligation; missing, duplicate, detached or extra obligations are rejected.

### Runtime/backend layer — not implemented

The host fault-event ABI is separate from the OIR wire contract. It must define how a verified TRAP transports the stable fault ID, check-kind ID, payload values and source context to a hosted or embedded target. Until that ABI exists, no host-specific termination behavior is implied by the OIR record.

## 8. Extending the system

A new runtime check normally requires:

1. A language rule defining the operation's accepted and rejected values.
2. A stable, unused check-kind ID and a descriptor defining operand count, order, kinds, checked-value position, constraint source and effects.
3. A stable fault ID and descriptor defining the originating check kind and payload mapping.
4. Semantic producer and negative/positive tests.
5. OIR lowering that emits the exact CHECK/branch/TRAP pattern and a matching obligation.
6. Verifier rules and negative fixtures proving no bypass, wrong value, wrong type or mismatched fault can pass.
7. Registry revision/documentation updates and schema compatibility tests.

Do not allocate a new opcode when the generic CHECK/TRAP shape is sufficient. Do not reuse IDs. Do not treat an unknown required check as a no-op. If a new check needs data not expressible by the common operands, add a versioned kind-specific payload rather than changing the common envelope without a schema decision.

## 9. Current implementation status

- Semantic runtime-check records and SEMANTIC_AST 1.6 codec: implemented and CI-verified. Semantic constant evaluation follows nested `char`/`rune` cast chains so compile-time-safe conversions do not create unnecessary runtime obligations.
- C check-kind/fault registries 1.0: source and tests committed; latest scalar-guard CI run 50363474446 passed Ubuntu, Windows, ASan/UBSan and Valgrind (4/5), with macOS queued.
- OIR opcode registry 1.3 with CHECK=100 and TRAP=101: source and tests committed; latest scalar-guard CI run passed four of five platform/sanitizer jobs.
- OIR_MODULE schema 1.4+ header, obligation records, payload area, accessor and structural validation: implemented and covered by the latest four successful CI jobs; macOS remains queued.
- Runtime-check execution model and initial check/fault contracts: approved and documented.
- Lowering of checked scalar conversions: implemented for `SCALAR_TARGET_RANGE`; `str[index]` remains fail-closed.
- Independent Verifier runtime-check proof pass: implemented for the initial scalar target-range guard. It verifies CHECK shape and checked SSA value, exact CAST target, branch polarity, success-path dominance, failure-only TRAP placement and fault payload identity. Cross-artifact binding proves the one-to-one relationship between the Semantic runtime-check record, CONVERSION_MAP entry and OIR obligation. Positive fixtures cover dynamic checked conversion, nested constant `char`/`rune` casts and constant ADD/SUB/MUL/DIV expressions. Negative fixtures cover wrong source node, operand ordinal, checked SSA, constraint type, CAST/CHECK/branch/TRAP IDs, missing/extra/duplicate obligations and both binary/decimal float-family flag mismatches.
- Host runtime fault-event ABI and target dispatch: not implemented.
- Codegen support for these checks: not started and remains gated behind Verifier completion.

