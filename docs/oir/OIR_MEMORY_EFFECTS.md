# OIR Memory and Effect Contracts — Design Proposal

**Document ID:** OC2-OIR-MEMORY-EFFECTS-001  
**Status:** OIR_MODULE schema 1.6 decisions frozen; public C records/accessors, bounded codec, independent Verifier pass, malformed-input and recursive CALL-chain fixtures implemented; CI run `50045286247` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Memory lowering remains gated on Semantic ownership/lifetime provenance.  
**Scope:** Typed memory accesses, pointer/address-space identity, instruction effects and interprocedural effect summaries  
**Related:** [OIR_MODULE.md](OIR_MODULE.md), [OIR_OPCODE_REGISTRY.md](OIR_OPCODE_REGISTRY.md), [OIR_VERIFIER_SPEC.md](OIR_VERIFIER_SPEC.md), [OIR_FUNCTION_SIGNATURES.md](OIR_FUNCTION_SIGNATURES.md)

## 1. Purpose

OIR already registers `LOAD` and `STORE`, but their address operands are currently only generic VALUE references. The independent Verifier checks operand shape and result presence; it deliberately defers pointer/pointee compatibility and stored-value compatibility because the type and memory metadata model is not yet represented.

The opcode registry also carries coarse static effects. That is insufficient for sound interprocedural reasoning: a `CALL` can read or write memory, and the current function signature does not describe those effects.

This proposal defines the information the next OIR schema increment must carry. It does not authorize the Verifier to infer missing pointer, memory, ownership or call effects from source-language assumptions.

## ZONE alignment note for the future Optimizer

The ZONE memory model has a proposed minimum 64-byte alignment policy. This is a design item for the Optimizer/target-allocation inventory, not an OIR 1.6 memory-access rule and not an implemented guarantee.

A 64-byte boundary is commonly useful as a cache-line alignment candidate on some targets, especially to reduce accidental sharing of adjacent independently updated data. It does **not** select L2 or L3, pin data in either cache, or guarantee residency. Cache hierarchy placement is controlled by the processor's cache-coherence, replacement and address-mapping behavior, not by alignment alone.

Before adoption, the target ABI must state its required/preferred cache-line alignment. Evaluate:
- whether ZONE allocation bases alone or individual objects/strides also require alignment;
- false-sharing reduction versus padding and memory-footprint costs;
- target cache-line size and portability across supported CPUs;
- allocator guarantees and the exact OIR representation of requested versus guaranteed alignment;
- benchmark evidence on representative workloads.

Until this contract is specified and tested, keep 64 bytes as a candidate policy; do not silently rewrite existing alignment metadata or claim L2/L3 targeting.

## 2. Design goals and non-goals

Goals:

- Give every memory address an explicit, typed pointer identity.
- Make the address space and accessed value type explicit and cross-checkable.
- Define alignment, volatile and atomic access constraints.
- Define a conservative effect contract for every executable instruction and every call.
- Keep opcode shape validation in the opcode registry and semantic consistency validation in the independent Verifier.
- Preserve all existing schema 1.1–1.5 layouts and acceptance rules.
- Ensure malformed or unknown required memory/effect metadata fails closed.

Non-goals for the first increment:

- Defining target-specific pointer register or object layout.
- Defining a physical cache, NUMA or device mapping for an address space.
- Implementing allocation, deallocation, borrow, ownership transfer or lifetime operations.
- Proving arbitrary pointer provenance or alias disjointness.
- Enabling load/store motion, dead-store elimination or other memory-sensitive optimizer passes.

## 3. Typed pointer and address-space model

### 3.1 Pointer type descriptor

The existing type record is fixed-width and must not be reinterpreted. A new versioned descriptor table should identify pointer types without changing old record layouts.

Candidate descriptor fields:

| Field | Meaning |
|---|---|
| `pointer_type_id` | Existing type-table ID whose kind is POINTER |
| `pointee_type_id` | Exact type accessed through this pointer |
| `address_space_id` | Stable address-space identifier |
| `flags` | Registered pointer properties; zero until a property is specified |

Rules:

- A pointer descriptor exists exactly once for each POINTER type.
- `pointee_type_id` resolves to a supported non-FUNCTION object type.
- `address_space_id` resolves to a registered address-space descriptor.
- Unknown flags, duplicate descriptors, invalid type references and unregistered address spaces are rejected.
- Pointer-to-function and recursive/opaque pointer types are excluded from this increment unless separately specified.
- Pointer width and ABI representation remain target descriptor/backend concerns; they are not inferred from the host compiler.

### 3.2 Address-space descriptor

Address spaces are semantic identities, not numeric physical addresses. A versioned address-space table should define stable IDs and permitted capabilities.

