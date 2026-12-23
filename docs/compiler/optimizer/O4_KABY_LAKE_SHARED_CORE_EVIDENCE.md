# Kaby Lake Client Core — Shared O4 Evidence

**Document ID:** OC2-OIR-O4-KBL-CORE-001  
**Version:** 1.1.00  
**Status:** Shared microarchitecture evidence reviewed; complete O4 scheduling evidence remains open.  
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

## 4. Six remaining Pass 13 operations

The remaining OIR operations are SUB, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT. Their exact machine instruction forms must be resolved against the canonical lowering contract before numeric values are imported.

Important special case: `XOR r64,r64` with identical source/destination register is a zero idiom and may be recognized by register renaming. It is not representative of a general dependent XOR. Measurements must use distinct source and destination operands for the scheduled two-input OIR operation. The same-form/zero-idiom distinction must be preserved for SUB if the source form aliases operands.

Unary NEG and NOT must be mapped to their exact in-place or three-operand machine forms as defined by the lowering contract. Do not infer unary costs from a multi-instruction expansion or from a different operand width.

The six exact-form pages and their Kaby Lake measurements have not all been independently source-reviewed. They therefore remain **unapproved**, rather than being filled with guessed values.

## 5. Issue-width and resource-capacity evidence

The Intel 64 and IA-32 Optimization Reference Manual, document 248966-048, §2.6.1 and Figure 2-8, describes the **Skylake Client** front end as delivering up to 5 µops/cycle from the legacy decode path or 6 µops/cycle from the Decoded I-cache (DSB) into the Instruction Decode Queue. Its execution-engine diagram separately identifies integer-ALU-capable ports 0, 1, 5 and 6.

Source:
- Intel, *64 and IA-32 Architectures Optimization Reference Manual*, document 248966-048, §2.6.1 and Figure 2-8: https://cdrdv2-public.intel.com/671488/248966-Software-Optimization-Manual-V1-048.pdf

These figures are **front-end delivery rates**, not the Pass 13 scheduler's global backend issue width. The port diagram identifies execution-resource classes, but does not by itself establish the per-cycle capacity required by the schema 2.2 resource table. Neither 5 nor 6 may be copied into `issue_width`; nor may port count be used as issue width or port capacity.

The manual is used here only as architectural context for the Skylake Client pipeline. It is not a direct Kaby Lake measurement and does not replace the uops.info Kaby Lake instruction records.

No issue-width or resource-capacity number is approved by this document. Do not derive issue width by simply counting named ports, and do not infer capacity from the number of alternative ports.

## 6. Profile derivation

Two distinct CPU implementation profiles are required:
- `Intel_Core_i7_7700`
- `Intel_Core_i5_7300HQ`

Both may reference this shared Kaby Lake core evidence ledger for core-local scheduling facts, while retaining their own vendor identity, SKU fields and profile IDs. Every imported fact must still carry its own provenance record in the concrete profile descriptor, with the measured processor recorded as Core i7-7700 and applicability recorded as Kaby Lake client-core proxy.

A shared source ledger is not itself a Target Profile descriptor. O4 eligibility requires complete schema 2.2 descriptors for both CPU profiles, all required Pass 13 opcode records, issue width and resource capacities, and matching evidence records. Neither profile may be marked O4 eligible until that gate is satisfied.

## 7. Current decision

- Shared Kaby Lake core evidence is allowed for both CPU profile evidence sets with explicit proxy provenance.
- SKU-specific identity/feature facts remain separate.
- ADD and MUL evidence is source-reviewed.
- SUB, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT exact-form evidence remains open.
- Front-end delivery facts are documented but explicitly excluded from backend issue-width inference.
- Issue-width and resource-capacity evidence remains open.
- Both CPU profiles remain O4-ineligible until the schema 2.2 evidence gate is complete.
