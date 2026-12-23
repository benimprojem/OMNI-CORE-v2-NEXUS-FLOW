# Intel Core i7-7700 — O4 CPU Profile Evidence

**Status:** Exact SKU identity and shared Kaby Lake core measurements are documented. O4 scheduling profile remains ineligible pending complete schema 2.2 evidence.  
**Intended profile ID:** `Intel_Core_i7_7700`  
**Profile role:** `cpu_implementation`  
**Measured reference processor:** Core i7-7700  
**Shared core ledger:** [Kaby Lake shared core evidence](O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md)

## 1. Exact processor identity

Intel ARK identifies:
- Product: Intel Core i7-7700
- Product collection: 7th Generation Intel Core i7
- Former codename: Kaby Lake
- Segment: Desktop
- Lithography: 14 nm
- Cores / threads: 4 / 8
- Base frequency: 3.60 GHz
- Maximum Turbo frequency: 4.20 GHz
- Cache: 8 MB Intel Smart Cache
- TDP: 65 W

Primary source: https://www.intel.com/content/www/us/en/products/sku/97128/intel-core-i77700-processor-8m-cache-up-to-4-20-ghz/specifications.html

These are i7-7700-specific identity facts. Do not copy its clocks, cache, thread count or TDP to the i5-7300HQ descriptor.

## 2. Shared Kaby Lake execution measurements

uops.info identifies the Kaby Lake instruction measurements used here as measured on the Core i7-7700. This makes the i7-7700 the direct measurement reference for the shared Kaby Lake core ledger, unlike the i5-7300HQ profile which consumes the same facts as an explicitly caveated microarchitecture proxy.

Source: https://www.uops.info/

Source-reviewed canonical forms currently recorded:
- `ADD_01 (R64, R64)`: latency 1 cycle from either input to result; one executed µop; port eligibility p0/p1/p5/p6; port-derived and loop throughput 0.25 cycles/instruction; unrolled observation 0.31.
- `IMUL (R64, R64)`: latency 3 cycles from either input to result; one executed µop; port p1; port-derived, loop and unrolled throughput 1.00 cycles/instruction.

The ADD unrolled observation differs from the port-derived and loop observations. Preserve all three observations.

## 3. Remaining Pass 13 facts

The remaining operations are SUB, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT. Their exact machine instruction forms and Kaby Lake records must be reviewed against [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md).

For two-input XOR and SUB, avoid accidental same-register zero-idiom measurements when the OIR operation represents a general dependent binary operation. Unary NEG/NOT must use the exact form specified by the lowering contract. No values are inferred from other widths, operand aliases or multi-instruction expansions.

The six exact-form records have not been source-reviewed and remain unapproved.

## 4. Issue width and execution-resource capacity

Per-opcode port usage does not alone establish global issue width or all per-cycle resource capacities. Intel's Optimization Reference Manual gives front-end delivery rates separately from the backend execution-port diagram; neither front-end delivery rate is the scheduler issue-width value required by Pass 13. See the shared Kaby Lake evidence ledger for the source and scope distinction.

Per-port capacity is supported at one µop per cycle for each modeled physical execution port. The Kaby Lake MFENCE port mask spans p0–p7, and the uops.info port model states that each port accepts at most one µop/cycle; this supports issue_width=8 as the global single-µop backend dispatch ceiling. The current Pass 13 scalar integer subset uses only p0/p1/p5/p6, each capacity 1, so its effective resource ceiling is four issues/cycle. This is not a sustained-throughput claim.

## 5. O4 eligibility

The i7-7700 is the direct measured SKU for the shared Kaby Lake ledger, but that does not by itself make the profile O4 eligible. The concrete schema 2.2 descriptor still requires latency, initiation interval and exact eligibility evidence for all eight Pass 13 opcodes; complete provenance records; and independent host/Optimizer parser acceptance with static cross-layer review. The individual physical-port capacity=1 fact is documented, but each opcode's eligible port set remains a separate unclosed fact.

Until all requirements are met, this profile remains O4-ineligible. The identity facts can be used for O1–O3 CPU compatibility independently of scheduling eligibility.