The initial descriptor should distinguish at least ordinary private memory from explicitly shared memory. Additional device, code, I/O or target-specific spaces remain unassigned until their access and synchronization semantics are specified. No address-space ID may be guessed from a source variable name or host pointer.

Address-space IDs are globally stable registry IDs. The module carries descriptors only for IDs it uses; each descriptor repeats canonical capabilities and is checked against the registry. Initial IDs: 1 = PRIVATE (one execution agent), 2 = SHARED (multiple execution agents may observe the same storage). ID zero is invalid. Device, code, I/O and target-specific spaces remain unassigned. The descriptor table is module-local in membership, not in ID meaning.

## 4. Memory access metadata

Each `LOAD` or `STORE` instruction must have exactly one memory-access descriptor. No other instruction may own one unless its registered opcode contract explicitly requires it.

Candidate descriptor fields:

| Field | Meaning |
|---|---|
| `instruction_id` | Owning LOAD/STORE instruction |
| `access_type_id` | Exact type read or written |
| `alignment_bytes` | Guaranteed minimum alignment |
| `flags` | VOLATILE / ATOMIC and future registered access properties |
| `atomic_order` | Explicit ordering for atomic accesses; zero for non-atomic |
| `sync_scope_id` | Required only for atomic accesses; names the synchronization scope |

Required invariants:

- `LOAD`: operand 0 is a pointer-typed VALUE; result type equals both the pointer's pointee type and `access_type_id`.
- `STORE`: operand 0 is a pointer-typed VALUE; operand 1 is a VALUE whose type equals both the pointer's pointee type and `access_type_id`; STORE has no result.
- Pointer and access metadata address-space identities must agree.
- Access type must have a well-defined byte-addressable representation in the selected OIR type model. Sub-byte bit access requires a separate explicit operation and is not silently rounded to a byte.
- Alignment is nonzero and a power of two. It describes a guarantee, not a request to the backend; the verifier must not upgrade it.
- Unknown flags and unsupported atomic orders/scopes are rejected.
- Every memory descriptor references one existing instruction, and every LOAD/STORE has exactly one descriptor. Duplicate, detached and missing descriptors fail closed.

### 4.1 Volatile and atomic rules

Volatile and atomic are distinct properties:

- VOLATILE prevents treating the access as an unobservable ordinary memory operation. It does not imply inter-thread synchronization.
- ATOMIC requires an explicit supported ordering and synchronization scope.
- Non-atomic accesses must use the canonical `atomic_order = NONE` and no synchronization scope.
- Atomic accesses must use a non-NONE order and a registered scope.
- LOAD rejects release-only ordering.
- STORE rejects acquire-only ordering.
- The initial supported order set should be `RELAXED`, `ACQUIRE`, `RELEASE`, `ACQ_REL` and `SEQ_CST`, subject to the LOAD/STORE restrictions above.
- Unsupported atomic widths or types fail closed; no emulation is inferred.

Initial atomic support is restricted to integer types of 8, 16, 32 or 64 bits. alignment_bytes must be at least the natural width in bytes. Floating-point, bit, bit-vector and wider integer atomics are rejected. Initial synchronization-scope IDs are globally stable: 1 = THREAD, 2 = PROCESS, 3 = SYSTEM; all other IDs are reserved. A backend must reject a scope or width it cannot implement; it must not silently weaken ordering or emulate an unsupported operation. Atomic read-modify-write operations remain excluded until their operand/result and ordering semantics have a separate opcode contract.

## 5. Instruction effects

The opcode descriptor remains the source of each opcode's static effect class. The Verifier must check effect metadata against the descriptor and any opcode-specific descriptor registry.

The existing effect flags are the minimum vocabulary:

- PURE
- READS_MEMORY
- WRITES_MEMORY
- MAY_TRAP
- TERMINATOR

Expected baseline:

| Opcode | Required effect |
|---|---|
| `CONST_*`, arithmetic, comparison, CAST | PURE, except registered arithmetic traps retain MAY_TRAP |
| `LOAD` | READS_MEMORY + MAY_TRAP |
| `STORE` | WRITES_MEMORY + MAY_TRAP |
| `CALL` | Effects inherited from the callee summary, plus its declared MAY_TRAP behavior |
| `CHECK` | Descriptor-defined effects; never assume PURE without registry proof |
| `TRAP` | MAY_TRAP + TERMINATOR |
| CFG terminators | TERMINATOR; no memory effect unless a future registered contract says otherwise |

A memory access marked VOLATILE or ATOMIC is observably effectful even when the underlying opcode's broad class is READS_MEMORY or WRITES_MEMORY. The optimizer must not erase, duplicate or reorder such accesses except under an explicit, verified transformation rule.

