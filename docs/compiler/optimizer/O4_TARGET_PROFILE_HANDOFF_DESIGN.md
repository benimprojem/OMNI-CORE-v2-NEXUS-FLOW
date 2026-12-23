# O4 prerequisite — Target Profile Handoff to Optimizer

**Document ID:** OC2-OIR-O4-TARGET-001  
**Version:** 1.6.00  
**Status:** Host schema 2.2 model/parser/validator and Pass 13 resource scheduler are implemented. The Optimizer DLL reparse gate and resolved artifact path are wired. The handoff implementation remains in place; Pass 13 scope was narrowed to the canonical eight-opcode lowering domain. The final cross-layer static source review of the eight-opcode scheduler gate, target-profile evidence fixture and independent handoff is complete; registered tests/build/CI remain unrun under the current test hold.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose and boundaries

O4 is target-aware. The Optimizer consumes explicit platform-family and CPU-implementation descriptors; it must not infer microarchitecture, issue width, execution-port topology, latency or throughput from an ISA name.

Responsibilities remain separated:

- Host selects and validates the platform family and optional CPU implementation profile.
- The Target Profile layer validates profile syntax, structural bounds, resource references and evidence completeness.
- The resolved job-bound artifact carries exact descriptor bytes and a composition fingerprint. It never serializes host C structures.
- The Optimizer DLL reparses both descriptors and independently reruns compatibility and scheduling validation before Pass 13.
- Pass 13 performs only the supported deterministic OIR scheduling transformation.
- The independent OIR Verifier continues to validate OIR correctness after every optimizer pass. Target-profile validation is not moved into Codegen.

## 2. Profile roles and schema boundary

One fixed `targets/` registry contains both family and CPU implementation `.target` descriptors.

- Family profiles describe OS, ABI, package/binary format, entry point, stack/page constraints and the family ISA baseline. The five existing family profiles remain schema 2.0.
- CPU implementation profiles describe a concrete CPU vendor/model, architecture, word/address widths, endianness and register/ISA capabilities. Identity-only schema 2.0 CPU profiles remain available for O1–O3 compatibility checks; O4 requires a complete schema 2.2 scheduling profile.
- Exact-machine physical binding remains a separate profile role and is not part of the initial O4 scheduling path.

The project is pre-release. Schema 2.2 directly replaces the old schema 2.1 single-functional-unit CPU scheduling representation. There is no compatibility parser, translation path or parallel legacy model. Schema 2.1 CPU scheduling profiles are rejected.

## 3. Schema 2.2 CPU descriptor

An O4-eligible CPU implementation profile uses these schema 2.2 sections (identity-only schema 2.0 CPU profiles used by O1–O3 omit all scheduling sections):

- `[target_info]`: `schema_major = 2`, `schema_minor = 2`, profile ID and `profile_kind = "cpu_implementation"`.
- `[cpu]`: CPU identity and architectural capabilities, plus `issue_width` and `scheduling_complete`.
- `[resources]`: one `resource_<id> = <capacity_per_cycle>` declaration per physical execution resource.
- `[scheduling]`: one `opcode_<wire_id> = <latency>,<initiation_interval>,<alternatives>` record per covered OIR opcode.
- `[scheduling_evidence]`: one provenance record for issue width, each resource capacity, every opcode latency, every opcode initiation interval and every opcode eligibility mapping.

Resource declarations must precede the `[scheduling]` section. Alternatives use `|` between choices and `+` between resources that must be reserved atomically. The parser canonicalizes resource IDs within groups and alternatives by stable resource ID. The detailed normative model and bounds are in [O4_RESOURCE_ELIGIBILITY_MODEL.md](O4_RESOURCE_ELIGIBILITY_MODEL.md).

No defaults, implicit wildcard resources, unknown-resource fallback, guessed CPU values or unproven evidence are accepted. `scheduling_complete = true` is only accepted when all required records and evidence are present and valid.

## 4. Family/CPU compatibility

The host validates each descriptor structurally, then validates the selected family/CPU pair independently of O4 scheduling eligibility. Compatibility covers:

- CPU architecture;
- word width and address width;
- endianness;
- family ABI architecture contract;
- ISA base and required extension subset.

The CLI binds the selected profile names to the IDs embedded in the descriptors. A filename/profile-ID mismatch, incompatible pair, missing CPU profile for O4, obsolete CPU schema, incomplete scheduling coverage or invalid evidence fails closed.

Native family selection detects only the running OS/architecture family. It does not guess the CPU microarchitecture. O4 therefore still requires explicit `--cpu <cpu_implementation_profile>`; `--native` does not bypass this requirement.

## 5. Resolved artifact and job binding

Artifact kind remains append-only `OIR_KIND_TARGET_PROFILE = 13`.

- The ordinary Target Profile artifact retains the exact bounded descriptor text in its payload.
- The resolved artifact carries exact family bytes and exact CPU bytes, explicit lengths, a compatibility contract/result and a deterministic composition hash over a version tag, lengths and both byte sequences.
- No raw `OccTargetProfile` or `OccTargetDevice` struct dump crosses the DLL boundary.
- The Optimizer checks producer stage, job ID, artifact schema, resolved envelope, lengths and recomputed composition hash before parsing either descriptor.

