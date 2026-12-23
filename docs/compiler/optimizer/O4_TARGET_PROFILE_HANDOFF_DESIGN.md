# O4 prerequisite — Target Profile Handoff to Optimizer

**Document ID:** OC2-OIR-O4-TARGET-001  
**Version:** 1.3.00  
**Status:** O4 code path is implemented but remains fail-closed for production use until a concrete source-backed CPU profile and consolidated test evidence exist. The host parses bounded schema 2.1 per-fact evidence, validates family/CPU compatibility, composes an immutable resolved profile artifact, and exposes --o4 with native host-family selection or explicit --target, plus an explicit --cpu selection. Artifact schema 2.1 carries exact family/CPU descriptor bytes and a deterministic FNV-1a 64-bit composition fingerprint; the Optimizer recomputes it and independently reparses/revalidates both profiles. Pass 13 deterministic basic-block scheduling is implemented for the bounded pure-scalar subset, with SSA dependency ordering, issue-width/FU/latency/II constraints and SOURCE_MAP/CONVERSION_MAP remapping. Direct parser, artifact and scheduler fixtures plus an end-to-end host O4 CLI pipeline fixture are registered but not run; the CLI fixture uses an explicitly synthetic CPU profile and verifies Pass 1–13 plus the independent Verifier after every pass. No concrete CPU performance data has been guessed.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

O4 is target-aware. The Optimizer must consume explicit, validated target capabilities rather than infer CPU microarchitecture, assume a generic ISA, or derive scheduling costs from architecture names. Native family selection uses runtime OS/machine architecture only. This document defines the handoff required before the first O4 scheduling pass.

## 2. Current architecture audit

The repository now has one target-description format. `OccTargetProfile` and `target_profile_parser.c` are the authoritative schema and validator. `target_parser.c` is only a compatibility adapter that maps the validated profile into the current Codegen `TargetConfig` interface; it no longer parses the retired legacy syntax. The current profile text parser supports `[target_info]`, `[cpu]` and, for CPU schema 2.1 only, `[scheduling_evidence]`.

Before the handoff implementation, the structured profile was not an Optimizer input; the 16-byte Optimizer Config alone carried request version, optimization level, pass ID and flags. The current host now supplies a separate job-bound Target Profile artifact as input 3 for optimized builds, and the Optimizer DLL independently parses it. The remaining gap is not transport: existing checked-in profiles are still schema 2.0 and do not provide complete scheduling facts.

Target Profile schema 2.1 now adds CPU `issue_width`, a bounded functional-unit table (`fu_<id> = capacity_per_cycle`), and a bounded opcode-cost table (`opcode_<wire_id> = <functional_unit_id>,<latency_cycles>,<initiation_interval_cycles>`). The explicit `scheduling_complete = true` marker is required for schema 2.1. The validator checks positive bounds, duplicate IDs/opcodes and every opcode-cost-to-functional-unit reference. Existing schema 2.0 profiles remain valid for O1–O3 but are not scheduling-ready; no missing latency or capacity is inferred.

## 3. Required handoff contract

Before O4 scheduling:

1. The driver loads one target-family profile for the compilation job and validates it with `occ_target_profile_validate`. If `--target` is omitted, or `--native`/`-native` is selected, the family is resolved from the running system's OS and machine architecture; an explicit `--target` selects a cross-target family and cannot be combined with native selection.
2. The profile is serialized into a versioned, bounded artifact. The artifact is immutable for the duration of the optimizer pipeline and bound to the compilation job ID.
3. The host passes the target-profile artifact as a distinct Optimizer input. It must not be packed into reserved Optimizer Config flags or inferred from process hardware.
4. O1–O3 remain target-independent and must continue to work without a target scheduling model. O4 requires the target artifact and fails closed when it is absent, unsupported, incomplete or mismatched.
5. The Optimizer validates schema/version, producer, job identity, table counts, enum ranges, duplicate IDs and all resource references before using any target fact.
6. Target profile identity and version are included in deterministic optimization provenance so the same OIR plus same target profile yields the same schedule.

