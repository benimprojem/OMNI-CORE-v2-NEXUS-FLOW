# OIR_MODULE — Lowered Intermediate Representation

**Status:** Opcode registry 1.3; OIR_MODULE codec supports schema 1.1–1.7; schema 1.6 memory/effect remains closed, and schema 1.7 adds explicit binary/decimal float family plus CHAR/RUNE scalar identity flags while preserving the 12-byte type record layout. The 1.7 implementation and tests are awaiting cross-platform CI. CI run `50045286247` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Schema 1.5 canonical block-parameter and edge-argument SSA codec/Verifier remains CI-verified by run `49933804777`. Parameterized lowering remains disabled pending its separate lowering implementation and integration tests.  
**Artifact kind:** `OIR_KIND_MODULE` (stable kind ID 5)  
**Producer:** IR lowering stage  
**Input:** one validated `OIR_KIND_SEMANTIC_AST` artifact  
**Output:** one `OIR_KIND_MODULE` artifact  
**Related:** [OIR_FORMAT.md](OIR_FORMAT.md), [OIR_FUNCTION_SIGNATURES.md](OIR_FUNCTION_SIGNATURES.md), [OIR_SEMANTIC_AST.md](OIR_SEMANTIC_AST.md), [OIR_RUNTIME_CHECKS.md](OIR_RUNTIME_CHECKS.md), [OIR_MEMORY_EFFECTS.md](OIR_MEMORY_EFFECTS.md), [OIR_SOURCE_MAP_CONVERSION_MAP.md](OIR_SOURCE_MAP_CONVERSION_MAP.md), [COMPILER_PIPELINE.md](../compiler/architecture/COMPILER_PIPELINE.md)

## Provenance sidecars

OIR_MODULE schema 1.6 payload remains unchanged. Source provenance and Semantic conversion linkage are carried in versioned container sections: [SOURCE_MAP and CONVERSION_MAP](OIR_SOURCE_MAP_CONVERSION_MAP.md). The independent Verifier must receive the originating SEMANTIC_AST artifact alongside OIR_MODULE for complete cross-artifact conversion and source-span proof; module-only validation cannot satisfy this gate. The two sidecar codecs are implemented, but their producer/consumer integration is not yet complete.

## 1. Purpose and boundary

Canonical OIR_MODULE is target-neutral. Physical registers, target stack offsets, concrete ABI register assignments and object-format details belong to target-aware backend stages. The selected target descriptor is a separate validated compilation input as defined in [TARGET_PIPELINE_CONTRACT.md](../compiler/targets/TARGET_PIPELINE_CONTRACT.md); it must not be silently inferred from the host inside the OIR payload.

`OIR_MODULE` is the first lowered, machine-independent representation of a program. It is not a serialized parser tree and it is not target assembly. Its purpose is to express executable operations, typed values, functions and control flow in a form that can be validated and passed between independent compiler DLLs.

The intended handoff is:

```text
AST
  -> Semantic DLL
SEMANTIC_AST
  -> IR Lowering DLL
OIR_MODULE
  -> OIR Verifier DLL
verified OIR_MODULE
  -> Optimizer DLLs (zero or more)
verified OIR_MODULE
  -> Target Lowering / Backend
TARGET_IR or ASSEMBLY
```

The new lowering stage exists as an independent shared module: it consumes `SEMANTIC_AST` and emits an OIR container carrying an `OIR_MODULE` 1.7 payload, including a function signature and conservative effect summary. The OCC CLI passes both OIR_MODULE and the originating SEMANTIC_AST to the independent Verifier, then gives only the verifier-produced artifact to Codegen. The tested source subset includes nested `if` / `elsif` / `els` return branches, lowered into explicit multi-block CFG. `parser_save_ir()` / `ast_serialize()` remains only as a temporary compatibility path for the legacy AST-based `codegen_run` bridge; that native-layout AST serializer is not an `OIR_MODULE`. The new stage chain is integrated, while parity between the new and legacy Codegen outputs is still pending.

## Current lowering support

The current lowering stage supports a bounded single-function scalar subset:

- Integer (`i8`–`i128`, `u8`–`u128`), binary float (`f32/f64/f128`), decimal float (`d32/d64/d128`), `char`, `rune` and boolean scalar identities are representable in schema 1.7; actual lowering/conversion support remains a narrower subset
- Scalar constants, arithmetic, comparisons and initialized local variables
- Straight-line local reassignment, promoted to new SSA values
- Nested `if` / `elsif` / `els` control flow when each branch terminates in a supported scalar return; conditions become explicit comparison values and CFG edges

The following remain unsupported and fail closed: general loop lowering, multi-statement branch bodies, values merged after control-flow joins (block parameters/phi nodes), function calls, multiple functions, conversion-bearing Semantic inputs until CONVERSION_MAP production is complete, and the complete language type-promotion lattice. These are separate schema/lowering milestones; the verifier must not infer or invent missing semantics.

## 2. Design principles

1. **Artifact-only boundary.** No AST pointers, semantic context, Slot objects, allocator state or compiler-private C structs cross the DLL boundary.
2. **Explicit typing.** Every value-producing operation has a declared result type. Operand compatibility is checked by the verifier, not guessed by codegen.
3. **Explicit control flow.** Blocks end in a terminator; branches and successors are represented as IDs, not inferred from instruction order.
4. **Stable identities.** Functions, blocks, values, instructions and local tables use artifact-local 1-based IDs. Zero is reserved for null/absent where the field permits it.
5. **Determinism.** Identical semantic input and lowering options produce byte-identical logical tables and deterministic ordering.
6. **Bounded decoding.** Counts, offsets, string spans, table ranges, nesting and cross-references are validated before allocation or exposure.
7. **SSA canonical model.** OIR values use SSA form. The schema remains neutral about physical registers, stack-machine versus register-machine implementation, and target-specific memory placement.
8. **Target independence.** Target register names, physical addresses, instruction encodings and ABI register assignments do not belong in the generic module.
9. **Provenance.** Lowered operations retain source-node identity and optional source-span mapping so diagnostics and debug information remain traceable.
10. **Versioned evolution.** Published IDs are never silently renumbered or reused. New optional records must be safely skippable; semantic changes require a schema-major change.

## 3. Minimal payload v1 implementation boundary

The first codec increment uses a deliberately small, fixed-width table model. It is a foundation for scalar functions, not the final language-wide IR.