## 6. Function effect summaries and CALL

A function effect summary must be associated with a function definition, not merely its function type: two functions may share a signature and have different effects.

Candidate summary fields:

- `function_id`
- effect flags: `READS_MEMORY`, `WRITES_MEMORY`, `MAY_TRAP`
- reserved zero flags for future explicitly registered effects

Rules:

- Every defined function has exactly one summary.
- A CALL resolves its callee function and obtains that function's summary.
- The caller's inferred effect set must include the transitive effects of every callee and every direct effect in its body.
- A summary may conservatively over-approximate effects; it must never understate them.
- The verifier computes or validates a conservative call-graph fixed point, including recursive strongly connected components.
- Unknown/external callees are rejected until an import contract carries an explicit conservative effect summary.
- A function with no memory accesses and no effectful calls may declare no memory effects. It may still MAY_TRAP if an instruction or callee can trap.

Function summaries use a separate fixed-width table; existing function and signature records remain unchanged. Every defined function has exactly one summary, including a zero-effect summary. External/imported functions remain rejected until a separate import contract exists. The producer declares a conservative upper bound; the Verifier independently computes direct and transitive effects (including recursive call-graph components) and requires the declared set to contain the inferred set. Unknown bits and nonzero reserved fields are rejected.

## 7. Ownership and lifetime boundary

Pointer type and memory access metadata prove type, address-space, access-width and ordering consistency. They do not prove that the pointer is live, uniquely owned, in-bounds or free of aliases.

Ownership/lifetime validation requires explicit provenance and lifetime facts from Semantic/OIR, such as allocation identity, borrow region, relocation invalidation and release state. Until those facts have a canonical representation:

- The Verifier must not claim to prove use-after-release, dangling aliases, exclusive access or bounds.
- Memory accesses whose required safety contract is absent must be rejected by the producer/consumer profile that requires that proof.
- No inferred ownership from `area`, `zone`, variable names or pointer numeric values is allowed.

This keeps the OIR memory-access contract separate from the Semantic ownership model while leaving a defined integration point for it.

## 8. Verifier pass ordering

1. Decode and range-check pointer, address-space, memory-access and function-effect tables.
2. Validate pointer type descriptor uniqueness, pointee type and address-space references.
3. Validate one-to-one LOAD/STORE to memory descriptor mapping.
4. Validate pointer operand type, pointee/access/result/stored-value type identity.
5. Validate alignment, volatile, atomic order and synchronization-scope rules.
6. Validate opcode-local effects against the opcode/check registries.
7. Build the call graph and compute conservative transitive function effects.
8. Validate function summaries are sound upper bounds.
9. Only after all prerequisites pass may later effect-aware analysis consume these facts.

If a prerequisite table fails, dependent memory/effect passes are skipped and diagnostics must explicitly report the skip. The Verifier remains read-only and must not repair metadata.

## 9. Optimizer safety boundary

Before alias/provenance and memory-dependence proofs exist, an optimizer must conservatively preserve the relative order of memory-affecting instructions along every path. In particular, it must not:

- move LOAD across STORE or unknown-effect CALL;
- remove STORE as “dead” based only on local SSA use counts;
- merge or duplicate VOLATILE/ATOMIC accesses;
- assume two pointers do not alias because their SSA IDs differ;
- treat a CALL as pure without a verified function effect summary.

The first memory/effect increment is a verification foundation, not permission to implement memory optimization.

## 10. Frozen schema 1.6 decisions

The following decisions are normative for the first memory/effect increment. They do not enable memory lowering or memory-sensitive optimization by themselves.

### 10.1 Type and address-space identity

- Append OIR_MODULE_TYPE_POINTER = 9; existing type-kind IDs 1–8 and all old records remain unchanged.
- A pointer type has zero bit width. Its pointee and address space are supplied by exactly one pointer descriptor.
- Pointer descriptors are fixed-width 16-byte records: pointer_type_id, pointee_type_id, address_space_id, flags. Descriptor flags are zero-only in 1.6.
- Pointee types must be supported non-FUNCTION, non-POINTER object types in schema 1.6; pointer-to-pointer, recursive and opaque pointer forms are excluded. Function pointers, recursive/opaque pointers and inferred host pointers remain unsupported.
- Address-space IDs are global stable IDs; the module table contains only used IDs. Each descriptor is 16 bytes: address_space_id, zero-only flags, canonical capabilities, zero-only reserved.
- Initial address-space IDs: 1 = PRIVATE (one execution agent can access the storage), 2 = SHARED (multiple execution agents may access the storage). ID zero and all other IDs are invalid until registered. Canonical capabilities are READ|WRITE for both; ATOMIC is additionally permitted for SHARED. The descriptor must exactly match the registry definition.
- area and zone are Semantic allocation/lifetime concepts. They are not mechanically equated with PRIVATE/SHARED address spaces. Any mapping requires explicit Semantic provenance in a later increment.