The artifact kind is append-only `OIR_KIND_TARGET_PROFILE = 13`. Payload schema 2.0 carries one exact bounded Target Profile descriptor; resolved payload schema 2.1 carries both exact family and CPU descriptors with explicit lengths and a deterministic composition fingerprint. Neither form dumps a host C struct. The Optimizer accepts it as an optional third input after OIR_MODULE and Optimizer Config, validates producer/job/schema/section/ASCII bounds, and leaves the existing two-input O1–O3 invocation valid. The host resolves profiles only from the fixed `targets/<profile_name>.target` registry; users do not provide paths. `--target <profile_name>` selects that single profile, `--target list` lists all `.target` profiles in the registry, and `--target new` creates one intentionally incomplete unified Target Profile scaffold. The same file is used by the Codegen compatibility adapter and by the Optimizer handoff. The host reads at most 1 MiB, parses and validates the exact bytes, then emits the job-bound artifact. The Optimizer independently opens the envelope and parses/validates its text into its own `OccTargetProfile` instance. The legacy `spec_version=1.0` target syntax has been retired. Existing named profiles were migrated in place to the unified schema; the Codegen adapter preserves the current backend interface while the backend itself is modernized later. Do not overload the 16-byte config payload.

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

Consequently, no scheduling values may be added to these five family profiles by selecting a plausible representative CPU or by copying values from a different microarchitecture. Doing so would silently turn a portable family target into a machine-specific performance claim. Keep all five at schema 2.0. The resolved family/CPU composition now distinguishes platform/ABI selection from a concrete CPU implementation; O4 fails closed until an evidence-complete concrete CPU profile is supplied.

### Required profile-model refinement before populating scheduling tables

1. Preserve the five existing profile IDs and their current family semantics for compatibility with O1–O3 and the Codegen adapter.
2. Introduce a separately identified CPU implementation profile, stored directly in the existing `targets/` registry (no versioned or nested registry). It must identify vendor, exact microarchitecture/model, revision/stepping where relevant, ISA baseline/extensions, and the source set used.
3. Define an explicit, validated binding/composition between a platform family profile and a CPU implementation profile. A family profile alone must never satisfy O4's scheduling-target requirement.
4. Add evidence provenance for each scheduling fact or a clearly versioned evidence manifest: source document and revision, section/table/page, operation/measurement definition, units, and any known caveats. Distinguish vendor-published latency/throughput from independently measured values; do not mix them without labeling.
5. Specify how opcode costs map to the exact OIR opcode wire registry and to execution-resource classes. An opcode without a source-backed mapping remains unschedulable; do not use a guessed catch-all class.
6. Only then create schema 2.1 CPU implementation profiles with `issue_width`, functional-unit capacities and complete opcode latency/initiation-interval mappings. Set `scheduling_complete = true` only after every opcode in the declared Pass 13 scheduling subset is accounted for.

The parser accepts one `[cpu]` section and reserves `profile_kind = "exact_machine"` for a future physically bound machine descriptor. Family-to-CPU profile binding and per-fact evidence provenance are implemented for the initial Pass 13 subset. The remaining work is source-backed population of a concrete CPU profile and consolidated validation; do not substitute family-level guesses or detached sidecars. The profile registry remains the single `targets/` directory and each file remains a `.target` file.

## 4.2 Family-to-CPU composition contract

The binding is a **per-compilation selection**, not a permanent mutation of a platform profile. The same Linux64 family may be paired with different x86-64 CPU implementations without changing its OS/ABI identity.

### Profile roles

| Role | Profile kind | Required identity | Scheduling authority |
|---|---|---|---|
| Platform/ISA family | family | OS, runtime, binary format, ABI, architecture and ISA compatibility | None; never sufficient for O4 |
| CPU implementation | cpu_implementation | Vendor, concrete core/microarchitecture model, revision/stepping when relevant, architecture and ISA baseline/extensions | Owns issue width, functional-unit capacities, opcode costs and their evidence |

exact_machine remains reserved for a future physically bound machine description. A CPU implementation profile is not a serial-numbered physical machine and must not be represented by that kind.

Both profile roles use the existing root targets/ directory and the existing .target extension. Profile IDs are globally unique across both roles. The five current family IDs and files remain unchanged.

### CLI selection and compatibility

The explicit cross-target form and native-family form are:

```sh
occ --target Linux64 --cpu <cpu_implementation_profile> --o4 source.nxf
occ --native --cpu <cpu_implementation_profile> --o4 source.nxf
occ --cpu <cpu_implementation_profile> --o4 source.nxf  # native family is the default
```

--cpu is optional for O1–O3 and mandatory for O4. It accepts a profile ID, never a filesystem path. The family profile continues to select Codegen's platform/ABI adapter; the CPU profile is used only as the hardware scheduling authority. A family-only request must fail closed for O4.