The implemented payload schema is version 1.2 and contains a 36-byte little-endian header followed by contiguous tables in this order: types, functions, blocks, values, instructions, operands and UTF-8 strings. Each table count is bounded; the string table is capped at 16 MiB.

| Table | Record size | Initial fields |
|---|---:|---|
| Type | 12 bytes | ID, kind, bit width, type flags |
| Function | 20 bytes | ID, name offset/length, function-type ID, entry-block ID |
| Block | 16 bytes | ID, owner function ID, first instruction, instruction count |

`first instruction` is a zero-based offset into the instruction table (not an instruction ID); `instruction count` bounds the contiguous range. The block, function and instruction identity fields themselves remain 1-based.
| Value | 16 bytes | ID, type ID, defining instruction ID, flags |
| Instruction | 24 bytes | ID, block ID, opcode, result value ID, operand range |
| Operand | 16 bytes | kind, referenced ID, 64-bit immediate |

Type kinds are integer, float, boolean, function, single-bit, raw byte, fixed-width bit vector and fixed-width raw byte block. Base flags define `SIGNED` (integer only), `HARD` and `CONST`. Schema 1.7 adds `FLOAT_BINARY` and `FLOAT_DECIMAL` (exactly one on every schema-1.7 float type), plus `CHAR` (unsigned 8-bit integer identity) and `RUNE` (unsigned 32-bit Unicode-scalar identity). `char`/`rune` are not general integer arithmetic or bitwise types. Schema 1.7 also admits 128-bit integer and float widths. The primitive mapper maps `i8`–`i128`, `u8`–`u128`, binary `f32/f64/f128`, decimal `d32/d64/d128`, `char`, `rune`, `bool`, `bit`, `byte`, `8bit`–`128bit` and `1byte`–`16byte`, preserving hard/const flags. A `bit` is width 1; `byte` is width 8; `Nbit` maps to the bit-vector kind with width N; `Nbyte` maps to the byte-block kind with width 8N. These representation kinds are not integer arithmetic types. `str`, `void` and `any` remain unsupported. Function types are currently identity placeholders; parameter and return signature tables are a later extension. Table IDs are 1-based and must appear in canonical sequential order. The codec validates schema version, bounded counts, total payload length, UTF-8 strings, table ranges, basic cross-table IDs and opcode operand/result shape before exposing a zero-copy view. The writer serializes fields individually in little-endian order and validates its output through the reader.

Schema 1.2 adds the four representation type kinds without changing the 12-byte type record. The reader remains backward-compatible with schema 1.1 payloads containing only the original four kinds; it rejects new type kinds if they are mislabeled as 1.1. The 1.2 codec validates kind-specific widths, integer signedness flags and hard/const qualifiers. The independent OIR Verifier DLL recognizes these representation records but excludes them from ordinary arithmetic. Actual bit-vector extraction/insertion, raw byte loads/stores, constant payload encoding beyond the existing immediate model and dynamic index bounds checks remain future lowering milestones. Function/block ownership consistency, complete instruction-range coverage, type compatibility, SSA dominance and predecessor edges are checked by the independent OIR Verifier DLL, not by the codec. Function signatures remain incomplete because the current function-type records are identity placeholders.

Aggregate types, full function signatures, block parameters, debug/source maps, memory metadata, entry-point metadata and NEXSUS Flow-specific operations remain later extensions.

## 3. Logical module model

The following sections describe the logical meaning and intended evolution of the tables. The byte-level v1.0 layout is defined in Section 3; later fields must use a versioned extension rather than changing these record widths in place.

### 3.1 Module header and identity

The payload identifies:
- Module schema version and feature flags.
- Module flags (library/executable fragment, partial/debug-capable state as later defined).
- Entry-point function ID, or zero when no entry point is declared.
- Counts and bounded ranges for all tables.
- Optional compilation-unit identity and dependency fingerprints.

The outer OIR header remains authoritative for artifact kind, producer stage, job ID and validity. Payload fields must not duplicate those values with conflicting meanings.

### 3.2 Functions

Each function record should contain:
- Stable function ID.
- Name/string-table reference.
- Function flags (declaration, definition, external/imported, exported, intrinsic, etc.; numeric registry to be defined).
- Function type/signature reference.
- Calling-convention ID and ABI attribute set.
- First/count ranges for its basic blocks and parameters, or explicit table references.
- Entry block ID for a definition; zero for a declaration.
- Optional semantic symbol ID as provenance only.

A function declaration has no body blocks. The current OIR_MODULE 1.2 wire record does not yet encode declaration/definition flags or zero-entry declarations; the implemented verifier therefore accepts only function definitions with an entry block. External declarations and full signature tables require a later schema extension.

### 3.3 Basic blocks and control flow

Each block record should contain:
- Stable block ID and owning function ID.
- Instruction range or explicit ordered instruction references.
- Exactly one terminator reference.
- Optional block flags and source provenance.

Terminators are represented as explicit operations with typed successor operands. Initial control-flow classes to support include:
- Unconditional branch.
- Conditional branch.
- Multi-way selection/switch.
- Return (with optional value).
- Unreachable/trap.

Every successor must identify a block in the same function unless a future, separately specified control-flow construct explicitly permits otherwise. A block must have exactly one terminator, and no ordinary instruction may appear after it. Reachability is a verifier analysis; unreachable blocks are not automatically invalid unless a later policy says so.

### 3.4 Values and types

The value table represents the typed entities used by operations:
- Function parameters.
- Operation results.
- Constants and constant aggregates.
- Explicitly modelled addresses/references when required by an operation.
- Block parameters with predecessor-associated incoming values.

Each value has a stable local ID, a type-table reference, a value-kind tag and a defining relation (parameter, instruction result, constant, or other registered origin). Values are not physical machine registers.

The module owns a self-contained canonical type table. Semantic type IDs and symbol IDs may be retained as provenance links, but must not be treated as live pointers or unresolved references into a separately loaded `SEMANTIC_AST` buffer. Lowering resolves semantic types into module type records before the semantic input is released.

The type system must be able to represent at least:
- Integer and floating-point scalar widths.
- Boolean and character types.
- Pointer/reference/address-space distinctions where the language requires them.
- Arrays, vectors, tuples and aggregate/record layouts.
- Function signatures.
- Enumerations and tagged/untagged aggregate forms.
- Opaque or target-neutral intrinsic types when needed.

