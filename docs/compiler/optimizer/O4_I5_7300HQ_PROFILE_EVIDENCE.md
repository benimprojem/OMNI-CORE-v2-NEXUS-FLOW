# Intel Core i5-7300HQ — O4 CPU Profile Evidence

**Status:** Exact CPU identity and explicit Kaby Lake proxy scheduling evidence are recorded. Candidate schema 2.2 profile is populated; runtime validation remains pending.  
**Intended profile ID:** `Intel_Core_i5_7300HQ`  
**Profile role:** `cpu_implementation`  
**Current candidate descriptor schema:** 2.2  
**Target registry:** unified `targets/` registry  
**Evidence policy:** direct Kaby Lake i7-7700 measurements and Skylake-family instruction-table/model evidence may be used as explicitly caveated Kaby Lake core-design proxies; SKU-specific properties remain separate. See [shared Kaby Lake core evidence](O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md).

## 1. Exact processor identity

Intel's official product specification identifies the processor as:

- Product: Intel Core i5-7300HQ
- Product family: 7th Generation Intel Core i5
- Former codename: Kaby Lake
- Segment: Mobile
- Process: 14 nm
- Cores / threads: 4 / 4
- Base frequency: 2.50 GHz
- Maximum Turbo frequency: 3.50 GHz
- Cache: 6 MB
- TDP: 45 W (configurable TDP-down: 35 W)
- ISA: Intel 64; SSE4.1, SSE4.2 and AVX2

Primary source: Intel ARK, “Intel Core i5-7300HQ Processor Specifications”:
https://www.intel.com/content/www/us/en/products/sku/97456/intel-core-i57300hq-processor-6m-cache-up-to-3-50-ghz/specifications.html

The CPU implementation descriptor must use the exact SKU identity above. It must not be named after the broader Kaby Lake family or silently substituted with another Kaby Lake processor. Vendor-published identity and ISA facts do not establish issue width, execution-resource capacities, opcode latency or initiation interval.

## 2. Scheduling evidence availability

uops.info publishes independently measured Kaby Lake instruction data on a Core i7-7700. Agner Fog's Skylake-family instruction tables and LLVM's Skylake Client scheduling model provide explicitly caveated core-design proxy evidence for the six remaining simple ALU forms. None of these sources is represented as a direct i5-7300HQ measurement.

Sources:
- https://www.uops.info/
- https://www.uops.info/xml.html
- https://www.uops.info/background.html

These sources are accepted only as Kaby Lake client-core proxy evidence for the i5-7300HQ. ADD/IMUL remain i7-7700 measurements; SUB/NEG/AND/OR/XOR use Skylake client measurements; NOT uses a Skylake-X measurement with an LLVM Skylake Client cross-check. None is a direct i5-7300HQ measurement. The proxy is appropriate only for core-local instruction execution facts after exact instruction-form and lowering review; clocks, cache, core/thread topology, power and platform behavior remain SKU-specific. It reports x86 instruction-form latency, throughput, micro-op counts and port usage; these are not automatically OIR opcode costs. Before importing any value, OCC must define the canonical machine-instruction lowering represented by each scheduled OIR opcode and operand domain. Comparisons are excluded from the current Pass 13 set because their boolean result requires a multi-instruction lowering bundle; see [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md). Every imported proxy fact must explicitly record:

- source class: `independently_measured`;
- measured processor/source: explicitly recorded per fact (Core i7-7700, Skylake client, or Skylake-X);
- measured microarchitecture: explicitly recorded per fact;
- applicability: Kaby Lake client-core design proxy, not an i5-7300HQ-specific measurement;
- caveat: SKU-level equivalence has not been independently measured on the i5-7300HQ.

All eight opcode costs now have traceable facts. ADD and IMUL use direct Kaby Lake measurements on the i7-7700 as explicitly caveated core-level proxies for this i5 SKU. SUB, NEG, AND, OR, XOR and NOT use Skylake-family measurements/model cross-checks as Kaby Lake core-design proxies; none are represented as direct i5-7300HQ measurements. The Pass 13 issue_width is 4, based on the four integer execution units in the Skylake/Kaby Lake client design; p0/p1/p5/p6 each have capacity 1. Eight physical execution ports include non-ALU resources and are not this scheduling-domain issue width.

