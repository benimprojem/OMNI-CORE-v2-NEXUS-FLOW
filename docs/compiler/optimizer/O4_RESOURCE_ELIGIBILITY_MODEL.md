# O4 Pass 13 — Resource Eligibility Model

**Document ID:** OC2-OIR-O4-RESOURCE-001  
**Version:** 1.2.00  
**Status:** Normative model implemented in the host Target Profile parser/validator, Optimizer reparse gate and Pass 13 scheduler. Static source-consistency review of the Pass 13 eight-opcode scope and comparison exclusion is complete. Tests/build/CI are registered or available but remain unrun under the current test hold; concrete CPU scheduling evidence is still missing.
**Compatibility policy:** Pre-release project; schema replacement is permitted and no legacy scheduling compatibility is required.  
**Branch:** `refactor/c-core-roadmap`

## 1. Problem and compatibility boundary

Target Profile schema 2.1 currently gives each opcode exactly one `functional_unit_id`. Pass 13 consequently reserves a lane in one exclusive unit class. This cannot model an instruction that may issue on any one of several execution ports, nor contention when different opcodes share some eligible ports.

The project is pre-release and has no compatibility obligation. Schema 2.2 replaces the former schema 2.1 scheduling representation outright. Remove the old `functional_unit_id`, functional-unit tables, old opcode tuple parser and their evidence keys from the implementation. Schema 2.1 CPU scheduling profiles are obsolete and must be rejected rather than translated or supported in parallel. Family profiles continue using the common target schema fields; CPU implementation profiles use the new schema 2.2 resource model.

## 2. Resource model

The model separates physical issue resources from instruction eligibility:

- **Resource:** one schedulable execution resource/port, with a stable ID and positive per-cycle capacity.
- **Opcode scheduling record:** stable OIR opcode wire ID, result latency, initiation interval, and one or more eligible resource alternatives.
- **Alternative:** one resource on which the operation may issue.
- **Resource group:** a set of resources that must be reserved together for one operation. Groups are alternatives; resources within a group are conjunctive.
- **Capacity:** resource capacity is shared globally by every opcode that names that resource. It is never copied per opcode.
- **Issue width:** independent upper bound on single-µop instructions dispatched per cycle in the declared scheduling domain. Multi-µop instructions are outside Pass 13 and require a future bundle-lowering model; the value is not a sustained-throughput prediction.
- **Latency:** earliest dependent-use cycle offset from issue, in cycles.
- **Initiation interval:** minimum cycle distance between successive issues using the same operation reservation on a given resource/group. It is not interchangeable with latency.

A simple one-port operation has one alternative containing one resource. An operation eligible on ports 0, 1, or 5 has three single-resource alternatives. A multi-resource operation has an alternative group containing every resource it must reserve atomically.

## 3. Bounded schema 2.2 text representation

An O4-eligible CPU implementation profile uses schema 2.2 and the `[target_info]`, `[cpu]`, `[resources]`, `[scheduling]` and `[scheduling_evidence]` sections. Identity-only schema 2.0 CPU profiles remain available for non-O4 family/CPU compatibility checks and must not carry scheduling sections or evidence. `issue_width` and `scheduling_complete` remain in `[cpu]`. Resource declarations must appear in `[resources]` before the `[scheduling]` section so every alternative resolves against an already-declared resource. Schema 2.2 is the only supported CPU scheduling representation.

Illustrative grammar (values are examples only, not hardware facts):

```ini
schema_major = 2
schema_minor = 2
profile_kind = "cpu_implementation"
issue_width = <positive integer>
scheduling_complete = true

[resources]
resource_<id> = <capacity_per_cycle>

[scheduling]
opcode_<wire_id> = <latency_cycles>,<initiation_interval_cycles>,<alternative-list>
```

The alternative-list grammar is:

- alternatives separated by `|`;
- resources within one alternative separated by `+`;
- resource IDs follow the existing bounded ASCII identifier grammar.

For example, `opcode_16 = 1,1,p0|p1|p5` means one operation may choose one of three resources. `opcode_23 = 4,1,p0+p1|p5+p6` means it must reserve either the pair `p0+p1` or the pair `p5+p6`. These examples define syntax only.

No whitespace-sensitive escaping, implicit wildcard, default resource, or unknown-resource fallback is permitted. Duplicate resources inside an alternative, duplicate alternatives, empty alternatives, unknown IDs, duplicate opcode IDs, malformed delimiters, trailing separators, and overlong records are rejected.

## 4. Hard bounds

The initial bounded implementation shall use explicit compile-time limits, reviewed together across host parser, Optimizer parser, artifact and scheduler:

- at most 64 resources per CPU profile;
- at most 128 opcode records;
- at most 8 alternatives per opcode;
- at most 8 resources per alternative;
- at most 1,000,000 cycles for latency and initiation interval;
- resource capacity in the range 1–64;
- issue width in the range 1–64;
- bounded evidence records and text pool, with checked arithmetic before every allocation/index calculation.

If a limit is reached or exceeded, parsing fails closed. No truncation is allowed.

## 5. Evidence contract

Every scheduling fact must have one matching evidence record, with no duplicates or orphans:

- issue width;
- each resource capacity;
- each opcode latency;
- each opcode initiation interval;
- each opcode eligibility declaration (including the exact alternative/group expression).

Eligibility evidence must support the resource mapping itself, not merely a generic statement about the CPU. Evidence preserves source class, measured/published processor identity, document, revision, exact locator, metric definition, units, execution domain and caveats. Independently measured proxy data must identify the actual measured SKU and clearly state applicability limits. A proxy is never described as an exact-SKU measurement.