The resolved envelope schema version is distinct from the embedded CPU descriptor schema version. The latter must be exactly 2.2 for O4.

## 6. Optimizer-side validation and Pass 13 gate

The Optimizer DLL does not trust host validation flags as a substitute for parsing. It reparses the exact family and CPU byte sequences, validates profile roles, calls family/CPU compatibility validation and independently checks schema 2.2 scheduling coverage and evidence before invoking Pass 13.

Pass 13 currently accepts only eight single-instruction 64-bit integer operations with register operands: ADD, SUB, MUL, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT. Comparisons remain unchanged because boolean materialization is a multi-instruction bundle not representable by schema 2.2; floating-point, narrower and mixed-width operations also remain unchanged. See [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md). Every required opcode must have valid latency, initiation interval and one or more eligible resource alternatives. The scheduler:

1. builds the same-block SSA dependency DAG;
2. computes deterministic critical-path priority, with original instruction order as tie-break;
3. checks alternatives in canonical order;
4. verifies every resource in a selected group has capacity in the current cycle;
5. reserves the complete group atomically and consumes one issue slot;
6. tracks shared resource occupancy across every opcode naming the resource;
7. uses checked cycle arithmetic and leaves ineligible blocks unchanged.

The scheduler is deterministic first-feasible, not a globally optimal port-assignment solver. CPU evidence for an OIR opcode must describe its canonical target lowering, not merely a similarly named x86 instruction; the exact lowering contract and operand domain in [O4 OIR-to-Machine Lowering Contract](O4_OIR_MACHINE_LOWERING_CONTRACT.md) must be followed before importing uops.info measurements. The independent Verifier remains a separate gate after the pass.

## 7. Current implementation record

The following code layers have been converted to schema 2.2:

- `target_profile.h`: bounded execution-resource and opcode-alternative structures replace functional-unit structures.
- `target_profile_parser.c`: schema 2.2 resource, scheduling and evidence sections; schema 2.1 CPU scheduling is rejected.
- `target_profile.c`: resource-reference, alternative/group, count, capacity and evidence validation.
- `target_profile_handoff.c`: O4 requires a schema 2.2 CPU profile and emits the resolved exact-byte artifact.
- `oir_optimizer_stage_module.c`: O4 admission gate requires schema 2.2 after Optimizer-side reparse.
- `oir_optimizer_schedule.c`: deterministic alternative selection and atomic resource-group reservation.
- Parser, Optimizer and scheduler fixtures have been migrated and registered. They have not been executed.

The static cross-layer source review recorded in TASKS.md is complete. Concrete CPU evidence is now populated in two schema 2.2 candidate descriptors with explicit direct/proxy provenance. Consolidated build/tests/CI remain unrun; no validation pass is claimed.

## 8. Concrete CPU evidence gate

The selected processor identity is Intel Core i5-7300HQ. Vendor-published architectural identity and ISA feature facts do not establish execution-port topology, issue width, latency or initiation interval.

The candidate schema 2.2 descriptors now exist for both Intel_Core_i7_7700 and Intel_Core_i5_7300HQ. They contain issue_width=4, p0/p1/p5/p6 capacity=1, all eight canonical opcode costs and 29 evidence records. ADD/IMUL use direct Kaby Lake measurements on the i7-7700; the six simple ALU operations use explicitly caveated Skylake-family measurements and LLVM Skylake Client model cross-checks as Kaby Lake core-design proxies. The i5 descriptor records all shared-core facts as proxies, never as direct i5 measurements. SUB x,x and XOR x,x are excluded as rename-stage zero idioms.

The CPU identity database now maps only boundary-matched i7-7700 and i5-7300HQ brand strings to their exact profile IDs; other Kaby Lake SKUs retain the generic profile and no scheduling availability. Both exact entries deliberately keep scheduling_profile_available=0 until validation passes. The descriptors are candidate artifacts, not yet runtime-validated. O4 remains fail-closed for release use until the registered host parser, Optimizer-side reparse, scheduler, CLI and independent Verifier integration tests pass in the consolidated validation window.

## 9. Completion gate

O4 is not complete until:

- [x] one static cross-layer source review closes the schema/parser/validator/artifact/Optimizer/scheduler/fixture inconsistencies (build/tests/CI remain separate and pending);
- [x] two concrete CPU candidate profiles are populated only from traceable direct/proxy evidence;
- [ ] both candidate descriptors pass the canonical host and Optimizer-side parser/validator tests;
- [ ] exact-SKU native CPU mappings are enabled only after the complete profile validation gate passes;
- positive and negative parser, evidence, artifact, contention, alternative, atomic-group and deterministic-output tests are executed;
- host → Optimizer DLL → independent Verifier integration is validated;
- the exact development branch is reviewed before synchronization with `main`.

Do not mark O4 complete, enable it for an unsupported CPU profile or claim test/build success before these gates close.