**NEXSUS Flow numeric-width behavior already established by the language design:**
- In automatic-width mode, an arithmetic result keeps the current operand/result width when representable; it promotes to the next supported width only when the result does not fit.
- Example: an FP16 × FP16 operation remains FP16 when its result is representable in FP16; otherwise the result is represented at the next supported width (for example FP32).
- A forced-width marker such as `!32` blocks automatic width promotion. It fixes the selected representation width; it does not promise that an out-of-range result cannot overflow.
- Automatic promotion may continue to a wider supported type (for example f32 to f64) when required by the result and the applicable type rules.

The complete promotion lattice is **not yet frozen**. Mixed signed/unsigned integer rules, mixed integer/floating-point rules, literal typing, intermediate precision versus stored result width, overflow behavior in forced mode, and the exact supported-width ordering still require a dedicated NEXSUS Flow type specification. The OIR type registry must encode the resolved conversion explicitly rather than silently imposing C's usual arithmetic conversions.

### 3.5 Operations and operands

An instruction record should contain:
- Stable instruction ID.
- Owning block ID.
- Opcode ID from a separately versioned stable opcode registry.
- Result value ID, or zero for no-result operations.
- Operand range or explicit operand references.
- Operation flags and optional metadata references.
- Source AST node ID and optional source-map reference.

Operand records must encode operand kind explicitly. A value operand references a value ID; a block operand references a block ID; a function operand references a function ID; an immediate operand carries a schema-defined fixed-width or string-table value. No operand may be interpreted by guessing from an integer's numeric range.

The initial opcode IDs and structural descriptors are implemented in [OIR_OPCODE_REGISTRY.md](OIR_OPCODE_REGISTRY.md) and `oir_module_opcode.h/.c`. The registry defines arity, operand kinds, result presence and coarse effect/terminator flags. The independent verifier additionally enforces the implemented type constraints, SSA rules and control-flow validity. Function-call signatures and full memory metadata remain deferred because the current schema does not yet encode those contracts. Unknown executable opcodes are rejected; they must never be silently ignored.

The current scalar lowerer emits typed integer/float/bool constants; arithmetic, comparison, bitwise and shift expressions; initialized scalar locals; local identifier reads; and straight-line reassignment through a caller-owned symbol-to-SSA-value mapping. The verifier enforces the registered type contracts for these implemented opcode families. The lowerer also emits explicit basic blocks and `COND_BRANCH` for nested `if` / `elsif` / `els` trees whose terminal branches return supported scalar values. Binary nodes are traversed according to the validated AST, preserving parser precedence/associativity; each operation produces a new SSA value. The accepted function shape remains exactly one parameterless, non-extern scalar function. Unary expressions, calls, parameters, multiple functions, loops, arbitrary branch-local statement sequences, branch assignments/SSA merges, aggregates, arrays and complete numeric promotion remain unsupported. Unsupported forms fail closed.

The first opcode registry should cover the minimum needed to lower the currently supported language subset: constants, typed arithmetic, comparisons, casts/conversions, local reads/writes, calls, returns, branches, conditional branches and explicit memory operations. Intrinsics and concurrency operations must receive explicit semantics before being emitted.

### 3.6 Memory and effects

The base schema must distinguish values from memory locations and must not silently assume that every local is an SSA value. It should allow explicit memory operations and metadata for:
- Load and store.
- Allocation/deallocation or lifetime boundaries.
- Volatile/atomic access where specified.
- Address spaces and alignment.
- Read/write/unknown side-effect classification.
- Calls with declared effect summaries.

The initial memory model, aliasing rules, ownership/lifetime model and concurrency ordering are still open design items. A lowering pass must not invent stronger guarantees than the language semantics provide.

### 3.7 Source mapping and debug provenance

Every instruction may reference its originating AST node ID from the input semantic artifact. Source locations should be carried through the standard OIR `SOURCE_MAP` section or an explicitly versioned module-local mapping. Source offsets remain byte offsets into the exact associated source unit. A module must not fabricate line/column positions when the source map is absent.

Semantic symbol/type IDs retained for diagnostics are provenance only. They are not substitutes for the module's own function/value/type tables.

## 4. IDs, ordering and reference rules

- IDs are 1-based within their table; zero means absent only where documented.
- IDs are unique within a table and stable for the lifetime of one artifact.
- IDs are not promised to remain numerically identical after an optimizer rewrites the module; provenance/source identity must survive transformations where possible.
- All cross-table references must resolve and must point to the expected record kind.
- Table ranges use checked arithmetic; overlapping ranges are rejected unless the specific table contract explicitly allows shared slices.
- Functions, blocks, values, instructions and strings have deterministic canonical ordering.
- String references are byte offsets/lengths into a UTF-8 string table; no implicit NUL terminators.
- No native C struct dump, pointer, host-sized `size_t`, compiler enum ordinal or implicit padding is permitted on disk.

## 5. Validation layers

The OIR container reader validates the common envelope. The independent `occ_oir_verify_stage` DLL validates the following module-level invariants before the artifact can be passed to Codegen or a future optimizer:

1. Payload schema version, flags and exact declared length.
2. Table counts, record sizes, offset ranges and string-table boundaries.
3. Unique IDs and all cross-table references.
4. Function ownership, entry blocks and declaration/definition rules.
5. Instruction ownership and ordering within blocks.
6. Exactly one terminator per defined block and valid successor edges.
7. Opcode existence, arity, operand kinds and result rules.
8. Type references and opcode-specific type constraints.
9. Function references and call operand shape; full parameter/return signature matching is deferred until function signature tables exist.
10. Source-node references against the preserved semantic/AST provenance map when available.
11. Feature flags and required extensions supported by the consumer.

Validation must complete before a consumer exposes the module to optimization or code generation. A malformed module is rejected; the verifier must not repair it silently.

### Implemented verifier stage 1.0

The independent shared module is `occ_oir_verify_stage` (stable module ID `0x00010006`, diagnostic stage ID `OCC_STAGE_OIR_VERIFY`). It accepts exactly one valid OIR_MODULE 1.1 artifact produced by OIR Lowering, validates it, and republishes the same module sections with producer stage `OCC_STAGE_OIR_VERIFY`. It does not rewrite or repair the payload. The OCC host invokes it immediately after lowering; Codegen now rejects OIR_MODULE artifacts whose producer is not the verifier stage.

The implemented checks are:

