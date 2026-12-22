# O4 prerequisite — Target Profile Handoff to Optimizer

**Document ID:** OC2-OIR-O4-TARGET-001  
**Version:** 1.0.00  
**Status:** Partial implementation. The append-only artifact, bounded codec, host loader and independent Optimizer-side Target Profile parser/validator are implemented. CLI selection now uses the fixed `targets/v2/` registry (`--target <profile_name>`, `--target list`, `--target new`); path-based `--target-profile` is removed. The schema 2.1 scheduling model and parser/validator are now implemented; checked-in architecture profiles still need evidence-backed values and complete opcode maps. Tests are authored but not run.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

O4 is target-aware. The Optimizer must consume explicit, validated target capabilities rather than infer the host CPU, assume a generic ISA, or derive scheduling costs from architecture names. This document defines the handoff required before the first O4 scheduling pass.

## 2. Current architecture audit

The repository currently has two target-description paths:

- `TargetConfig` and `target_parser.c` provide the legacy target syntax used by the current driver/backend path. They identify architecture, bitness, endian, ABI, format and basic register arrays.
- `OccTargetProfile` and `target_profile_parser.c` provide a structured Target Profile v2 model and validator. The profile includes CPU identity, ISA extensions, general/vector/predicate register counts, vector width, execution-unit count, memory and interconnect records. The initial text parser is explicitly bounded to `[target_info]` plus one `[cpu]` section.

Before the handoff implementation, the structured profile was not an Optimizer input; the 16-byte Optimizer Config alone carried request version, optimization level, pass ID and flags. The current host now supplies a separate job-bound Target Profile artifact as input 3 for optimized builds, and the Optimizer DLL independently parses it. The remaining gap is not transport: existing checked-in profiles are still schema 2.0 and do not provide complete scheduling facts.

Target Profile schema 2.1 now adds CPU `issue_width`, a bounded functional-unit table (`fu_<id> = capacity_per_cycle`), and a bounded opcode-cost table (`opcode_<wire_id> = <functional_unit_id>,<latency_cycles>,<initiation_interval_cycles>`). The explicit `scheduling_complete = true` marker is required for schema 2.1. The validator checks positive bounds, duplicate IDs/opcodes and every opcode-cost-to-functional-unit reference. Existing schema 2.0 profiles remain valid for O1–O3 but are not scheduling-ready; no missing latency or capacity is inferred.

## 3. Required handoff contract

Before O4 scheduling:

1. The driver loads one explicit target profile for the compilation job and validates it with `occ_target_profile_validate`.
2. The profile is serialized into a versioned, bounded artifact. The artifact is immutable for the duration of the optimizer pipeline and bound to the compilation job ID.
3. The host passes the target-profile artifact as a distinct Optimizer input. It must not be packed into reserved Optimizer Config flags or inferred from process hardware.
4. O1–O3 remain target-independent and must continue to work without a target scheduling model. O4 requires the target artifact and fails closed when it is absent, unsupported, incomplete or mismatched.
5. The Optimizer validates schema/version, producer, job identity, table counts, enum ranges, duplicate IDs and all resource references before using any target fact.
6. Target profile identity and version are included in deterministic optimization provenance so the same OIR plus same target profile yields the same schedule.

The artifact kind is now append-only `OIR_KIND_TARGET_PROFILE = 13`. Its v2.0 envelope carries the exact bounded Target Profile v2 descriptor text as the required payload; it does not dump a host C struct. The Optimizer accepts it as an optional third input after OIR_MODULE and Optimizer Config, validates producer/job/schema/section/ASCII bounds, and leaves the existing two-input O1–O3 invocation valid. The host resolves profiles only from the fixed `targets/v2/<profile_name>.target2` registry; users do not provide paths. `--target <profile_name>` selects the matching legacy backend descriptor plus v2 profile, `--target list` lists registered v2 profiles, and `--target new` creates paired intentionally invalid editable scaffolds (`targets/v2/<name>.target2` with `schema_major=0`, `schema_minor=1` and zero/false scheduling placeholders, and `targets/<name>.target` with `spec_version=0.0`) that must both be completed before use. The host reads at most 1 MiB, parses and validates the exact bytes, then emits the job-bound artifact. The Optimizer independently opens the envelope and parses/validates its text into its own `OccTargetProfile` instance. The legacy `targets/<profile_name>.target` backend descriptor remains required; unifying the legacy backend target format with Target Profile v2 is a separate migration. Do not overload the 16-byte config payload.

## 4. Minimum scheduling facts

The first scheduling implementation needs explicit fields for:

- Target profile identity and schema version.
- CPU `issue_width` / maximum instructions issued per scheduling cycle.
- Functional-unit classes and bounded per-class capacities (`fu_<id>` records).
- Stable OIR opcode wire-ID mapping (`opcode_<id>` records).
- Operation latency and initiation interval in cycles (not reciprocal throughput with ambiguous units).
- Register-file capacities by class, including ABI-reserved registers where register-pressure scheduling is enabled.
- A completeness marker: unknown operation cost or missing resource mapping means the affected block is not scheduled.

Values must be explicit in the profile. No default latency, throughput, issue width or register count may be guessed from vendor/model/architecture strings.

Target Profile schema 2.1 expresses the CPU scheduling table in the existing `[cpu]` section:

```ini
schema_minor = 1
issue_width = 4
scheduling_complete = true
fu_integer = 2
fu_multiply = 1
fu_vector = 2
opcode_16 = integer,1,1
opcode_18 = multiply,3,1
opcode_22 = integer,1,1
```