### Source-reviewed Kaby Lake instruction forms

Two exact register-register forms have now been checked against the Kaby Lake sections of uops.info:

| Canonical form | Latency | Executed µops | Kaby Lake port usage | Throughput observation |
|---|---:|---:|---|---|
| `ADD_01 (R64, R64)` | 1 cycle from either input to result | 1 | `1*p0156` | port-derived 0.25 cycles/instruction; measured loop 0.25, unrolled 0.31 |
| `IMUL (R64, R64)` | 3 cycles from either input to result | 1 | `1*p1` | port-derived and measured 1.00 cycles/instruction |

Sources: [uops.info ADD_01 (R64, R64)](https://www.uops.info/html-instr/ADD_01_R64_R64.html) and [uops.info IMUL (R64, R64)](https://www.uops.info/html-instr/IMUL_R64_R64.html). The ADD page reports one executed µop with eligibility on ports 0/1/5/6; the IMUL page reports one executed µop on port 1. The unrolled ADD measurement differs from its port-derived and loop measurement, so that discrepancy is retained rather than silently normalized.

ADD and IMUL are direct Kaby Lake client-core facts measured on Core i7-7700 and are used here only as i7-to-i5 microarchitecture proxies. The six other operations use explicitly documented Skylake-family proxy evidence and LLVM's Skylake Client scheduling model cross-check. The exact forms, latency, per-port II and eligibility mappings are now source-reviewed. The schema 2.2 candidate profile contains all 29 required evidence records. It remains a candidate until runtime parser, Optimizer and Verifier integration tests are run.

## 3. Schema 2.2 resource model

The former schema 2.1 single-`functional_unit_id` model has been replaced outright. The pre-release project does not retain a compatibility parser or translation layer for that representation.

The schema 2.2 model is now implemented in the Target Profile C data model, host parser/validator and Pass 13 scheduler. It represents:

- individual execution resources/ports and shared per-cycle capacities;
- opcode latency and initiation interval as separate facts;
- one or more eligible resource alternatives per opcode;
- conjunctive resource groups that must be reserved atomically;
- shared-port contention across different opcodes;
- deterministic canonical alternative ordering and first-feasible selection;
- evidence for issue width, every resource capacity, every opcode latency/II and every opcode eligibility mapping.

The host and Optimizer independently parse and validate the same exact descriptor bytes through the resolved job-bound artifact. The artifact carries bounded text descriptors and a composition hash; it does not serialize C structs.

The current Pass 13 subset is limited to eight 64-bit integer arithmetic/bitwise operations with register operands: ADD, SUB, MUL, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT. Comparisons, floating-point arithmetic and narrower integer widths remain unscheduled. The OIR lowering contract is specified in [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md); the schema and scheduling policy are specified in [O4_RESOURCE_ELIGIBILITY_MODEL.md](O4_RESOURCE_ELIGIBILITY_MODEL.md), with the host/Optimizer handoff in [O4_TARGET_PROFILE_HANDOFF_DESIGN.md](O4_TARGET_PROFILE_HANDOFF_DESIGN.md).

## 4. Eligibility decision

The exact identity and vendor-published feature facts remain SKU-specific. The current i5 CPU implementation candidate descriptor is schema 2.2; family profile selection remains separate.

The candidate contains complete source-backed scheduling facts, but remains runtime O4-ineligible until:

1. [x] every required Pass 13 issue/resource/opcode fact has traceable, correctly scoped evidence;
2. [x] every proxy identifies its actual measured source and Kaby Lake applicability caveat;
3. [ ] the complete schema 2.2 CPU descriptor is independently accepted by the host and Optimizer;
4. [ ] the registered O4 parser, evidence, artifact, scheduler, CLI, Optimizer DLL and independent Verifier tests pass in the consolidated validation window;
5. [x] one static cross-layer review is complete.

Do not fabricate exact-SKU measurements, convert undocumented assumptions into evidence, or mark O4 runtime-validated while the remaining parser and integration gates are open.
