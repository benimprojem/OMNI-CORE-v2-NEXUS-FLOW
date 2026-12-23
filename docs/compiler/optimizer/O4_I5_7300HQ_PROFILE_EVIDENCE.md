# Intel Core i5-7300HQ — O4 CPU Profile Evidence

**Status:** Exact CPU identity and vendor-published architectural facts are recorded. O4 scheduling profile remains ineligible because complete, traceable scheduling evidence is not available.  
**Intended profile ID:** `Intel_Core_i5_7300HQ`  
**Profile role:** `cpu_implementation`  
**Current identity descriptor schema:** 2.0  
**Required O4 scheduling descriptor schema:** 2.2  
**Target registry:** unified `targets/` registry  
**Evidence policy:** shared Kaby Lake client-core measurements from the i7-7700 may be used as explicitly caveated microarchitecture proxy evidence; SKU-specific properties remain separate. See [shared Kaby Lake core evidence](O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md).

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

The uops.info project publishes independently measured instruction latency, throughput and execution-port usage for Intel microarchitectures. Its Kaby Lake measurements are documented as measurements on a Core i7-7700, not on an i5-7300HQ.

Sources:
- https://www.uops.info/
- https://www.uops.info/xml.html
- https://www.uops.info/background.html

This dataset is accepted as Kaby Lake client-core proxy evidence for the i5-7300HQ because both products use the Kaby Lake client-core microarchitecture. It remains an i7-7700 measurement, not a direct i5-7300HQ measurement. The proxy is appropriate only for core-local instruction execution facts after exact instruction-form and lowering review; clocks, cache, core/thread topology, power and platform behavior remain SKU-specific. It reports x86 instruction-form latency, throughput, micro-op counts and port usage; these are not automatically OIR opcode costs. Before importing any value, OCC must define the canonical machine-instruction lowering represented by each scheduled OIR opcode and operand domain. Comparisons are excluded from the current Pass 13 set because their boolean result requires a multi-instruction lowering bundle; see [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md). Every imported proxy fact must explicitly record:

- source class: `independently_measured`;
- measured processor: Core i7-7700;
- measured microarchitecture: Kaby Lake;
- applicability: microarchitecture-level proxy, not an i5-7300HQ-specific measurement;
- caveat: SKU-level equivalence has not been independently measured on the i5-7300HQ.

ADD and MUL evidence below is source-reviewed and may be referenced by both Kaby Lake profiles with explicit proxy provenance. The six remaining opcode facts and their exact port eligibility are not yet approved. The Kaby Lake MFENCE port mask spans p0–p7; combined with the uops.info rule that each port accepts at most one µop/cycle, this supports issue_width=8 as the global single-µop backend dispatch ceiling. For the Pass 13 scalar integer subset, p0/p1/p5/p6 each have capacity 1 and cap effective issue at four/cycle. The i5-7300HQ uses this as explicitly caveated i7-7700 Kaby Lake proxy evidence. Values must be extracted from a traceable measurement/document locator, mapped through the canonical OIR-to-machine lowering contract, and reviewed against the schema 2.2 metric definitions before inclusion.

### Source-reviewed Kaby Lake instruction forms

Two exact register-register forms have now been checked against the Kaby Lake sections of uops.info:

| Canonical form | Latency | Executed µops | Kaby Lake port usage | Throughput observation |
|---|---:|---:|---|---|
| `ADD_01 (R64, R64)` | 1 cycle from either input to result | 1 | `1*p0156` | port-derived 0.25 cycles/instruction; measured loop 0.25, unrolled 0.31 |
| `IMUL (R64, R64)` | 3 cycles from either input to result | 1 | `1*p1` | port-derived and measured 1.00 cycles/instruction |

Sources: [uops.info ADD_01 (R64, R64)](https://www.uops.info/html-instr/ADD_01_R64_R64.html) and [uops.info IMUL (R64, R64)](https://www.uops.info/html-instr/IMUL_R64_R64.html). The ADD page reports one executed µop with eligibility on ports 0/1/5/6; the IMUL page reports one executed µop on port 1. The unrolled ADD measurement differs from its port-derived and loop measurement, so that discrepancy is retained rather than silently normalized.

These are source-reviewed Kaby Lake client-core facts measured on Core i7-7700. They may be shared with the i5-7300HQ profile as microarchitecture proxy evidence, but are not direct measurements made on that SKU. They are not yet approved scheduling-profile values. SUB, NEG, AND, OR, XOR and NOT still require their own exact-form source review, exact per-opcode port eligibility for the six remaining operations and the schema 2.2 cross-check remain open. The global single-µop issue-width upper bound is now documented as 8. Individual physical-port capacity=1 is supported by the shared evidence ledger.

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

The exact identity and vendor-published feature facts can be recorded now. A schema 2.0 family profile continues to be used for platform-family selection; the CPU implementation profile must use schema 2.2 when O4 scheduling is requested.

The CPU must remain **O4-ineligible** until:

1. every required Pass 13 issue/resource/opcode fact has traceable, correctly scoped evidence;
2. any proxy evidence identifies its actual measured SKU and applicability caveat;
3. the complete schema 2.2 CPU descriptor is independently accepted by the host and Optimizer;
4. the registered O4 parser, evidence, artifact, scheduler, CLI, Optimizer DLL and independent Verifier tests pass in the consolidated validation window;
5. one static cross-layer review is complete.

Do not fabricate exact-SKU measurements, convert undocumented assumptions into evidence, or mark O4 complete while these gates remain open.
