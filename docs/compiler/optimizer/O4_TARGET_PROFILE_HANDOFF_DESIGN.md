# O4 prerequisite — Target Profile Handoff to Optimizer

**Document ID:** OC2-OIR-O4-TARGET-001  
**Version:** 1.0.00  
**Status:** Partial implementation. The append-only artifact, bounded codec, host loader and independent Optimizer-side Target Profile parser/validator are implemented. CLI selection now uses the single fixed `targets/` registry (`--target <profile_name>`, `--target list`, `--target new`); path-based `--target-profile` is removed. The schema 2.1 scheduling model and parser/validator are now implemented; checked-in architecture profiles still need evidence-backed values and complete opcode maps. Tests are authored but not run.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

O4 is target-aware. The Optimizer must consume explicit, validated target capabilities rather than infer the host CPU, assume a generic ISA, or derive scheduling costs from architecture names. This document defines the handoff required before the first O4 scheduling pass.

## 2. Current architecture audit

The repository now has one target-description format. `OccTargetProfile` and `target_profile_parser.c` are the authoritative schema and validator. `target_parser.c` is only a compatibility adapter that maps the validated profile into the current Codegen `TargetConfig` interface; it no longer parses the retired legacy syntax. The current profile text parser supports `[target_info]` plus one `[cpu]` section.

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

The artifact kind is now append-only `OIR_KIND_TARGET_PROFILE = 13`. Its v2.0 envelope carries the exact bounded Target Profile v2 descriptor text as the required payload; it does not dump a host C struct. The Optimizer accepts it as an optional third input after OIR_MODULE and Optimizer Config, validates producer/job/schema/section/ASCII bounds, and leaves the existing two-input O1–O3 invocation valid. The host resolves profiles only from the fixed `targets/<profile_name>.target` registry; users do not provide paths. `--target <profile_name>` selects that single profile, `--target list` lists all `.target` profiles in the registry, and `--target new` creates one intentionally incomplete unified Target Profile scaffold. The same file is used by the Codegen compatibility adapter and by the Optimizer handoff. The host reads at most 1 MiB, parses and validates the exact bytes, then emits the job-bound artifact. The Optimizer independently opens the envelope and parses/validates its text into its own `OccTargetProfile` instance. The legacy `spec_version=1.0` target syntax has been retired. Existing named profiles were migrated in place to the unified schema; the Codegen adapter preserves the current backend interface while the backend itself is modernized later. Do not overload the 16-byte config payload.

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


## 4.1 Existing profile classification and scheduling-data blocker

The five checked-in profiles are **platform/ISA family profiles**, not concrete CPU microarchitecture profiles:

| Profile | Current CPU identity | What it identifies | Scheduling status |
|---|---|---|---|
| `Linux64` | `generic / x86_64-compatible` | Linux + SysV AMD64 + x86-64 ISA family | Not attributable to one CPU |
| `Win64` | `generic / x86_64-compatible` | Windows + Microsoft x64 ABI + x86-64 ISA family | Not attributable to one CPU |
| `BareMetal64` | `generic / x86_64-compatible` | Bare-metal raw x86-64 family | Not attributable to one CPU |
| `macOS_AArch64` | `generic / aarch64-compatible` | macOS + AArch64/ARMv8-A ISA family | Not attributable to one CPU |
| `RV32IMC` | `generic / RV32IMC-compatible` | RISC-V 32-bit base + M + C ISA family | Not attributable to one CPU |

These records describe ABI, object format, OS/runtime and ISA compatibility. They do **not** identify a core implementation. ISA names such as AVX2, AVX-512, NEON or RV32IMC do not determine issue width, execution-port topology, functional-unit throughput or operation latency. Those properties vary among implementations that share the same ISA.

Consequently, no scheduling values may be added to these five family profiles by selecting a plausible representative CPU or by copying values from a different microarchitecture. Doing so would silently turn a portable family target into a machine-specific performance claim. Keep all five at schema 2.0 and leave O4 unavailable until the profile composition model can distinguish platform/ABI selection from a concrete CPU implementation.

