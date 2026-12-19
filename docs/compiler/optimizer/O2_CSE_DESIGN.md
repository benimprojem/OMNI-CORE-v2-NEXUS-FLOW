# O2 Common Subexpression Elimination — Design

**Document ID:** OC2-OIR-OPTIMIZER-O2-CSE-001  
**Version:** 1.0.00  
**Status:** Pass 6 is implemented, directly tested, stage-DLL tested, and accepted by the independent OIR Verifier. CI run `50492878964` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Pass 6 is closed. The complete cumulative O2 Pass 1–9 host sequence now runs with independent Verifier acceptance after each pass; exact CI run `50515013428` passed 5/5.

## 1. Purpose

O2 begins with Common Subexpression Elimination (CSE). The first implementation is deliberately limited to a single basic block. A prior instruction in a verified block dominates every later instruction in that same block, so this subset does not need a second, optimizer-private dominator implementation.

Cross-block CSE is a later extension and is prohibited until the Verifier's CFG/dominator analysis is exposed through a reusable, independently validated C API with explicit ownership, bounds, and invalidation rules.

## 2. Stable identity and placement

- Stable pass ID: `6` (`LOCAL_COMMON_SUBEXPRESSION_ELIMINATION`).
- Name: `LOCAL_COMMON_SUBEXPRESSION_ELIMINATION`.
- Profile: O2 only; host `--o2` is enabled after the complete cumulative pass set and host-controlled Verifier chain passed exact CI run `50515013428` (5/5).
- The pass runs after all O1 passes (1 → 2 → 3 → 4 → 5).
- The initial implementation must not change O1 dispatch, CLI behavior, or Codegen.

## 3. Initial eligible operations

Eligibility is determined from the OIR opcode registry, not from an optimizer-maintained guess.

An instruction is eligible only when all conditions hold:

1. It has a result value and a known opcode descriptor.
2. The descriptor marks it PURE and does not mark it MAY_TRAP, READS_MEMORY, WRITES_MEMORY, or TERMINATOR.
3. Its opcode-specific type and semantic contract is explicitly supported by the CSE implementation.
4. Its flags and reserved fields are zero.
5. Its operands are in canonical, validated ranges and have recognized operand kinds.
6. Every operand reference is valid and has the exact same identity for a candidate match.

The first implementation should admit only integer/boolean constants-independent scalar operations whose semantics are already fixed by OIR and whose descriptor is PURE and non-trapping. It must initially exclude floating-point operations, signed arithmetic with unresolved overflow semantics, casts, calls, memory operations, checks/traps, and unknown opcodes. The implementation may begin with a smaller explicit allow-list; it must not broaden eligibility from descriptor flags alone.

## 4. Expression identity

Two instructions are equivalent only if all of the following match exactly:

- opcode ID;
- result type ID (canonical OIR type identity);
- operand count;
- operand order;
- each operand kind;
- each operand reference ID or immediate value;
- any opcode-specific semantic flags (which must be zero in the initial subset).

No commutative reordering, reassociation, constant reinterpretation, type coercion, or cross-block matching is permitted.

## 5. Rewrite contract

For a redundant instruction R and retained instruction K:

- K must occur earlier than R in the same basic block.
- K and R must satisfy the exact expression identity above.
- Only VALUE operands that refer to R's result may be rewritten to K's result.
- Instruction IDs, value IDs, block IDs, definitions, and instruction ordering remain unchanged in this initial pass.
- The redundant instruction R remains in the payload; deleting it is DCE's responsibility.
- Every use of R's result must be proven to occur later in the same block. If any use occurs in another block, in a block parameter, an edge argument, a runtime-check obligation, a memory-access record, or an opaque sidecar, the pass returns NO_CHANGE for the whole module.
- The implementation first validates the complete payload and all uses of each candidate, then builds a separate output copy; input bytes are never modified.
- The pass must be deterministic and idempotent.

This preserves the existing O1 forwarding invariant: the pass changes only VALUE operand references and does not renumber identities.

## 6. Fail-closed conditions

Return NO_CHANGE without modifying input when the module contains any of the following until a dedicated remapping/proof contract exists:

- block parameters or edge arguments;
- runtime-check obligations and opaque runtime-check payloads;
- memory-access references;
- external SOURCE_MAP, CONVERSION_MAP, METADATA, or unknown optional sidecar sections;
- unsupported schema or non-canonical instruction/operand ranges;
- unknown opcode, operand role, effect flag, or instruction flag;
- use sites that cannot be proven to be later in the same block;
- any instruction with uncertain purity, trapping, or type semantics.

Malformed OIR payloads return INVALID_MODULE; allocation failures return OUT_OF_MEMORY. Input bytes are never mutated.

## 7. Verifier and host integration

The host must invoke the independent OIR Verifier after Pass 6 before any later pass or Codegen. The pass must not call Verifier-private static routines and must not duplicate the Verifier's general CFG/dominator implementation.

The first same-block implementation relies on the verified basic-block ordering invariant only. Cross-block CSE requires a shared analysis API first.

## 8. Required tests

Positive:
- two identical eligible expressions in one block;
- exact operand order and type matching;
- multiple uses of the redundant result redirected;
- chained duplicates resolve to the earliest retained expression;
- output is independently accepted by the OIR Verifier;
- deterministic output and idempotence;
- original input bytes remain unchanged.

Negative:
- different opcode, type, operand kind, operand order, or operand identity;
- signed/float/cast/memory/call/trapping/unknown operation;
- nonzero instruction flags or reserved fields;
- block parameter, edge argument, runtime obligation, memory access, or sidecar present;
- a redundant value used outside its block;
- malformed/non-canonical ranges;
- unsupported schema.

Boundary:
- zero candidates;
- one instruction;
- maximum supported operand count;
- allocation failure paths where the test harness supports fault injection.

## 9. Completion gate

Pass 6 is complete: direct C coverage, stage-DLL dispatch coverage, and an independent Verifier acceptance test are present. CI run `50492878964` passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. The pass remains deliberately narrow (same-block unsigned `BIT_AND`, `BIT_OR`, `BIT_XOR` only). Cross-block dominator-scoped CSE is not implemented. O2 must remain rejected until every O2 pass is implemented and independently verified in the host pipeline.
