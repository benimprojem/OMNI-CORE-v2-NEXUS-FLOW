# Kaby Lake Client Core — Shared O4 Evidence

**Document ID:** OC2-OIR-O4-KBL-CORE-001  
**Version:** 1.5.00  
**Status:** Eight-opcode scheduling facts and shared Kaby Lake proxy provenance are source-reviewed; both schema 2.2 candidate profiles are populated; runtime validation remains pending. Runtime validation remains pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Scope and interpretation

Intel Core i7-7700 and Core i5-7300HQ are distinct retail CPU SKUs, not the same complete processor. Both are 7th Generation Intel Core products formerly codenamed **Kaby Lake**, fabricated on 14 nm, and use the same broad Kaby Lake client-core microarchitecture.

For O4 this permits a shared **Kaby Lake core implementation evidence layer** for instruction execution behavior where the source identifies Kaby Lake and the measured behavior is core-local. It does not permit copying SKU-specific clocks, cache sizes, core/thread counts, power limits, or platform properties between profiles.

The user's hardware observation is treated as a request to share core-level scheduling evidence between these two profiles. The public product specifications do not themselves establish that every fuse, stepping, microcode, or platform configuration is identical, so proxy provenance remains explicit.

## 2. SKU identity facts

| Field | Core i7-7700 | Core i5-7300HQ |
|---|---:|---:|
| Product segment | Desktop | Mobile |
| Codename | Kaby Lake | Kaby Lake |
| Lithography | 14 nm | 14 nm |
| Cores / threads | 4 / 8 | 4 / 4 |
| Base frequency | 3.60 GHz | 2.50 GHz |
| Max Turbo | 4.20 GHz | 3.50 GHz |
| Cache | 8 MB | 6 MB |
| TDP | 65 W | 45 W |
| Configurable TDP-down | Not listed | 35 W |

Primary vendor sources:
- Intel ARK, Core i7-7700: https://www.intel.com/content/www/us/en/products/sku/97128/intel-core-i77700-processor-8m-cache-up-to-4-20-ghz/specifications.html
- Intel ARK, Core i5-7300HQ: https://www.intel.com/content/www/us/en/products/sku/97456/intel-core-i57300hq-processor-6m-cache-up-to-3-50-ghz/specifications.html

These differences must remain separate in each CPU profile. In particular, the i7-7700's 8-thread capability must not be copied to the i5-7300HQ.

## 3. Shared execution evidence policy

uops.info publishes instruction latency, throughput and execution-port measurements grouped by microarchitecture. The Kaby Lake pages identify measurements made on a Core i7-7700. These measurements are accepted as **Kaby Lake client-core proxy evidence** for both profile evidence sets, not as independent measurements on an i5-7300HQ.

Sources:
- https://www.uops.info/
- https://www.uops.info/xml.html
- https://www.uops.info/background.html

Reviewed canonical forms already recorded in the i5 evidence ledger:
- `ADD_01 (R64, R64)`: latency 1 cycle from either input to result; one executed µop; eligible port set p0/p1/p5/p6; port-derived and loop throughput 0.25 cycles/instruction; unrolled observation 0.31.
- `IMUL (R64, R64)`: latency 3 cycles from either input to result; one executed µop; port p1; port-derived and measured throughput 1.00 cycles/instruction.

The measured unrolled ADD discrepancy remains recorded. Do not normalize or discard it.

## 4. Six remaining Pass 13 operations — source-reviewed proxy mapping

The canonical lowering contract maps the six OIR operations to these exact 64-bit register forms:

| OIR opcode | Machine form | Latency | µops | Eligible ports | Per-port II |
|---|---|---:|---:|---|---:|
| SUB | SUB64rr | 1 | 1 | p0/p1/p5/p6 | 1 |
| NEG | NEG64r | 1 | 1 | p0/p1/p5/p6 | 1 |
| BIT_AND | AND64rr | 1 | 1 | p0/p1/p5/p6 | 1 |
| BIT_OR | OR64rr | 1 | 1 | p0/p1/p5/p6 | 1 |
| BIT_XOR | XOR64rr | 1 | 1 | p0/p1/p5/p6 | 1 |
| BIT_NOT | NOT64r | 1 | 1 | p0/p1/p5/p6 | 1 |