### 10.2 Memory-access record

Each 1.6 memory-access record is 24 bytes, ordered by instruction_id: instruction_id, access_type_id, alignment_bytes, flags, atomic_order, sync_scope_id. There is exactly one record for every LOAD/STORE and none for unrelated opcodes.

- Access flags: VOLATILE=1, ATOMIC=2; all other bits rejected.
- Atomic orders: NONE=0, RELAXED=1, ACQUIRE=2, RELEASE=3, ACQ_REL=4, SEQ_CST=5.
- Non-atomic access requires NONE and scope zero. Atomic access requires a non-NONE order and a registered scope.
- LOAD permits RELAXED, ACQUIRE, SEQ_CST; STORE permits RELAXED, RELEASE, SEQ_CST. ACQ_REL is reserved for a future read-modify-write opcode.
- Scope IDs: THREAD=1, PROCESS=2, SYSTEM=3. Unsupported target scopes fail at the target-support gate; no silent weakening is allowed.
- Atomic access is limited to signed/unsigned integer types of 8/16/32/64 bits, with alignment at least the natural byte width. Other types/widths fail closed.
- Alignment for all accesses is nonzero, power-of-two and a guaranteed minimum, never an alignment request or value the verifier may upgrade.

### 10.3 Function effects and call graph

- Function-effect records are separate from function signatures and are 12 bytes: function_id, effect_flags, reserved.
- Effect bits are READS_MEMORY, WRITES_MEMORY, MAY_TRAP; reserved is zero. Every defined function has exactly one record, including functions with no effects.
- The producer declares an upper bound. The Verifier derives direct effects from opcode/access/check descriptors, propagates callee effects to callers to a fixed point (including recursive components), then rejects any summary that omits an inferred bit. Over-approximation is accepted.
- Unknown/external callees are rejected until an explicit import effect contract exists. Function signature flags remain untouched and zero-only.

### 10.4 Wire layout and table order

Schema 1.6 extends the 1.5 header from 68 to 84 bytes by appending four 32-bit counts: address_space_count at offset 68, pointer_descriptor_count at 72, memory_access_count at 76, and function_effect_count at 80. The new tables follow the existing schema 1.5 tables in this exact order: address-space descriptors (16 bytes), pointer descriptors (16 bytes), memory-access records (24 bytes), function-effect records (12 bytes). All fields are little-endian; native struct serialization is forbidden. Existing schema 1.1–1.5 layouts and acceptance rules remain unchanged.

### 10.4.1 Fixed record field offsets

All offsets below are relative to the beginning of the record; every field is an unsigned 32-bit little-endian integer.

**Address-space descriptor (16 bytes)**

| Offset | Field |
|---:|---|
| 0 | address_space_id |
| 4 | flags (zero) |
| 8 | capabilities |
| 12 | reserved (zero) |

**Pointer descriptor (16 bytes)**

| Offset | Field |
|---:|---|
| 0 | pointer_type_id |
| 4 | pointee_type_id |
| 8 | address_space_id |
| 12 | flags (zero) |

**Memory-access record (24 bytes)**

| Offset | Field |
|---:|---|
| 0 | instruction_id |
| 4 | access_type_id |
| 8 | alignment_bytes |
| 12 | flags |
| 16 | atomic_order |
| 20 | sync_scope_id |

**Function-effect record (12 bytes)**

| Offset | Field |
|---:|---|
| 0 | function_id |
| 4 | effect_flags |
| 8 | reserved (zero) |

### 10.5 Ownership/lifetime boundary

Schema 1.6 proves pointer/pointee type identity, address-space identity, access metadata, atomic constraints and conservative function effects. It does not prove bounds, allocation identity, liveness, borrow exclusivity, alias disjointness or use-after-release safety. Those require explicit Semantic provenance/lifetime records. No ownership fact may be inferred from pointer numeric values, variable names, or area/zone labels. Memory-sensitive lowering and optimization remain disabled until the relevant Semantic facts and verifier proofs exist.

These decisions freeze the 1.6 data contract. Public C records/accessors, 84-byte header, four appended tables, bounded codec checks and initial round-trip/malformed fixtures are now authored. They are not considered verified until the test matrix passes. Next: add interprocedural CALL-chain/recursive-component fixtures, close codec and Verifier CI, expand malformed-input coverage and rerun cross-platform CI. No executable LOAD/STORE lowering is enabled by this design approval.