Each `fu_<id>` value is a positive issue capacity per cycle. Each `opcode_<wire_id>` value is `functional_unit_id,latency_cycles,initiation_interval_cycles`. The parser rejects zero values, duplicate IDs/opcodes, malformed tuples, unresolved functional-unit references, missing tables and a false/missing completeness marker. Numeric bounds are fixed in the schema implementation: issue width ≤64, each functional-unit capacity ≤64 per cycle, and latency/initiation interval ≤1,000,000 cycles. Omitted `schema_minor` remains schema 2.0 for backward compatibility; O4 scheduling requires explicit schema 2.1. This is a fragment illustrating syntax only, not a complete profile or hardware claim; a usable profile must map every schedulable opcode before setting `scheduling_complete = true`.


## 5. Pass 13 initial scope

**Pass ID 13 — deterministic target-aware basic-block scheduling.**

Initial supported subset:

- One basic block at a time; no cross-block motion.
- Only PURE and non-trapping scalar instructions.
- No LOAD/STORE/CALL/CHECK/TRAP, terminators, volatile/atomic operations or instructions with unknown effects.
- Preserve all SSA producer-before-consumer constraints.
- Preserve original relative order among instructions that may have observable effects (the initial subset excludes them entirely).
- Never move an instruction across a block boundary.
- Use a dependency DAG and deterministic list scheduling with target issue/resource limits.
- Priority order is deterministic: critical-path contribution, resource availability, then original instruction order and instruction ID as final tie-breakers.
- If any instruction lacks complete target cost/resource metadata, leave that block unchanged.
- Rebuild instruction order and all instruction-indexed metadata transactionally; do not change instruction IDs in the initial scheduler unless the existing OIR contract requires it.
- Serialize, reopen and publish only after structural validation; the host independently Verifies every changed output.

The pass must not perform register allocation, spilling, instruction selection, machine-code emission or profile-guided transformation.

## 6. Register-pressure-aware scheduling boundary

Register-pressure-aware scheduling is a separate later pass. It requires verified liveness, register classes/counts, ABI reserved-register facts and a defined virtual-register model. The current OIR type/value model and target descriptor must be audited before this pass is specified. Do not treat a target's physical register count as proof that OIR values map one-to-one to physical registers.

## 7. Implemented handoff increment\n\n- Append artifact kind 13 without changing IDs 1–12.\n- Add `oir_target_profile_artifact.h/.c`: bounded 1 MiB exact-text payload, explicit OIR envelope fields, one required payload section, strict producer/job/schema checks, and rejection of NUL/control/non-ASCII bytes. The codec does not claim to parse or semantically validate Target Profile fields.\n- Extend the stage ABI artifact-kind registry and Optimizer descriptor to accept an optional third target-profile input. The stage validates the envelope and keeps the existing two-input O1–O3 contract.\n- Add `occ_target_profile_parse_text`, sharing the existing parser grammar and validator through a bounded standard C temporary stream; path and in-memory parsing use the same parser implementation.\n- Add `occ_target_profile_artifact_load_file`: bounded 1 MiB read, parse/validate the exact read bytes, then create the job-bound artifact without a second file read.\n- Add CLI `--target-profile <path>` and forward the artifact as Optimizer input 3 when explicitly supplied. O1–O3 continue to work with the original two inputs when the option is absent.\n- Add direct artifact codec and host handoff fixtures with CTest registration. They are authored, not run.
- Add schema 2.1 parser fixtures for valid scheduling tables, missing completeness data, unknown functional-unit references, zero issue width/capacity/latency and TODO placeholders.
- Add an Optimizer DLL fixture that passes a valid Target Profile as input 3 and confirms malformed profile text is rejected after envelope validation; add CLI fixtures for `--target list` and paired `--target new` scaffolds. These CTests are registered but not run.\n\nRemaining handoff work: issue width, functional-unit classes/capacities and opcode latency/throughput schema; corresponding parser/validator rules; negative/integration fixtures proving invalid profile data cannot reach O4 scheduling. The Optimizer parser is linked independently against the Target Profile parser library. Schema 2.1 scheduling facts are represented by `issue_width`, `scheduling_complete`, `fu_<id>` and `opcode_<wire_id>` entries; schema 2.0 profiles remain parseable but are not eligible for Pass 13.\n\n## 8. Required tests

- Missing target profile, wrong job ID, unsupported schema and malformed resource tables reject O4 scheduling.
- Unknown opcode cost/resource mapping causes deterministic no-change.
- Dependency DAG preserves every SSA use-before-definition constraint.
- Issue width and functional-unit capacities are never exceeded.
- Independent pure instructions can be reordered only when target facts justify the choice.
- Equal-cost choices are deterministic across repeated runs and platforms.
- Side-effecting, trapping, terminator and memory instructions remain in original order and are not crossed.
- SOURCE_MAP, CONVERSION_MAP and all OIR_MODULE instruction references remain valid.
- Changed output is accepted by the independent Verifier after the pass.
- O1/O2/O3 behavior remains unchanged when target scheduling metadata is absent.

## 9. Exit criteria

The prerequisite is complete only when the target-profile schema, parser, validator, artifact codec, host handoff, Optimizer input contract and their negative/round-trip tests are implemented and statically reviewed. Pass 13 starts only after those pieces exist. O4 remains unavailable until its complete cumulative pass sequence and independent-Verifier pipeline are integrated.