### Required profile-model refinement before populating scheduling tables

1. Preserve the five existing profile IDs and their current family semantics for compatibility with O1–O3 and the Codegen adapter.
2. Introduce a separately identified CPU implementation profile, stored directly in the existing `targets/` registry (no versioned or nested registry). It must identify vendor, exact microarchitecture/model, revision/stepping where relevant, ISA baseline/extensions, and the source set used.
3. Define an explicit, validated binding/composition between a platform family profile and a CPU implementation profile. A family profile alone must never satisfy O4's scheduling-target requirement.
4. Add evidence provenance for each scheduling fact or a clearly versioned evidence manifest: source document and revision, section/table/page, operation/measurement definition, units, and any known caveats. Distinguish vendor-published latency/throughput from independently measured values; do not mix them without labeling.
5. Specify how opcode costs map to the exact OIR opcode wire registry and to execution-resource classes. An opcode without a source-backed mapping remains unschedulable; do not use a guessed catch-all class.
6. Only then create schema 2.1 CPU implementation profiles with `issue_width`, functional-unit capacities and complete opcode latency/initiation-interval mappings. Set `scheduling_complete = true` only after every opcode in the declared Pass 13 scheduling subset is accounted for.

The current parser accepts only one `[cpu]` section and rejects `profile_kind = "exact_machine"`; therefore the next implementation increment must first design and implement the family-to-CPU-profile binding and provenance contract. Do not work around this by adding a second unvalidated text file or by pretending an architecture-family profile is an exact CPU. The profile registry remains the single `targets/` directory and each file remains a `.target` file.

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

## 7. Implemented handoff increment

- Append artifact kind 13 without changing IDs 1–12.
- Add `oir_target_profile_artifact.h/.c`: bounded 1 MiB exact-text payload, explicit OIR envelope fields, one required payload section, strict producer/job/schema checks. The codec does not claim to parse or semantically validate Target Profile fields.
- Extend the stage ABI artifact-kind registry and Optimizer descriptor to accept an optional third Target Profile input. The stage validates the envelope and keeps the existing two-input O1–O3 contract.
- Add `occ_target_profile_parse_text`, sharing the existing parser grammar and validator through a bounded standard C temporary stream; path and in-memory parsing use the same parser implementation.
- Add `occ_target_profile_artifact_load_file`: bounded 1 MiB read, parse/validate the exact read bytes, then create the job-bound artifact without a second file read.
- Use one fixed `targets/` registry and one `.target` extension for every target profile. `--target <profile_name>`, `--target list` and `--target new` all operate on that registry; no user-supplied profile path or versioned subdirectory is used.
- Migrate Linux64, Win64, macOS_AArch64, BareMetal64 and RV32IMC in place from the retired `spec_version=1.0` syntax to unified Target Profile schema 2.0. Remove the duplicate profile files from the former versioned subdirectory.
- Replace the old parser with a compatibility adapter: Codegen receives a `TargetConfig` mapped from the validated unified profile. The legacy text grammar is no longer accepted.
- Add schema 2.1 parser fixtures for valid scheduling tables, missing completeness data, unknown functional-unit references, zero issue width/capacity/latency and TODO placeholders.
- Add an Optimizer DLL fixture that passes a valid Target Profile as input 3 and confirms malformed profile text is rejected after envelope validation; add CLI fixtures for `--target list` and single-file `--target new`. These CTests are registered but not run.

Remaining handoff work: implement the platform-family-to-CPU-implementation profile binding and scheduling-evidence provenance contract described in §4.1, then add source-backed scheduling tables and complete opcode maps for concrete CPU implementations. The Optimizer parser is linked independently against the Target Profile parser library. Schema 2.1 scheduling facts are represented by `issue_width`, `scheduling_complete`, `fu_<id>` and `opcode_<wire_id>` entries; the five current family profiles remain schema 2.0 and are intentionally not eligible for Pass 13.

## 8. Required tests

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