The host resolves both profiles by registry ID, requires each embedded `profile_id` to equal the selected CLI ID, validates the two profiles independently, then checks compatibility before composition:

1. CPU architecture must match the family's architecture contract.
2. CPU word size and endianness must be compatible with the platform ABI.
3. The CPU ISA baseline must satisfy the family's required ISA baseline.
4. CPU extensions may refine the implementation but cannot weaken the family contract.
5. Unsupported or ambiguous compatibility is a hard error. Native mode resolves only the running host OS/architecture family; it does not detect/guess CPU microarchitecture or provide an implicit CPU scheduling profile.

### Resolved job profile

The Optimizer must receive one immutable, job-bound **resolved target profile** containing both identities and the exact composed facts. The host must not pass only the CPU file and lose platform identity, nor overwrite the checked-in family file with machine-specific fields.

The resolved profile carries:

- family profile ID and schema version;
- CPU implementation profile ID and schema version;
- the compatibility decision and the exact architecture/ABI/ISA facts used;
- the scheduling tables copied from the CPU implementation profile;
- a deterministic composition version/hash over both input profiles and the compatibility rules.

This is a separately versioned resolved-profile payload contract. OIR artifact kind 13 remains append-only: schema 2.0 retains its original single-descriptor meaning, while resolved family/CPU composition uses payload schema 2.1. O1–O3 retain their current optional third-input behavior and continue to accept a family-only profile. O4 requires the resolved-profile form and rejects a family-only artifact.

The Codegen compatibility adapter continues to consume the original family profile, not the resolved scheduling profile. This prevents CPU microarchitecture data from accidentally changing OS, ABI, binary-format or backend selection.

### Evidence records

Evidence is embedded in the CPU implementation .target file; no detached, unvalidated sidecar is permitted. Every scheduling fact has its own evidence reference. At minimum each reference records:

- source document title/identifier and revision/date;
- section plus table/figure/page locator;
- the exact metric definition (e.g. latency versus reciprocal throughput/initiation interval);
- units and applicable execution domain/core type;
- evidence class: vendor_published or independently_measured;
- caveats, conditions and known applicability limits.

Issue width, each functional-unit capacity, each opcode latency and each opcode initiation interval are separate facts. If latency and initiation interval come from different sources, they require separate evidence references. A profile cannot set scheduling_complete = true while any required fact lacks provenance or its value is outside the evidence's stated applicability.

### Implementation order

1. [x] Extend the host Target Profile model/parser/validator with the cpu_implementation role while preserving family-profile schema 2.0 parsing.
2. [x] Reuse the bounded Target Profile loader for CPU profiles and add explicit family/CPU compatibility validation.
3. [x] Implement deterministic resolved-profile composition and the versioned OIR artifact payload with a recomputed content fingerprint.
4. [x] Add --cpu selection; keep Codegen bound to the family profile.
5. [x] Register positive/negative parser, artifact and Optimizer-stage fixtures for profile roles, compatibility, evidence, missing/duplicate facts, placeholder provenance, tampered evidence with a recomputed envelope fingerprint, and resolved Pass 13 handoff. Tests are not run.
[x] Register an end-to-end O4 CLI fixture using a test-only synthetic CPU profile; verify Pass 1–13 and independent Verifier acceptance after every pass, with Codegen intentionally stopped. Test is not run.
6. [ ] Select at least one concrete CPU model and populate every Pass 13 scheduling fact from official vendor documents or clearly labeled independent measurements.
7. [ ] Run the complete parser/artifact/scheduler/Optimizer-DLL/independent-Verifier test matrix in the consolidated validation window.

No CPU model or scheduling number is selected by this design. Existing family profiles remain schema 2.0. The --o4 CLI path is enabled but fails closed until a source-backed CPU schema 2.1 profile is supplied.

### 4.3 CPU implementation role — first parser/model increment

The host model now distinguishes the `cpu_implementation` role from both `family` and the reserved `exact_machine` role. A CPU implementation descriptor remains a `.target` file in the same root `targets/` registry and uses the existing bounded `[target_info]` + `[cpu]` grammar.

A minimal identity-only descriptor has this shape:

```ini
[target_info]
schema_major = 2
schema_minor = 0
profile_id = "VendorCoreModel"
profile_kind = "cpu_implementation"

[cpu]
id = "cpu0"
kind = "cpu"
vendor = "Vendor"
model = "ConcreteCoreModel"
architecture = "x86_64"
isa_profile = "x86-64"
word_size_bits = 64
address_size_bits = 64
endian = "little"
general_register_count = 16
atomic_widths = 8,16,32,64
fp_formats = fp32,fp64
features = atomics,hardware_float
isa_extensions = sse,sse2
```

This is a grammar example, not a real CPU profile or a claim about any vendor's hardware. For this role, platform-only fields (`os`, `runtime`, `package_format`, `abi`, `binary_format`, `entry_point`, `page_size_bytes`, and stack alignment) are not required and must not be mixed into the descriptor. Vendor and concrete model identity are mandatory. The existing CPU architecture/ISA/width/endian/register capability checks still apply.

Schema 2.0 remains available for identity-only CPU implementation profiles used by O1–O3 compatibility selection. Such a profile is not O4 eligible. Schema 2.1 is now accepted only for CPU implementation profiles with complete scheduling facts and one independently validated evidence record for every required fact. The host parser rejects placeholder provenance (`-`, `TODO`, `unknown`) in document, revision, locator, metric, units or execution-domain fields; caveats may explicitly use `-` when none apply. Family profiles remain schema 2.0, and no scheduling values or evidence are synthesized.

The host regression covers identity-only CPU profiles, missing vendor identity, complete schema 2.1 evidence, missing/duplicate evidence, unknown source classes, placeholder provenance and numeric/resource bounds. The Optimizer-stage regression additionally bypasses the host handoff and verifies that the independent Optimizer parser rejects invalid evidence even when the resolved artifact fingerprint is recomputed correctly. Fixtures are registered but not run.

#### Per-fact scheduling evidence contract

CPU implementation scheduling facts are not accepted as a single profile-wide assertion. Each independently sourced fact carries its own provenance record. The required fact cardinality is:

- one evidence record for `issue_width`;
- one evidence record for every `fu_<id>` functional-unit capacity;
- two separate evidence records for every `opcode_<id>`: `latency_cycles` and `initiation_interval_cycles`.

Each record contains all of the following fields: source class (`vendor_published` or `independently_measured`), document/publication name, document revision or date, exact locator (page/table/figure/section/URL fragment), metric definition, units, core/execution domain, and caveats. A source citation without the metric definition or execution domain is insufficient. Latency and initiation interval must never share one evidence record because they describe different measurements.

Evidence belongs in the same CPU `.target` descriptor as the fact it supports; detached sidecars are not authoritative. The parser must reject missing, duplicate, malformed, truncated, unknown-source-class and unbound evidence records. A scheduling fact is O4-eligible only when its value and its own evidence both validate. `scheduling_complete=true` is a summary assertion, not a substitute for per-fact provenance.

The host Target Profile model, bounded text parser, structural validator, Optimizer-side independent parser, and OIR artifact codec preserve the exact evidence-bearing descriptor bytes through the resolved artifact. The Optimizer independently recomputes the composition fingerprint and reparses the evidence. Required provenance fields reject placeholders; this validates structure and traceability metadata, not the truth of an external publication. No real CPU model or scheduling number is introduced by this design step.
#### Family/CPU compatibility validator

The host API `occ_target_profile_validate_compatibility(family, cpu, ...)` validates both descriptors before comparing them. The initial supported contract is deliberately conservative:

- Both profiles must have the correct, distinct roles and exactly one CPU record.
- Architecture, word size, address size and endianness must match exactly.
- The family ABI must be in the initial explicit allowlist: `sysv_amd64`, `ms_x64`, `aapcs64`, `ilp32` or `baremetal`. Each hosted ABI maps to its required architecture/width/endian contract; `baremetal` relies on the exact family-vs-CPU hardware match.
- The CPU implementation ISA base must match the family's canonical base. For the current descriptor grammar, the family base is the portion before `+`; the initial `rv32imc` family form decomposes to `rv32i`.
- Every extension required by the family profile must exist in the CPU implementation profile. Extra CPU extensions are allowed and do not weaken the family requirement.
- Unknown ABI forms, role confusion, missing required extensions or any mismatch fail closed. There is no implicit CPU microarchitecture detection or scheduling fallback. Native family resolution identifies only the running host OS/architecture family.

