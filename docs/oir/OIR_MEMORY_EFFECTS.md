# OIR Memory and Effect Contracts — Design Proposal

**Document ID:** OC2-OIR-MEMORY-EFFECTS-001  
**Status:** Design proposal; no wire layout or schema increment is frozen  
**Scope:** Typed memory accesses, pointer/address-space identity, instruction effects and interprocedural effect summaries  
**Related:** [OIR_MODULE.md](OIR_MODULE.md), [OIR_OPCODE_REGISTRY.md](OIR_OPCODE_REGISTRY.md), [OIR_VERIFIER_SPEC.md](OIR_VERIFIER_SPEC.md), [OIR_FUNCTION_SIGNATURES.md](OIR_FUNCTION_SIGNATURES.md)

## 1. Purpose

OIR already registers `LOAD` and `STORE`, but their address operands are currently only generic VALUE references. The independent Verifier checks operand shape and result presence; it deliberately defers pointer/pointee compatibility and stored-value compatibility because the type and memory metadata model is not yet represented.

The opcode registry also carries coarse static effects. That is insufficient for sound interprocedural reasoning: a `CALL` can read or write memory, and the current function signature does not describe those effects.

This proposal defines the information the next OIR schema increment must carry. It does not authorize the Verifier to infer missing pointer, memory, ownership or call effects from source-language assumptions.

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

The exact initial ID assignments and whether address-space descriptors are module-local or registry-global remain design decisions.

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

The first implementation should not expose atomic read-modify-write operations until their operand/result and ordering semantics have a separate opcode contract.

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

The exact encoding location (function-effect table versus append-only function record extension) remains open. It must not overload the existing function signature flags, which are currently zero-only.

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

## 10. Decisions required before wire implementation

The following items must be frozen before changing OIR_MODULE:

1. Initial address-space IDs and whether the registry is module-local or globally stable.
2. Whether POINTER is a new type kind plus descriptor table, or a separate pointer-reference type record.
3. Exact fixed-width layouts and table ordering for pointer, address-space, memory-access and function-effect records.
4. Whether function summaries are producer-declared conservative upper bounds or verifier-computed canonical outputs (recommended: producer-declared upper bounds, independently checked by the Verifier).
5. Initial atomic type/width/scope support.
6. How Semantic ownership/lifetime facts will later attach to pointer provenance without conflating them with address-space identity.

Until these decisions are accepted, no schema version, record layout, opcode ID or executable memory lowering is authorized by this proposal.
