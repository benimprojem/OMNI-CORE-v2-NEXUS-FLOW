# Intel Core i5-7300HQ — O4 CPU Profile Evidence

**Status:** Identity confirmed; O4 scheduling profile is not yet eligible.  
**Intended profile ID:** `Intel_Core_i5_7300HQ`  
**Profile role:** `cpu_implementation`  
**Target registry:** unified `targets/` registry  
**Evidence policy:** no scheduling values are inferred from a different SKU.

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

The CPU implementation descriptor must use the exact SKU identity above. It must not be named after the broader Kaby Lake family or silently substituted with another Kaby Lake processor.

## 2. Scheduling evidence availability

The uops.info project publishes independently measured instruction latency, throughput and execution-port usage for Intel microarchitectures. Its Kaby Lake measurements are documented as measurements on a Core i7-7700, not on an i5-7300HQ.

Sources:
- https://www.uops.info/
- https://www.uops.info/xml.html
- https://www.uops.info/background.html

This dataset is useful as Kaby Lake microarchitecture evidence, but it is not an exact-SKU measurement of the i5-7300HQ. Any future use must explicitly record:
- source class: `independently_measured`;
- measured processor: Core i7-7700;
- measured microarchitecture: Kaby Lake;
- applicability: microarchitecture-level proxy, not an i5-7300HQ-specific measurement;
- caveat: SKU-level equivalence has not been independently measured on the user's processor.

No per-opcode latency, initiation interval, issue-width or functional-unit capacity value is approved by this document. Values must be extracted from a traceable measurement/document locator and reviewed against the scheduler's metric definitions before inclusion.

## 3. Required scheduler-model correction

The current Pass 13 profile model maps each opcode to one `functional_unit_id`, with a capacity and an initiation interval. That representation cannot express an instruction eligible for multiple execution ports while also accounting for contention between different instructions sharing some of those ports.

Kaby Lake execution-port data is not accurately represented by inventing one exclusive functional-unit class per opcode or by summing port capacities into one generic integer unit. Either shortcut can permit impossible parallel issue or unnecessarily serialize valid schedules.

Before this processor profile can authorize O4 scheduling, the profile schema and scheduler must support a bounded, deterministic resource-eligibility model. At minimum it must represent:
- individual execution resources/ports and their per-cycle capacity;
- an opcode's permitted resource alternatives or resource groups;
- multi-resource operations where applicable;
- shared-port contention across different opcodes;
- a deterministic assignment policy that never reserves the same physical resource twice in one cycle;
- independently evidenced latency and initiation interval with explicit metric definitions.

The revised representation must be versioned, bounded, validated independently by the host and Optimizer DLL, preserved in the resolved job-bound artifact, and covered by positive and negative tests. Existing schema 2.1 profiles must retain their documented compatibility behavior; do not reinterpret their single-unit fields.

## 4. Eligibility decision

The exact identity and vendor-published feature facts can be recorded now. A schema 2.0 identity/compatibility descriptor may be used for non-O4 target pairing, subject to the normal compatibility validator.

The CPU must remain **O4-ineligible** until:
1. the resource-eligibility model is versioned and implemented end-to-end;
2. all required Pass 13 opcode facts have traceable, correctly scoped evidence;
3. the host parser, Optimizer parser/codec and independent Verifier handoff preserve and validate the facts;
4. the registered O4 suite passes in the planned consolidated validation window.

Do not fabricate exact-SKU measurements, convert undocumented assumptions into evidence, or mark O4 complete while these gates remain open.