The host now composes the validated family and CPU descriptors into a job-bound resolved artifact; the Optimizer independently reopens both descriptors and reruns this compatibility gate. This proves profile compatibility and evidence structure, not the truth of the cited hardware measurements; concrete source-backed CPU profiles remain a separate release gate.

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
- Rebuild instruction order transactionally through the OIR rewrite API; densely remap instruction IDs and all internal references, then remap SOURCE_MAP and CONVERSION_MAP in the Optimizer DLL.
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

Remaining O4 release gate: add at least one concrete, vendor/source-backed CPU implementation profile with complete per-fact evidence for the Pass 13 opcode subset, then run the consolidated parser/artifact/scheduler/Optimizer-DLL/independent-Verifier test matrix. The five current family profiles remain schema 2.0 and are intentionally not eligible for Pass 13.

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

The code prerequisite is implemented: target schema, evidence parser/validator, resolved artifact codec, host CPU-profile handoff, Optimizer-side independent parsing, Pass 13 dispatch and cumulative Pass 1→13 independent-Verifier pipeline are present. O4 remains data/test gated until a concrete source-backed CPU profile is added and the registered fixtures pass in the consolidated validation window.


## 4.4 Normative per-fact evidence text grammar

Schema 2.1 CPU implementation profiles use a third section, `[scheduling_evidence]`. The scheduling values remain in `[cpu]`; provenance is attached by exact fact key and is never inferred from a neighbouring record.

Each evidence value is one quoted, pipe-delimited string with exactly eight non-empty fields, in this order:

```ini
[scheduling_evidence]
issue_width = "vendor_published|Architecture Manual|rev-4|CPU chapter/table 2|maximum instructions dispatched per cycle|instructions/cycle|integer dispatch domain|applies to one core"
fu_integer = "vendor_published|Architecture Manual|rev-4|CPU chapter/table 3|integer execution capacity per cycle|operations/cycle|integer execution domain|-"
opcode_16_latency = "vendor_published|Optimization Guide|rev-2|Instruction table row ADD|result latency from operand availability to result availability|cycles|integer pipeline|dependent on operand form"
opcode_16_initiation_interval = "vendor_published|Optimization Guide|rev-2|Instruction table row ADD|minimum issue interval for independent ADD operations|cycles|integer pipeline|dependent on operand form"
```

The eight fields are: source class (`vendor_published` or `independently_measured`), document title/identifier, document revision or publication date, exact locator (section/table/page/row or measurement dataset identifier), metric definition, units, core/execution domain, and caveats. A literal `-` means no caveat; it is not accepted for any other field. Pipe characters and line breaks are not allowed inside a field. The entire value is bounded by the existing 512-byte line limit; each parsed field is copied into a separately bounded C field and rejected if truncated.

Evidence keys are exact and case-sensitive:
- `issue_width`: exactly one record for the CPU issue-width fact.
- `fu_<id>`: exactly one record for each declared functional-unit capacity, and no record for an undeclared unit.
- `opcode_<wire_id>_latency`: exactly one record for each opcode latency.
- `opcode_<wire_id>_initiation_interval`: exactly one record for each opcode initiation interval.

No aggregate opcode evidence is accepted: latency and initiation interval are independent facts and require independent records, even when they cite the same document row. Duplicate keys, missing records, unknown facts, undeclared references, extra fields, empty fields, unknown source classes, malformed wire IDs, and overlong values are hard errors. The parser must reject a schema 2.1 CPU profile unless evidence cardinality is exactly `1 + functional_unit_count + (2 * opcode_cost_count)`. The validator repeats the cardinality and reference checks against the normalized model; parser acceptance alone is not scheduling authorization.

The evidence section is forbidden on family profiles. Family profiles remain schema 2.0 and contain no microarchitecture scheduling facts. A CPU implementation profile may remain schema 2.0 for identity/compatibility selection, but it is not O4 eligible. Schema 2.1 is accepted only for CPU implementation profiles with complete scheduling facts and complete per-fact evidence. The Optimizer-side parser must enforce the same grammar and validation rules independently before the resolved profile can be used.

### Bounded C representation

The host model stores evidence in a profile-level bounded table, not in every device slot. Each record contains a fact kind, a stable fact key, a source-class enum, and offsets into one bounded profile-owned string pool for the seven textual provenance fields. This avoids multiplying large fixed evidence arrays by `OCC_TARGET_MAX_DEVICES`. All offsets and NUL terminators are validated before dereference; pool growth uses checked addition and fails before writing past its fixed capacity. No pointers into parser scratch buffers are retained. The normalized representation is deterministic and can be copied/serialized without heap ownership or destructor ambiguity.