- Unique, valid function/block ownership; every function entry block belongs to that function.
- Non-overlapping block instruction ranges that cover the instruction table exactly; instruction block IDs match their containing block.
- Every block ends in exactly one terminator; no instruction follows a terminator.
- Branch targets remain within the owning function.
- Opcode IDs, operand shape, result presence and the implemented opcode-specific type constraints.
- Every SSA value has one matching defining instruction; same-block uses follow their definition, and cross-block definitions dominate their uses.
- Reachable CFG blocks are analyzed with iterative dominators. Unreachable blocks are not rejected solely for being unreachable; their SSA uses are restricted to definitions in the same block because they cannot establish cross-block dominance.
- The verifier rejects unsupported schema versions, invalid producer/job identity, duplicate/missing payloads, and malformed or inconsistent artifacts.

The first implementation bounds the dominator analysis to **8,192 blocks per module** and the function/instruction/value tables to **1,000,000 records** each. The OIR_MODULE codec separately caps its string table at **16 MiB**. These are explicit implementation/resource limits, not source-language limits. Full function signatures, parameter typing, block parameters/phi nodes, complete memory semantics, source-map cross-checking and advanced effect validation remain future schema/verifier increments. Direct tests cover a valid dominating cross-block use and reject a diamond-CFG join that tries to consume values defined on separate, non-dominating branches. **CI run 41375777590** passed on Windows, Ubuntu and macOS; Ubuntu CTest **59/59**, ASan/UBSan and Valgrind passed.

## 6. SSA and lowering policy

The NEXSUS Flow compiler architecture documents explicitly define Omni-IR as SSA-based. Therefore, **SSA is the intended canonical value model for OIR_MODULE**, rather than an undecided optional mode.

The exact SSA merge representation remains open:
- Conventional `phi` instructions.
- Block parameters with predecessor-associated incoming values.
- Another explicitly specified equivalent form.

The selected form must define dominance, use-before-definition, loop back-edge handling, edge-specific incoming values and verifier behavior. SSA values have one definition; mutable source variables are lowered into new SSA values and explicit memory operations only when their semantics require addressable storage. Physical target registers remain a later register-allocation concern.

The older OIR description of a DAG is interpreted as a restriction on ordinary, non-loop-carried instruction dependencies—not as a requirement that the whole program or its control-flow graph be acyclic. The control-flow graph (CFG) may contain cycles for loops, and functions may be recursive. Loop-carried values are represented explicitly as block parameters with incoming values supplied by the loop's preheader and back-edge; those back-edge relationships are not mistaken for ordinary acyclic expression dependencies. Within a basic block, the schedulable instruction-dependency graph must be acyclic. This distinction preserves dependency ordering without making loops impossible.

Function-signature schema evolution is tracked in [OIR_FUNCTION_SIGNATURES.md](OIR_FUNCTION_SIGNATURES.md). Its schema 1.3 layout is proposed, not implemented or frozen; CALL remains structurally registered but cannot be semantically verified until that schema and its verifier checks land.

## 7. Calling convention and ABI policy

Calling convention is explicit metadata, not inferred from the host running the compiler. The module records a stable calling-convention identifier and generic function attributes. Target-specific lowering maps these to a target ABI descriptor.

The generic schema must not hard-code x86-64 registers, Windows shadow space, SysV register order, stack offsets or NEXSUS hardware registers. Those belong to target-specific lowering/backend contracts. The initial registry must include a well-defined language-internal convention and explicit external ABI identities only when their semantics are documented.

## 8. Optimizer contract

An optimizer consumes a validated `OIR_MODULE` and produces another validated `OIR_MODULE`. It declares:
- Accepted schema major/minor and required feature flags.
- Whether it preserves source mappings and debug metadata.
- Whether it may add/remove/reorder functions, blocks, values and instructions.
- Which semantic properties it preserves.
- Whether it requires SSA, a particular memory model or other optional features.

Pass order is orchestrator policy. Every pass output is revalidated. A pass that cannot preserve a required section must reject the input or explicitly report the dropped optional metadata; it must not silently erase required provenance.

## 9. Versioning and implementation sequence

The design sequence is:

1. Finalize a minimal language subset and representative source fixtures.
2. [x] Assign the initial scalar/control-flow opcode IDs and implement structural registry lookup plus the first scalar type, CFG and SSA verifier rules.
   [ ] Complete function signatures, memory/effect semantics and the remaining opcode-specific type rules.
3. Specify and implement dominance, loop-carried values and predecessor-edge verification for the selected block-parameter SSA model.
4. Define canonical type records and the complete NEXSUS Flow numeric-promotion/conversion lattice, including forced-width behavior and unresolved mixed-type cases.
5. Define function, block, instruction, operand and source-map wire layouts.
6. [x] Implement the standalone module writer/reader and independent verifier stage; malformed SSA, CFG dominance and cross-reference cases have direct stage tests.
   [ ] Expand negative tests for every schema and opcode family.
7. [x] Implement and integrate IR lowering as its own shared stage module: `SEMANTIC_AST -> OIR_MODULE -> OIR Verifier -> Codegen`.
8. Switch OCC to pass the semantic artifact directly to lowering; remove the legacy AST serialization handoff only after parity tests pass.
9. Migrate codegen to consume validated `OIR_MODULE`; keep the AST-walking codegen only as a temporary compatibility path.
10. Add optimizer DLLs after the module verifier and opcode semantics are stable.

No schema is considered frozen merely because a first implementation or test fixture exists.

## 10. Current implementation status

| Component | Status |
|---|---|
| OIR container kind ID 5 (`OIR_KIND_MODULE`) | Registered |
| Generic OIR container reader/writer | Implemented |
| OIR_MODULE payload codec 1.2 (signed, hard and const type flags plus bit/byte representation types) | Implemented |
| Independent OIR Verifier stage 1.0 (CFG, type subset and SSA dominance) | Implemented; OCC host handoff active |
| SEMANTIC_AST primitive-to-OIR type mapper | Initial scalar allowlist implemented; unsupported types rejected |
| SSA value model | Required by NEXSUS Flow design; merge encoding open |
| NEXSUS Flow numeric width promotion | Partial language rule established; full conversion lattice open |
| OIR_MODULE opcode registry 1.2 / primitive type mapping | Initial registries implemented; complete semantic type rules pending |
| Module payload verifier | Implemented for the OIR_MODULE 1.2 scalar/CFG subset; function signatures/memory semantics remain deferred |
| Initial SEMANTIC_AST scalar lowering pass | Implemented; typed literals, arithmetic/comparison/bitwise/shift expressions, initialized locals, identifier reads and straight-line SSA reassignment supported; restricted return-only `if` CFG also supported |
| IR lowering DLL | Implemented, tested and integrated in OCC CLI before OIR Verifier |
| OCC semantic-artifact-to-lowering handoff | Implemented in the OCC driver; validated lowering output passes through the independent Verifier before Codegen |
| Legacy AST serializer and AST-walking codegen | Existing compatibility path |