Evidence and applicability:
- Agner Fog's Skylake client instruction table reports one µop, one-cycle latency, p0156 eligibility and 0.25 cycles/instruction aggregate reciprocal throughput for SUB r,r; NEG r; AND/OR/XOR r,r. Four ports at one µop per cycle explain the aggregate 0.25 result and the schema's per-port initiation interval of 1 cycle.
- The NOT register form is listed with the same one-µop/one-cycle/p0156 behavior in the Skylake-X table. This is a weaker proxy than the client table; LLVM's Skylake Client instruction model independently maps NOT64r to WriteALU, and WriteALU resolves to SKLPort0156.
- LLVM's X86 instruction definitions explicitly instantiate AND, OR, XOR, ADD and SUB register forms through the WriteALU instruction class; NEG64r and NOT64r also use WriteALU. The Skylake Client scheduling model defines WriteALU as one µop, latency 1, resource cycles 1 on ports 0/1/5/6.
- Agner's microarchitecture reference describes Kaby Lake as based on the Skylake client core design. These Skylake/Skylake-X values are therefore explicitly marked as microarchitecture-level proxies, not as direct i7-7700 SKU measurements. ADD and IMUL remain direct Kaby Lake measurements from uops.info.

Sources:
- Agner Fog, *Instruction Tables*: https://www.agner.org/optimize/instruction_tables.pdf (Skylake client p. 296; Skylake-X p. 313).
- Agner Fog, *The microarchitecture of Intel, AMD and VIA CPUs*: https://www.agner.org/optimize/microarchitecture.pdf (Skylake/Kaby Lake client core discussion).
- LLVM X86 arithmetic definitions: https://llvm.googlesource.com/llvm-project/+/refs/heads/main/llvm/lib/Target/X86/X86InstrArithmetic.td
- LLVM Skylake Client scheduling model: https://llvm.googlesource.com/llvm-project/+/refs/heads/main/llvm/lib/Target/X86/X86SchedSkylakeClient.td
- LLVM X86 processor model: https://llvm.googlesource.com/llvm-project/+/refs/heads/main/llvm/lib/Target/X86/X86.td

Zero-idiom boundary: SUB64rr and XOR64rr with identical SSA inputs lower to same-register zeroing idioms and are not assigned the ordinary ALU cost. Pass 13 leaves the whole containing block unchanged until schema support for rename-stage zero idioms exists. Distinct SSA inputs remain eligible.

## 5. Issue-width and resource-capacity evidence

The Intel 64 and IA-32 Optimization Reference Manual, document 248966-050US (April 2024), §2.7.1–2.7.2 and Table 2-13, describes the **Skylake Client** front end as delivering up to 5 µops/cycle from legacy decode or 6 µops/cycle from the Decoded I-cache (DSB) into the Instruction Decode Queue. The same section separately lists backend dispatch capabilities: scalar ALU operations can use ports 0, 1, 5 and 6; port 1 additionally lists slow integer operations; port 5 lists fast LEA and vector capabilities; port 6 lists shifts and branch. This supports the existence and role of the four scalar-ALU-capable ports, but it is not a Kaby Lake-specific measured resource-capacity table.

Primary source:
- Intel, *64 and IA-32 Architectures Optimization Reference Manual: Volume 1*, document 248966-050US, §2.7.1–2.7.2, Table 2-13, pp. 2-34–2-35: https://cdrdv2-public.intel.com/821612/248966-Optimization-Reference-Manual-V1-050.pdf

The 5/6 µops figures are **front-end delivery rates**, not backend issue width. The manual's Skylake Client port map is architectural context only; by itself it does not establish the exact Kaby Lake per-cycle capacity for each resource declaration in schema 2.2. The separate uops.info port model below supports capacity 1 per physical port. Do not copy 5 or 6 into `issue_width`, and do not count four ALU-capable ports as an issue-width value.

The manual describes Skylake Client, not a direct Kaby Lake measurement. It is therefore retained as corroborating architectural context, not substituted for the uops.info Kaby Lake records. The distinction also prevents confusion with the manual's other microarchitectures: for example, the same document describes Golden Cove as a 6-wide allocation / 8-wide retirement machine with 12 execution ports, which is not applicable to these Kaby Lake profiles.

### 5.1 Per-port capacity evidence

The uops.info background methodology states that an Intel Core execution port accepts at most one µop in each cycle, and its supported-microarchitecture list identifies the Kaby Lake measurements as measurements on a Core i7-7700. This supports a per-cycle capacity of **1** for each physical execution port represented as an individual resource in the Kaby Lake client-core model. For the current Pass 13 scalar integer subset, the relevant ALU-capable ports are p0, p1, p5 and p6; the Kaby Lake instruction records already reviewed identify eligibility on these ports.