## 4.5 Resolved family/CPU artifact and job binding

The host profile-pair loader reads the selected family and CPU .target files once, requires their embedded IDs to match the selected registry names, parses and validates both exact byte sequences, checks role and compatibility, and emits artifact kind 13 with payload schema 2.1. CPU selection is optional for O1–O3 (identity/compatibility validation is sufficient) and mandatory for O4 (CPU schema 2.1 plus complete Pass 13 opcode/evidence coverage). The payload is a bounded ASCII envelope containing a version marker, decimal family and CPU byte lengths, compatibility rule version 1, the explicit validated compatibility dimensions (architecture, word width, address width, endianness, ABI, ISA base and required ISA extensions), a compatible result marker, a 16-digit lowercase composition fingerprint, then the exact family descriptor bytes followed immediately by the exact CPU descriptor bytes. The declared lengths are authoritative; no delimiter is interpreted inside either descriptor.

The Optimizer checks envelope bounds and the compatibility contract version/result, verifies the composition fingerprint, independently parses both descriptors, requires family/CPU roles and CPU schema 2.1, and reruns the compatibility validator against the recorded dimensions. The fingerprint covers a version tag, both lengths and exact profile bytes. It is a deterministic FNV-1a 64-bit content identity, not a cryptographic authentication primitive; OIR artifact integrity and job/producer binding remain separate checks.

The resolved artifact is a job-scoped immutable snapshot. Subsequent file changes cannot alter the profile facts used by that compilation. Codegen continues to receive the family profile only; CPU microarchitecture facts are consumed by Pass 13 and are not mapped into platform/ABI Codegen settings.

## 4.6 Pass 13 implementation boundary

**Concrete processor evidence gate:** The first requested exact SKU, Intel Core i5-7300HQ, is tracked in [O4_I5_7300HQ_PROFILE_EVIDENCE.md](O4_I5_7300HQ_PROFILE_EVIDENCE.md). The available uops.info Kaby Lake measurements are from a Core i7-7700 and must not be represented as exact i5-7300HQ measurements. More importantly, the current one-`functional_unit_id`-per-opcode model cannot express overlapping execution-port eligibility and shared contention. A versioned resource-eligibility model is required before a Kaby Lake profile can authorize Pass 13. Do not enable O4 with guessed or flattened port capacities.

Pass 13 is implemented as a deterministic per-basic-block list scheduler. A CPU profile marked scheduling_complete must provide costs and separate evidence for the complete initial runtime scalar opcode set: ADD (16), SUB (17), MUL (18), NEG (21), BIT_AND (22), BIT_OR (23), BIT_XOR (24), BIT_NOT (25), CMP_EQ (32), CMP_NE (33), CMP_LT (34), CMP_LE (35), CMP_GT (36) and CMP_GE (37). Compile-time constants CONST_INT (1), CONST_FLOAT (2) and CONST_BOOL (3) are treated as zero-resource values and are placed before scheduled runtime operations; they do not require execution-unit cost records. It considers blocks with at most 256 non-terminator instructions where every instruction is a known, fixed-arity, PURE, non-trapping scalar operation and every opcode has a validated cost/resource mapping. It builds same-block SSA dependency edges, computes a deterministic critical-path priority, and schedules under issue-width, functional-unit capacity and per-execution-lane initiation-interval limits. Lane reservations are shared by every opcode mapped to the same functional-unit class: issuing one opcode holds that physical scheduling lane for the opcode's own initiation interval, so a different opcode cannot incorrectly reuse it early. Original instruction order and instruction ID are final tie-breakers. Blocks outside this subset are left unchanged.

The pass does not move instructions across blocks, schedule memory/call/check/trap/terminator operations, allocate registers, spill, select machine instructions or emit code. It rewrites OIR instruction order transactionally, remaps internal OIR instruction references, and the Optimizer DLL remaps SOURCE_MAP and CONVERSION_MAP. The host still invokes the independent Verifier after Pass 13. Register-pressure-aware scheduling remains a separate later pass. The current initiation-interval field is an integer number of cycles per execution lane. Functional-unit capacity represents parallel lanes, so up to that many same-opcode starts may issue in one cycle when the issue width allows it. Sub-cycle initiation intervals on a single lane are not represented and remain conservatively serialized until a versioned fractional-interval representation is designed.
