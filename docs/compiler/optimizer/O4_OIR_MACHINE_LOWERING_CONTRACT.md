# O4 OIR-to-Machine Lowering Contract

**Document ID:** OC2-O4-LOWER-001  
**Version:** 1.1.00  
**Status:** Normative for the current Pass 13 schema 2.2 scheduling domain.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose and cost boundary

Pass 13 consumes OIR instructions, while the CPU evidence sources describe machine-instruction forms and micro-operations. An OIR opcode may therefore receive a CPU scheduling cost only when its canonical lowering and operand domain are explicit.

The current schema 2.2 model describes one OIR operation as one canonical register-register machine instruction. Its latency is the register-input to destination-result latency of that instruction form. Its initiation interval and resource alternatives describe the same exact form. These facts are execution-core instruction costs, not a prediction of total compiled function cycles. The instruction mapping in this document is specifically the x86-64/Kaby Lake mapping for the i5-7300HQ evidence track. Another target architecture or microarchitecture must define and evidence its own canonical forms; these x86 facts must not be reused for ARM64 or unrelated CPUs.

The current Codegen implementation uses stack slots and emits loads/stores around operations. Those data-movement instructions, register allocation, spills, ABI prologues/epilogues and constant materialization are outside the current Pass 13 cost domain. The contract assumes operands are available in registers when the scheduled operation issues. This boundary must remain explicit in evidence and release claims.

## 2. Eligible OIR domain

Pass 13 schema 2.2 currently schedules only these eight OIR opcodes, with every result and VALUE operand exactly 64-bit integer:

| OIR opcode | Canonical x86-64 register form |
|---|---|
| `ADD` | `ADD r64, r64` |
| `SUB` | `SUB r64, r64` |
| `MUL` | `IMUL r64, r64` (low 64-bit result) |
| `NEG` | `NEG r64` |
| `BIT_AND` | `AND r64, r64` |
| `BIT_OR` | `OR r64, r64` |
| `BIT_XOR` | `XOR r64, r64` |
| `BIT_NOT` | `NOT r64` |

These are register-register/register unary forms only. OIR operands must be SSA VALUE operands of the same 64-bit integer type. Immediate operands on scheduled operations are rejected until operand-form-specific evidence can be represented. Signed and unsigned variants share the same low-64-bit instruction behavior for this subset; no divide, shift, overflow-trapping or mixed-width operation is included. The x86 forms are destructive two-operand instructions: the destination is coalesced with the first source for binary operations, or with the sole source for unary operations. If register allocation cannot coalesce those values, any required copy is an additional machine operation outside this Pass 13 cost. The scheduler does not model those copies.

For `SUB` and `BIT_XOR`, equal SSA input values lower to same-register zeroing idioms (`SUB reg,reg` and `XOR reg,reg`). Intel Core microarchitectures recognize these as dependency-breaking zero idioms during rename; they do not consume the ordinary execution-port reservation represented by schema 2.2. Because schema 2.2 has no zero-idiom/rename-stage cost class, Pass 13 must leave the entire containing block unchanged when either opcode has identical SSA operands. Distinct SSA inputs remain eligible; their simultaneous live inputs cannot be assigned the same physical register at that operation.

`CONST_INT`, `CONST_FLOAT` and `CONST_BOOL` remain compile-time values placed before runtime operations. Their eventual materialization cost is not represented by the current schema 2.2 Pass 13 profile. A future machine-lowering stage must account for materialization and immediate-encoding choices before claiming whole-code performance estimates.

## 3. Comparisons and boolean materialization are excluded

`CMP_EQ`, `CMP_NE`, `CMP_LT`, `CMP_LE`, `CMP_GT` and `CMP_GE` produce a canonical OIR boolean value. They are not single-instruction operations on the current x86-64 lowering contract. The existing Codegen path uses a compare instruction to set flags, a `SETcc` instruction to write the condition byte, and `MOVZX` to materialize a full zero-or-one boolean value; loads/stores may surround this sequence. A branch consuming the boolean may also require its own test/branch sequence.

Schema 2.2 provides one latency, one initiation interval and one resource-alternative set per OIR opcode. It cannot describe the internal dependencies and per-cycle resource reservations of this multi-instruction lowering bundle. Assigning the cost of `CMP` alone to the OIR comparison would undercount work and could produce an invalid schedule.

Therefore all six comparison opcodes are outside the Pass 13 eligible subset and remain unchanged. Boolean materialization and conditional-branch lowering must be specified together in a future target-lowering/MIR contract. Comparisons may be re-enabled only after a representation can express the full bundle and its internal dependencies/resources; do not approximate them as a single `CMP` cost.

## 4. Evidence mapping rules

1. Map each OIR opcode to the exact instruction form in §2, not to a mnemonic family or a superficially similar instruction.
2. Record whether a measurement is exact-SKU or a microarchitecture proxy. Kaby Lake measurements from a Core i7-7700 remain proxy evidence for the Core i5-7300HQ; they must never be described as exact-SKU measurements.
3. The schema 2.2 scalar latency and initiation interval must conservatively represent every listed eligible resource alternative. If alternatives have different measured latency or initiation interval, use the maximum only when the source facts and semantics justify that conservative aggregation; otherwise split the form or leave the opcode ineligible.
4. A resource alternative represents the complete set of resources required by one issue event. Multi-uop forms that require reservations across different cycles cannot be represented by a single atomic alternative and are ineligible under this contract.
5. Issue width remains a separate global bound. It must not be inferred from a single opcode's throughput.
6. Every imported value requires traceable evidence for the exact instruction form, operand width, operand arrangement, metric and eligible ports/resources.

## 5. Required scheduler behavior

- The required schema 2.2 opcode set is exactly the eight operations in §2.
- Comparison opcodes, boolean-result operations, floating-point operations, narrow integer operations, immediate-form operations and unsupported mixed-width forms cause the containing block to remain unchanged.
- The scheduler must not silently ignore an unsupported operation while moving neighboring operations across it.
- The independent OIR Verifier remains mandatory after every optimizer pass.

## 6. Future extension

Before comparisons or other multi-instruction OIR operations can enter O4, define a target-lowering representation (for example, a verified internal machine IR) that records each lowered instruction, operand/result mapping, internal dependency, latency and per-cycle resource reservation. The OIR-to-lowered-instruction mapping must be reversible or carry stable provenance so scheduling can be mapped back safely. This is a later stage; schema 2.2 must not be stretched to imply bundle support.

## 7. Current implementation boundary

The current Pass 13 implementation is restricted to the eight single-instruction 64-bit integer operations above. The scheduler does not perform machine lowering, register allocation or final Codegen. Same-value `SUB` and `BIT_XOR` operands are explicitly excluded until schema 2.2 can represent zero-idiom rename handling. No concrete i5-7300HQ scheduling values are approved by this contract. Build/test/CI evidence remains separate and is not claimed here.