The host structural validator requires complete evidence for every fact declared by the profile. The O4 handoff/scheduler gate additionally requires every opcode in the fixed Pass 13 subset to have a latency, initiation interval and nonempty eligible alternatives. The current subset is exactly eight 64-bit integer arithmetic/bitwise operations with register operands: ADD, SUB, MUL, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT. Comparisons are excluded because their boolean result requires a multi-instruction lowering bundle that schema 2.2 cannot represent; floating-point and narrower integer operations are also not scheduled. See [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md). An unknown opcode, missing required opcode or incomplete evidence keeps the profile O4-ineligible; `scheduling_complete = true` alone does not authorize O4.

## 6. Deterministic scheduling and reservation

For the current Kaby Lake Pass 13 domain, the shared evidence ledger derives a global backend dispatch ceiling of eight single-µop issues per cycle from physical ports p0–p7. Only p0, p1, p5 and p6 are resources in the current scalar integer subset, each with capacity 1; therefore those four resource lanes, not the global issue-width field, cap same-cycle Pass 13 integer issues at four. This distinction is normative and prevents the global port count from being mistaken for four ALU-port capacity or front-end decode bandwidth.


At each issue cycle, Pass 13 considers ready instructions in the existing deterministic priority order (critical-path length descending, then original instruction order). For each candidate:

1. Enumerate its alternatives in canonical profile order.
2. For each alternative, check that every resource in the group has available capacity for the current cycle and satisfies its initiation-interval reservation.
3. Select the first feasible alternative. Do not partially reserve a group.
4. Reserve all resources in that alternative atomically and consume one issue slot.
5. If no alternative is feasible, leave the instruction ready for a later cycle.

The implementation must not greedily reserve a resource for a candidate until all members of its chosen group are confirmed available. Shared resource occupancy is global across opcodes. Distinct alternatives for the same instruction are not additive capacity.

To avoid profile-order dependence, canonical ordering is lexicographic by stable resource ID, then by the serialized alternative tuple. A deterministic tie-breaker is mandatory. The scheduler must use checked 64-bit cycle arithmetic and reject overflow.

The current conservative policy is to select the first feasible alternative deterministically; global optimal port assignment is not claimed. The parser canonicalizes resources within groups and alternatives by stable resource ID. Any future lookahead/search algorithm requires a separately versioned scheduling policy and reproducibility contract.

## 7. Host, artifact, Optimizer and Verifier boundaries

Implementation is complete only when all layers agree on the same schema and semantics:

1. Host Target Profile parser and structural validator parse schema 2.2, validate all references/bounds, and reject obsolete schema 2.1 scheduling syntax. This layer is implemented.
2. Compatibility validation continues to validate family/CPU pairing independently of scheduling eligibility.
3. Resolved job-bound artifact carries the exact family and CPU descriptor bytes and composition hash; no host C struct is serialized.
4. Optimizer DLL independently reopens and parses the exact family/CPU descriptor bytes using its own invocation path, then validates evidence, resource tables, opcode alternatives and compatibility facts. It must not trust host validation flags alone.
5. Pass 13 consumes the validated schema 2.2 resource model and reserves each selected resource group atomically; only schema 2.2 can enter the Pass 13 scheduler path. The scheduler implementation has been converted and included in the completed static cross-layer source review; runtime integration tests remain pending.
6. Independent OIR Verifier remains responsible for OIR correctness after the pass. Target-profile validation remains a separate responsibility and must not be moved into Codegen.
7. All serializers/parsers use bounded fixed-width records or bounded text views; no raw pointer or compiler-struct layout crosses the DLL boundary.

## 8. Required tests (register only; do not run during the current test hold)

Positive cases:
- one resource / one alternative;
- multiple single-resource alternatives;
- multi-resource conjunctive alternative;
- two opcodes sharing one resource;
- alternative assignment allowing independent parallel issue;
- deterministic output across repeated runs and permuted input record order after canonical normalization;
- exact resolved-artifact round trip and Optimizer-side independent parse.

Negative cases:
- unknown resource reference;
- duplicate resource, alternative, opcode or evidence key;
- empty/trailing alternative and group;
- capacity, count, text-pool and cycle overflow;
- incomplete evidence or orphan evidence;
- obsolete schema 2.1 CPU scheduling profile;
- schema 2.2 record missing eligibility facts;
- group reservation where only a subset of resources is available;
- two opcodes attempting to exceed shared resource capacity;
- incompatible family/CPU pair;
- altered artifact bytes or composition hash.

Tests are added/registered but remain unexecuted until the user's consolidated validation window.

## 9. i5-7300HQ evidence gate

The exact processor identity remains Intel Core i5-7300HQ. The currently referenced uops.info Kaby Lake measurements identify Core i7-7700 as the measured processor. They may only be considered as explicitly caveated microarchitecture-level proxy evidence after the eligibility model is implemented and the evidence scope is reviewed. The shared ledger supports the single-µop backend issue ceiling and individual p0/p1/p5/p6 capacities, but this document does not authorize an O4 profile: six opcode records and their exact eligibility mappings remain incomplete.

## 10. Completion gate

Do not mark Pass 13/O4 complete or enable O4 for the i5-7300HQ until:

- schema 2.2 host and Optimizer parsers are implemented;
- validation and evidence matching are implemented end-to-end;
- resolved artifact preserves the complete schema 2.2 descriptors;
- deterministic shared-resource scheduler uses atomic alternative/group reservations;
- independent Verifier handoff remains intact;
- positive and negative tests are registered;
- [x] one static cross-layer source review is complete;
- concrete CPU issue-width and every declared resource-capacity fact have traceable evidence;
- all eight opcode latency, initiation-interval and exact eligibility facts have traceable evidence;
- the consolidated test window later passes.

