# Intel Core i7-7700 — O4 CPU Profile Evidence

**Status:** Exact SKU identity, direct ADD/IMUL Kaby Lake measurements and six explicitly caveated Skylake-family proxy mappings are documented. Candidate schema 2.2 profile is populated; runtime validation remains pending.  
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

## 3. Remaining Pass 13 facts — explicit microarchitecture proxies

| OIR opcode | Canonical form | Latency | µops | Port set | Per-port II | Evidence |
|---|---|---:|---:|---|---:|---|
| SUB | SUB64rr | 1 | 1 | p0/p1/p5/p6 | 1 | Skylake client proxy |
| NEG | NEG64r | 1 | 1 | p0/p1/p5/p6 | 1 | Skylake client proxy |
| BIT_AND | AND64rr | 1 | 1 | p0/p1/p5/p6 | 1 | Skylake client proxy |
| BIT_OR | OR64rr | 1 | 1 | p0/p1/p5/p6 | 1 | Skylake client proxy |
| BIT_XOR | XOR64rr | 1 | 1 | p0/p1/p5/p6 | 1 | Skylake client proxy |
| BIT_NOT | NOT64r | 1 | 1 | p0/p1/p5/p6 | 1 | Skylake-X proxy; LLVM client cross-check |

Agner Fog's instruction tables report one µop, latency 1 and p0156 for SUB/NEG/AND/OR/XOR on the Skylake client design. NOT64r is reported with the same characteristics in the Skylake-X table; LLVM's Skylake Client instruction definitions independently map NOT64r to WriteALU. LLVM's Skylake Client scheduling model maps WriteALU to ports p0/p1/p5/p6, latency 1, resource cycles 1 and one µop. Agner's microarchitecture reference describes Kaby Lake as based on the same Skylake client core design.

These are measured microarchitecture-level proxies, not direct i7-7700 measurements. They are explicitly identified as such in each schema 2.2 evidence record. ADD and IMUL remain direct Kaby Lake measurements on the i7-7700. Source references and scope are recorded in [the shared Kaby Lake evidence ledger](O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md).

Zero-idiom exclusion: SUB64rr and XOR64rr with identical SSA inputs are rename-stage zeroing idioms, not ordinary ALU operations. Pass 13 leaves a block containing either form unchanged. Distinct SSA inputs are scheduled using the ordinary p0156 cost.

## 4. Issue width and execution-resource capacity

Per-opcode port usage does not alone establish global issue width or all per-cycle resource capacities. Intel's Optimization Reference Manual gives front-end delivery rates separately from the backend execution-port diagram; neither front-end delivery rate is the scheduler issue-width value required by Pass 13. See the shared Kaby Lake evidence ledger for the source and scope distinction.

Per-port capacity is supported at one µop per cycle for each modeled physical execution port. Agner's Skylake pipeline analysis states that the design targets four instructions per clock and that common integer instructions have four execution units. Kaby Lake client models use the same core design, so issue_width=4 is the correct Pass 13 scalar integer scheduling-domain ceiling. The Kaby Lake MFENCE port mask independently confirms eight physical ports, but those include non-ALU units and do not set this field. The four modeled p0/p1/p5/p6 resources each have capacity 1.

## 5. O4 eligibility

The i7-7700 is the direct measured SKU for the shared Kaby Lake ledger, but that does not by itself make the profile O4 eligible. The candidate schema 2.2 descriptor now contains all eight opcode costs, four shared ALU resources and 29 provenance records. The ADD/IMUL facts are direct Kaby Lake measurements; the other six costs carry explicit Skylake-family proxy provenance. The descriptor is not marked runtime-validated until the registered host/Optimizer parser and integration tests are run.

The profile is an O4 candidate, not a runtime-validated O4 profile. The identity facts remain valid for O1–O3 CPU compatibility independently of scheduling validation.