Source: https://www.uops.info/background.html (pipeline/port model and supported-microarchitecture list).

This closes only the individual-port capacity fact. It does not establish that every opcode can use every port; per-opcode eligibility is separately established in §4 by the exact register-form lowering and the Skylake Client WriteALU model. The capacity fact is represented once per shared physical port, not duplicated per opcode.

### 5.2 Kaby Lake backend dispatch upper bound

The Kaby Lake section of the uops.info MFENCE record reports the port-usage expression:

1*p0156 + 2*p06 + 1*p237 + 1*p4

The uops.info port notation defines a mask such as p237 as the alternatives ports 2, 3 and 7; p0156 means ports 0, 1, 5 and 6. The union of the Kaby Lake port identifiers present in this record is therefore p0 through p7: eight physical dispatch ports. The same methodology states that each Intel Core execution port can accept at most one µop per cycle.

Sources:
- Kaby Lake MFENCE measurements: https://www.uops.info/html-instr/MFENCE.html (Kaby Lake section).
- Port-mask notation and per-port acceptance rule: https://www.uops.info/background.html.

This supports a backend dispatch ceiling of **8 single-µop issues per cycle** for the Kaby Lake client core. Agner's microarchitecture reference independently describes eight execution ports and an eight-µop theoretical execution-unit ceiling. Therefore record issue_width = 8 as the global upper bound for this single-µop scheduling domain. This is not sustained application throughput; Pass 13's scalar integer operations are capped at four/cycle by the four p0/p1/p5/p6 ALU resources.

The Pass 13 subset is narrower: its scalar integer operations are eligible only on p0, p1, p5 and p6. With capacity 1 per port, these four shared resources impose the effective maximum of four such integer operations per cycle. The other four dispatch ports do not increase this subset's integer ALU throughput.

### 5.3 Allocation and front-end values are separate

LLVM's Skylake Client scheduling model sets its own IssueWidth to 6 with a comment identifying that number as the decode/front-end delivery limit, while separately describing eight execution ports. OCC's schema 2.2 issue_width is explicitly the backend single-µop dispatch ceiling, so the LLVM front-end value of 6 is not imported. This preserves the distinction between decode width and execution-port dispatch.

Source: LLVM X86SchedSkylakeClient.td, https://llvm.googlesource.com/llvm-project/+/refs/heads/main/llvm/lib/Target/X86/X86SchedSkylakeClient.td

Likewise, the Intel Optimization Reference Manual's 5/6 µops-per-cycle decode/DSB values are front-end delivery rates, not backend issue width. Neither number is imported into issue_width.

## 6. Profile derivation

Two distinct CPU implementation profiles are required:
- `Intel_Core_i7_7700`
- `Intel_Core_i5_7300HQ`

Both may reference this shared Kaby Lake core evidence ledger for core-local scheduling facts, while retaining their own vendor identity, SKU fields and profile IDs. Every imported fact carries its own provenance record in the concrete profile descriptor. Each record identifies its actual measured source (i7-7700 Kaby Lake, Skylake client or Skylake-X) and separately records its Kaby Lake core-design proxy applicability.

A shared source ledger is not itself a Target Profile descriptor. Both schema 2.2 candidate descriptors now contain all required Pass 13 opcode records, issue width, resource capacities and matching evidence records. Their runtime acceptance remains pending the consolidated parser/Optimizer/Verifier tests.

## 7. Current decision

- Shared Kaby Lake core evidence is allowed for both CPU profile evidence sets with explicit proxy provenance.
- SKU-specific identity/feature facts remain separate.
- ADD and MUL evidence is source-reviewed.
- SUB, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT use explicit Skylake/Kaby Lake microarchitecture proxy provenance; identical-input SUB/XOR zero idioms are excluded.
- Front-end delivery facts are documented but explicitly excluded from backend issue-width inference.
- Kaby Lake's eight-port backend dispatch ceiling supports issue_width=8 for the current single-µop scheduling domain; p0/p1/p5/p6 each have capacity 1 and cap the current scalar integer subset at four issues/cycle. All eight opcode records now have source-reviewed latency, per-port II and eligibility mappings.
- Both schema 2.2 candidate profiles are populated with complete evidence; runtime O4 validation remains pending the consolidated test window.