The legacy codegen currently emits a small NASM-like text subset directly from AST nodes. It is not yet a general backend and must not be treated as proof that the module IR is implemented.

### Initial lowering slice

`oir_lower_semantic_ast_return()` consumes a validated `OirSemanticAstArtifactView` and emits an `OIR_MODULE` payload. The independent `occ_oir_lowering_stage` wraps that payload in a complete OIR artifact container. The current accepted shape is exactly one non-extern, parameterless scalar function. Its body supports initialized scalar locals, simple reassignment to earlier mutable locals, and either a direct scalar return or a restricted nested `if` / `elsif` / `els` tree with return-only terminal branches. Expressions may contain supported annotated scalar literals, local identifier reads, arithmetic, comparison, bitwise and shift operators. The lowerer cross-checks the function's declared return spelling against the canonical semantic type record, maps supported primitives through the explicit allowlist, traverses expression trees and emits typed SSA values, explicit CFG blocks/conditional branches where applicable, and return terminators. The older `oir_lower_semantic_ast_literal_return()` entry point remains available for literal-only callers.

The pass uses caller-owned arrays and buffers. It rejects extra functions, parameters, unsupported statements, missing annotations, non-primitive/unregistered types and unsupported literal categories. The module stage validates the semantic artifact and graph before lowering, allocates per-invocation workspaces, enforces a 65,536 AST-node stage limit and publishes only a structurally valid OIR_MODULE artifact after output capacity is sufficient. The `test_oir_lowering.c` test loads the real shared module through `occ_module_loader`, exercises the 64-byte output-buffer retry, validates the OIR envelope and module payload, and verifies malformed input rejection. Historical CI run `41365084763` covered the earlier literal/arithmetic slice; it is not evidence for the later expanded CFG/operator implementation. The independent verifier and its OCC host handoff are integrated. Source maps, full conversion semantics, parameters, calls, multiple functions, loops, general branch bodies and SSA merges remain pending.


## 11. Independent OIR Verifier contract

The independent verifier module, current implementation boundary, common ABI rule, validation coverage, resource limits and deferred schema-dependent checks are specified in [OIR_VERIFIER_SPEC.md](OIR_VERIFIER_SPEC.md).

The verifier uses the shared `OccStageModuleV1` ABI; it must not introduce a parallel verifier-specific exported API. It accepts validated OIR_MODULE 1.2, checks the represented structural/CFG/SSA/type rules, and republishes the unchanged OIR sections with verifier producer metadata. It does not repair or optimize the module.

## 12. Extensible runtime-check architecture (design proposal)

**Status:** Architecture direction accepted; wire layout, opcode IDs and failure ABI are not frozen.

Runtime checks are an extensible OIR capability, not a two-case feature tied permanently to scalar conversion and string indexing. Future checks may cover arithmetic overflow, division preconditions, shift counts, allocation sizes, bounds on other aggregates, pointer/reference validity, lifetime/ownership rules and target-independent language constraints. Each check kind must still have an explicit semantic definition; extensibility is not permission to infer behavior from a type name or a generic flag.

### 12.1 Separate registries and responsibilities

The design uses three distinct contracts:

1. **Semantic check-kind registry:** stable wire IDs and normative meaning for each check kind. A descriptor defines the checked operation family, exact subject operands/types, constraint semantics, payload version, and required runtime behavior.
2. **OIR obligation table:** records that a particular lowered operation still owes a particular check. It preserves Semantic provenance and binds the obligation to exact OIR instruction/value identities.
3. **Executable guard/failure representation:** expresses the actual runtime predicate, success continuation and failure behavior. It is not satisfied by an obligation record or by a coarse opcode effect flag.

The check-kind registry is separate from the opcode registry. A new semantic check kind must not require renumbering opcodes, and an opcode MAY_TRAP bit must not be treated as proof that a particular obligation is implemented.

### 12.2 Common obligation envelope

The proposed obligation record has a fixed common envelope containing:

- Stable record ID and stable check-kind wire ID.
- Required/known flags; reserved bits must be zero.
- Original Semantic AST node ID.
- Subject OIR instruction ID and subject operand ordinal.
- Exact checked SSA value ID.
- Constraint type ID, where the check kind uses a type constraint.
- Executable guard instruction ID (or an explicitly defined guard binding); zero is not allowed for a check that requires a runtime guard.
- Offset and length into a bounded check-kind-specific payload area.

The common envelope is intended to remain stable as new check kinds are registered. Check-specific parameters belong in a versioned payload, not in newly appended fields that force every future check to revise the common record. The payload is interpreted only through the registered check-kind descriptor. Canonical ordering, unique record IDs, duplicate-obligation rejection, bounded payload spans and all cross-reference checks are required.

This is a logical proposal, not a frozen byte layout. The exact field widths, record size, section ID, payload encoding and schema-minor compatibility policy must be finalized together before implementation.

### 12.3 Registry evolution and fail-closed behavior

- Check-kind IDs are explicit wire IDs, never enum ordinals; assigned IDs are immutable and never reused.
- Registry versions are independent from OIR_MODULE schema versions and opcode-registry versions.
- Adding a check kind with no change to the common envelope should require a registry extension, not an OIR schema rewrite.
- A check kind that needs a new common field or changes the meaning of an existing field requires a schema evolution decision.
- Unknown check kinds in a required obligation are rejected by the Verifier. They must never be skipped as if verified.
- Unknown optional diagnostic metadata may be skipped only when the enclosing schema explicitly defines it as optional and non-semantic.
- A consumer advertises the check-kind registry revision/features it supports; required unsupported features fail closed.

### 12.4 Verifier obligations

For every required obligation, the independent Verifier must establish all of the following:

- The Semantic node, subject instruction, operand ordinal, checked SSA value and constraint type resolve and agree.
- The subject operation is the operation family permitted by that check-kind descriptor.
- The executable guard is registered, well-formed and bound to the exact checked value and constraint.
- The guard's successful continuation dominates the operation that consumes the checked value.
- For indexed reads, the guard is evaluated against the same runtime target and index and precedes the memory/byte load.
- For checked conversions, the guard validates the original value before the narrowed result is consumed; a cast or truncation alone is not a guard.
- Failure control flow reaches the registered runtime-failure operation with the correct fault class and cannot fall through to the protected operation.
- No required obligation is missing, duplicated, detached, weakened or silently dropped by a transformation.

The exact dominance and failure-edge algorithm depends on the selected executable guard representation. A metadata-only table cannot prove execution, and a MAY_TRAP flag cannot prove which condition is checked.

### 12.5 Existing opcode flags are not a runtime-fault ABI

The current opcode registry marks operations such as division, remainder, shifts, calls, loads, stores and UNREACHABLE with MAY_TRAP. This is a coarse effect declaration only. It does not specify a common fault code, trap payload, handler model, process-exit behavior or recoverability. In particular, UNREACHABLE is a terminator marker and must not be assumed to define the runtime failure ABI for semantic checks.

Before executable guards are added, the design must settle whether a guard is represented as a check-producing instruction plus explicit success/failure CFG, as a dedicated checked operation, or through another explicit target-neutral form. The failure terminator/runtime-fault contract must be specified at the same time. No new opcode, MAY_TRAP reinterpretation, trap ABI or OIR_MODULE schema version is frozen by this proposal.

### 12.6 Initial check kinds and future additions

The first registered kinds remain:
- Scalar target range (char/rune constraints).
- String byte-index bounds (str byte length, embedded-NUL safe).

Future kinds can be added independently when their Semantic rule, exact operands, runtime predicate, failure class, OIR representation and verifier tests are specified. The first implementation must prove the extension mechanism with at least one later-added test check kind or a registry-level synthetic fixture, so extensibility is tested rather than merely claimed.

### 12.7 CHECK instruction contract

The approved target-neutral execution pattern is:

`CHECK → COND_BRANCH → (success | TRAP)`

`CHECK` is a value-producing predicate operation. Its operand zero is an `INTEGER_IMMEDIATE` containing the stable check-kind ID. Remaining operands are interpreted only by that check-kind descriptor. The result is a module-local boolean value. A false result is an ordinary predicate result; CHECK itself does not dispatch a language fault for a failed predicate.

The check-kind descriptor defines, independently for every kind:
- Operand count, order and operand kinds.
- Required value types and the meaning of each operand.
- Constraint/payload schema version.
- Runtime predicate and integer-width/overflow-safe evaluation rules.
- Dynamic effects (for example, reading string metadata).
- The fault ID and TRAP payload schema used when the predicate is false.

Initial logical operand contracts:

| Check kind | CHECK operands after kind ID | Predicate |
|---|---|---|
| Scalar target range (ID 1) | source VALUE, target TYPE | Original source value is representable in the exact target scalar type, before narrowing |
| String byte-index bounds (ID 2) | string VALUE, unsigned index VALUE | Index is less than the string's runtime UTF-8 byte length |

The string length is the byte length, not Unicode scalar count, and must be independent of embedded NUL bytes. The string/index values used by CHECK must be the exact values used by the protected byte access. The string type/runtime representation is not yet implemented in OIR_MODULE; this row defines the required future contract, not current lowering support.

The generic opcode descriptor validates the outer shape only: first operand is an integer immediate, at least one kind-specific operand follows, and the instruction has a boolean result. The check-kind registry performs the detailed arity, operand-kind, type and effect validation. A new check kind therefore does not require a new opcode or a change to the common OIR instruction record.

The initial CHECK kinds are total predicates over valid, correctly typed operands: a false predicate does not itself trap. A future check kind whose predicate evaluation can fault (for example, because evaluating it requires dereferencing an untrusted pointer) must explicitly define that behavior and its verifier/runtime contract; it must not silently inherit the initial non-trapping rule. CHECK is not marked PURE merely because it returns a boolean; kind-specific effects are authoritative and are checked by the Verifier.

### 12.8 Conditional edge and TRAP contract

For a runtime-check branch, `COND_BRANCH(condition, success_block, failure_block)` has fixed polarity:
- true successor: the protected operation may execute;
- false successor: execution must reach the matching TRAP.

The success edge must be dominated by the CHECK result and must dominate the protected operation. The protected operation must use the exact SSA values named by the obligation. No alternate predecessor may bypass the guard. The failure path may not rejoin the success path before fault dispatch.

`TRAP` is a no-result terminator. Its logical operands are:
1. `INTEGER_IMMEDIATE`: stable runtime fault ID;
2. `INTEGER_IMMEDIATE`: originating check-kind ID;
3. zero or more VALUE operands defined by that fault descriptor's payload schema.

The fault registry is separate from the check-kind registry and opcode registry. Fault IDs are explicit, immutable wire identifiers and are not enum ordinals. Initial fault IDs:
- 1 — invalid scalar target value (used by scalar target range check kind 1).
- 2 — string byte index out of bounds (used by string byte-index check kind 2).

Initial TRAP payloads carry the offending source scalar value or offending string index, respectively. Future fault classes may define additional typed payload values without changing the TRAP opcode shape. A fault descriptor defines the allowed check-kind mapping, payload arity/types and diagnostic meaning.

TRAP dispatch is non-returning: after the runtime fault event is raised, execution of the current program does not continue. The host/runtime integration may implement this as process termination on hosted targets or a target-appropriate halt on embedded targets. Recoverable exceptions, language handlers, unwinding and continuation are not part of this initial contract. The exact host ABI representation of the fault event is a separate runtime interface specification; OIR carries stable fault/check IDs and typed payload values, not OS-specific error numbers.

### 12.9 Required Verifier proof for a runtime-check pattern

For each obligation, the independent Verifier must prove the complete chain:
1. Exactly one supported CHECK references the required check-kind ID and exact source operands.
2. CHECK produces a boolean SSA value consumed by the expected COND_BRANCH.
3. The true edge is the only route to the protected operation and dominates its execution.
4. The false edge reaches a TRAP whose fault ID and check-kind ID match the check-kind descriptor.
5. TRAP payload operands satisfy the fault descriptor and refer to the values required by that check.
6. The Semantic AST provenance and obligation record identify the same subject operation, operand ordinal and checked value.
7. No bypass edge, alternate predecessor, duplicate guard, detached trap, missing trap or guard-after-use exists.

A CHECK with no matching obligation, an obligation without a CHECK, a branch whose condition is unrelated to CHECK, a mismatched fault ID, or a TRAP reachable from the success edge is invalid. The Verifier must reject unknown required check/fault IDs and must not treat a metadata record as proof of execution.

These are logical contracts for the next implementation increment. Opcode wire IDs, check/fault registry byte encodings, obligation record byte layout and OIR_MODULE schema-minor changes are assigned only when the codec and negative Verifier fixtures are implemented together.

### 12.10 OIR_MODULE 1.4 wire layout

The proposed wire extension preserves every existing record and appends the runtime-check data after the current schema 1.3 tables. It does not reinterpret the existing 1.3 header or change existing record widths.

**Header compatibility (implemented):**

| Schema | Header size | Header content |
|---|---:|---|
| 1.1 / 1.2 | 36 bytes | Original seven table counts |
| 1.3 | 44 bytes | Original counts + function-signature and parameter-type counts |
| 1.4 | 60 bytes | 1.3 header + runtime-check counts and registry versions |

Schema 1.4 fields, all little-endian:

| Offset | Size | Field |
|---:|---:|---|
| 44 | 4 | runtime-check obligation count |
| 48 | 4 | runtime-check payload byte length |
| 52 | 2 | check-kind registry major |
| 54 | 2 | check-kind registry minor |
| 56 | 2 | runtime-fault registry major |
| 58 | 2 | runtime-fault registry minor |

The table order remains the schema 1.3 order, followed by the fixed-width obligation table and then the bounded kind-specific payload byte area. The obligation record is 52 bytes (13 little-endian u32 fields):

| Field order | Meaning |
|---|---|
| obligation_id | 1-based unique record identity; canonical sequential order |
| check_kind_id | stable check-kind registry ID |
| flags | REQUIRED bit only in the initial registry; all unknown bits rejected |
| source_node_id | originating Semantic AST node ID |
| subject_instruction_id | protected operation |
| subject_operand_ordinal | exact operand position being checked |
| checked_value_id | exact SSA value being validated |
| constraint_type_id | module type defining the constraint, or zero when the kind descriptor derives the constraint from a typed subject operand |
| check_instruction_id | executable CHECK instruction |
| branch_instruction_id | COND_BRANCH consuming the CHECK result |
| trap_instruction_id | matching failure-path TRAP instruction |
| payload_offset | byte offset into the module's runtime-check payload area |
| payload_length | bounded kind-specific payload length |

Obligations are sorted canonically by (subject_instruction_id, subject_operand_ordinal, check_kind_id). Duplicate tuples and duplicate obligation IDs are invalid. The record's CHECK/branch/TRAP references, subject operation, checked value, type and Semantic provenance must all resolve. Payload spans must be in bounds, non-overlapping and canonically packed; zero-length payloads use offset zero. The registry descriptor defines the payload version and interpretation.

For schema 1.4 with no obligations, payload length and both registry versions are zero. If any obligation exists, the producer must declare supported nonzero major versions for both registries. A consumer rejects an unsupported required registry major or unknown required kind/fault ID. A registry minor may add IDs or optional descriptor capabilities without changing the common record. The initial table and payload limits use the existing OIR_MODULE bounded-count policy and a separately defined bounded payload maximum; no unbounded allocation is permitted.

Schema 1.4 is required whenever CHECK, TRAP or obligation records are present. Schema 1.1–1.3 readers retain their existing header sizes and behavior; they must reject schema 1.4 rather than misread its extended header. Existing 1.1–1.3 artifacts remain readable by the updated reader. The writer must not silently emit schema 1.3 when runtime-check records or runtime-check opcodes are supplied.

The independent Verifier is a separate pass after the existing structural, instruction, CFG, terminator, dominance and SSA prerequisites. Its pass consumes the obligation table and check/fault registries; it must not be folded into the generic codec or Codegen. The existing verifier already computes predecessor sets, reachability and dominators, so the new pass should reuse those validated CFG facts rather than implement a second inconsistent dominance algorithm. It must additionally validate the local CHECK→COND_BRANCH→TRAP pattern, true/false edge polarity, subject-operation dominance, exact SSA identity and fault payload schema.

The C codec now reads and writes this schema and exposes decoded obligation records through `oir_module_get_runtime_check_obligation`. The common record remains fixed while the bounded payload area and independently versioned registries permit later check kinds to grow. Opcode IDs for CHECK and TRAP remain independently assigned in the opcode registry and are not duplicated in the obligation table.


### 12.11 Runtime-check execution and validation contract

The complete normative explanation, including Semantic acceptance/rejection rules, operand contracts, schema 1.4 layout, validation-layer responsibilities, failure cases and extension procedure, is maintained in [OIR_RUNTIME_CHECKS.md](OIR_RUNTIME_CHECKS.md). This section is the concise OIR-level summary.

Runtime checks are executable control-flow, not annotations that merely say a check should happen. A Semantic obligation is preserved in the schema 1.4 obligation table and must be matched to real OIR instructions by the independent Verifier.

The required execution pattern is:

```text
%ok = CHECK(check_kind_id, descriptor_operands...)
COND_BRANCH(%ok, success_block, failure_block)
  success_block: protected operation may execute
  failure_block: TRAP(fault_id, check_kind_id, payload...)
```

- `CHECK` evaluates a descriptor-defined predicate and returns a boolean. It does not dispatch a language fault and does not terminate control flow.
- For the initial registry, CHECK predicates are total and non-trapping when supplied structurally valid, correctly typed operands. A false result is an ordinary predicate result and must flow to the failure edge.
- `COND_BRANCH` true edge is the only success edge; false edge is the failure edge. The protected operation must not be reachable through a bypass path that avoids the successful check.
- `TRAP` is a no-result terminator. It receives the matching fault ID and check-kind ID, followed by the descriptor-defined VALUE payload. It performs non-returning fault dispatch. Recovery, unwinding and language-level exception handlers are not part of this initial contract.
- The opcode registry checks only generic operand count/kinds and result/terminator presence. The runtime registries define check-specific operand positions, operand kinds, metadata effects, fault mapping and payload source positions. The independent Verifier checks value types, exact SSA identity, obligation linkage, CFG polarity/dominance and fault/payload consistency.
- The codec validates bounded records, required flags, canonical order, IDs/references and payload spans. It does not claim that a guard is executable or dominates the protected operation; that proof belongs to the independent Verifier.
- Unknown required check kinds, fault IDs, required flags or unsupported registry major versions are rejected by the Verifier (fail closed). Unknown optional future capabilities may only be accepted when their registry/schema contract explicitly says they are safely ignorable.

Initial built-in check kinds:

| Check kind | CHECK operands after kind ID | Predicate / accepted input | Rejected condition | Fault and payload |
|---|---|---|---|---|
| 1 `SCALAR_TARGET_RANGE` | VALUE source, TYPE target | `char`: 0..255; `rune`: U+0000..U+D7FF or U+E000..U+10FFFF | Negative/out-of-range integer, surrogate rune, or value above target maximum | Fault 1 `INVALID_SCALAR_VALUE`; payload is offending source value |
| 2 `STRING_BYTE_INDEX_BOUNDS` | VALUE string, VALUE unsigned index | Index is less than UTF-8 byte length; embedded NUL bytes count as ordinary bytes | Negative/signed index, index outside byte length, or an index not representable by the runtime size domain | Fault 2 `STRING_INDEX_OUT_OF_BOUNDS`; payload is offending index |

The string bounds descriptor reads runtime string metadata. It measures UTF-8 bytes, not Unicode scalar values or grapheme clusters. The language's `str[index]` operation returns one byte. String indexing/slicing by rune or grapheme is a separate String API concern. The OIR type map and current lowerer do not yet support `str`; this registry entry specifies the future lowering contract and must not be represented as already lowered end-to-end.

For scalar checks, `constraint_type_id` identifies the explicit target type. For string bounds checks, the constraint type is derived from the typed string operand, so the obligation's `constraint_type_id` is zero. The `checked_value_id` must identify the exact SSA value corresponding to the descriptor's checked operand and the subject operation's operand ordinal.

The initial fault payload is the offending value, not a preformatted message. Human-readable diagnostics, source locations, process termination details and host-specific fault transport belong to the later runtime fault-event ABI. The host ABI must not be inferred from this wire contract.


## Schema 1.5 — block-parameter SSA

Schema 1.5 extends the 60-byte schema 1.4 header to 68 bytes by appending two 32-bit counts: `block_parameter_count` at offset 60 and `edge_argument_count` at offset 64. The two tables follow the schema 1.4 runtime-check obligation records and payload, in this order: block parameters, then edge arguments. Each record is 16 bytes and all fields are little-endian.

| Table | Offset | Width | Field | Meaning |
|---|---:|---:|---|---|
| Block parameter | 0 | 4 | block_id | Owning block ID |
| Block parameter | 4 | 4 | parameter_index | Zero-based index within the block |
| Block parameter | 8 | 4 | value_id | SSA value defined at block entry |
| Block parameter | 12 | 4 | flags | Reserved; must be zero |
| Edge argument | 0 | 4 | terminator_instruction_id | Branch terminator supplying the value |
| Edge argument | 4 | 4 | successor_index | BRANCH=0; COND_BRANCH true=0, false=1 |
| Edge argument | 8 | 4 | argument_index | Zero-based target block parameter index |
| Edge argument | 12 | 4 | value_id | SSA value supplied on this edge |

Records are canonical: block parameters sort by (block_id, parameter_index), edge arguments by (terminator_instruction_id, successor_index, argument_index); indices are contiguous and start at zero. Every value has exactly one definition origin: an instruction result or one block parameter. In schema 1.5, a value with defining_instruction_id zero must be defined by exactly one block parameter, and a block-parameter value must have defining_instruction_id zero. The codec rejects duplicate origins, invalid references, nonzero reserved flags, malformed ordering and gaps in each record group.

The independent Verifier additionally proves that entry-block parameters exactly match the function signature's parameter count and types; each non-entry parameterized block has structural predecessors; every incoming CFG edge supplies exactly the target parameter count and exact types; and each edge argument is available at the predecessor terminator under SSA dominance. The function entry block has no CFG predecessors: its parameters are supplied by the function invocation. These checks are not delegated to Codegen.

Schema 1.1–1.4 header sizes, record widths and interpretation remain unchanged. Function declarations/imports are not introduced by schema 1.5. The lowerer must not emit parameterized function bodies or merge values until the independent Verifier and CI gates are complete.


## Schema 1.6 — memory and effect metadata

**Implementation status:** Public C records/accessors, bounded codec, independent Verifier pointer/access/effect pass, recursive CALL-chain positive/negative fixtures and codec malformed-input cases are implemented and CI-verified. CI run `50045286247` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Memory lowering remains disabled pending Semantic ownership/lifetime provenance and its dedicated lowering contract.

Schema 1.6 extends the 1.5 header from 68 to 84 bytes. Four 32-bit counts are appended:

| Offset | Width | Field |
|---:|---:|---|
| 68 | 4 | address_space_count |
| 72 | 4 | pointer_descriptor_count |
| 76 | 4 | memory_access_count |
| 80 | 4 | function_effect_count |

The appended tables follow schema 1.5 tables in this order:

1. Address-space descriptors — 16 bytes each.
2. Pointer descriptors — 16 bytes each.
3. Memory-access records — 24 bytes each.
4. Function-effect records — 12 bytes each.

All fields are little-endian. Existing schema 1.1–1.5 layouts are unchanged. Type kind 9 is POINTER and has zero bit width; exactly one pointer descriptor maps it to a supported non-FUNCTION, non-POINTER pointee type and a globally stable address-space ID. The initial address spaces are PRIVATE=1 and SHARED=2. LOAD/STORE each require exactly one memory-access record. Every defined function requires one conservative effect summary. Exact flags, atomic orders/scopes, capabilities and Semantic ownership boundary are normative in [OIR_MEMORY_EFFECTS.md](OIR_MEMORY_EFFECTS.md).

The codec performs bounded layout, canonical ordering, reference, pointer descriptor, memory-op coverage, atomic local-shape and function-effect table checks. The independent Verifier checks pointer/pointee/access/result/stored-value type identity, address-space capabilities, and conservative function effects. It propagates direct effects through CALL edges, including recursive call graphs. The direct LOAD/STORE, under-declared summary, access-type mismatch and unsupported atomic address-space fixtures are authored; CI and CALL-chain fixtures remain pending.
