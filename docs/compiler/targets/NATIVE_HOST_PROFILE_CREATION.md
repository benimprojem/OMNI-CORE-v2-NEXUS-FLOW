# Native Host Profile Creation and Validation

**Document ID:** OC2-NATIVE-PROFILE-001  
**Version:** 1.0.00  
**Status:** Automatic baseline profile generation and CLI integration implemented; expanded per-core detection and field-level provenance pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

When runtime CPU detection cannot identify every host property, OCC should offer an interactive profile-creation path and persist the resulting host description as `targets/native.target`.

The profile represents the current host target and its declared CPU capabilities. It is not a CPU microarchitecture performance database entry and is not an O4 scheduling profile.

## 2. Keep three kinds of facts separate

1. **Host target facts:** operating system, architecture, ABI, binary format, runtime and baseline target properties.
2. **CPU capability facts:** vendor/model identity, topology/cache information and ISA extensions visible to the process. Each fact records whether it came from runtime detection or a user assertion.
3. **O4 scheduling facts:** issue width, execution-resource capacities, per-opcode latency/initiation interval and evidence provenance. These remain in a separate CPU-implementation `.target` profile using schema 2.2.

A user-created `native.target` must never manufacture O4 scheduling facts or make an incomplete scheduling profile eligible. O4 continues to require the existing evidence-complete CPU schema 2.2 profile and independent host/Optimizer validation.

## 3. Creation flow

When native host selection is requested:

1. Resolve the host OS and architecture using the existing platform backend.
2. Run CPU detection and retain the distinction between complete, partial and failed detection.
3. Load `targets/native.target` if it exists.
4. Validate its schema, required fields, host OS/architecture and CPU identity fingerprint against the current host.
5. If the file is missing, stale, malformed or has required unknown fields, offer an interactive creation/update wizard when standard input is a terminal.
6. The wizard pre-fills every positively detected value and asks only for missing or user-confirmable values. It must display the source and confidence of each field; it must not silently invent values.
7. Validate the completed profile with the same target-profile parser used by normal target profiles, then save it atomically. Never overwrite a valid existing profile without an explicit user choice.
8. On non-interactive input, fail with a stable diagnostic and explain how to invoke the profile-creation command; do not block waiting for input.

The wizard should support review, edit, save and cancel. Cancelling leaves the previous file untouched.

## 4. Capability safety and provenance

- Runtime-detected features are recorded as detected facts, not inferred from a marketing CPU name or identity-database match.
- User-entered features are explicitly marked as user assertions, with the assertion scope and optional evidence/source note.
- A feature observed only on the calling logical processor must not be represented as a process-wide guarantee on a heterogeneous or migratable system. Until per-core enumeration and safe feature intersection are implemented, the profile must preserve that limitation.
- Unknown or unconfirmed features remain disabled. The wizard must never preselect an unknown feature as supported.
- A manually asserted feature may be used only under the documented explicit user-trust policy; it must not be described as runtime-verified.
- The profile records a host identity fingerprint (OS/architecture plus available CPU vendor/family/model/stepping identifiers). If the fingerprint changes, OCC treats the file as stale and requests review instead of silently applying it to another machine.

## 5. Relationship with CLI selection

- No target selector and `--native` both select the native host path.
- The native path prefers the validated `targets/native.target` profile.
- `--target <name>` remains an explicit cross-target/family selection and does not silently consume `native.target`.
- `--native` remains independent of optimization. It does not enable O1–O4.
- A native target profile may be used for O1–O3 only after ordinary target compatibility validation.
- Native O4 additionally requires a separate evidence-complete schema 2.2 CPU implementation profile. If automatic identity resolution cannot find one, OCC remains fail-closed; the interactive native target wizard is not a substitute.

## 6. Required CLI experience

The implementation should provide:
- Automatic prompt on an interactive native invocation when the profile is absent or needs repair.
- An explicit profile-management command (proposed: `occ --native-profile`) to create, inspect or refresh the file without compiling a source file.
- Stable diagnostics for non-interactive runs, stale profiles, invalid fields, unsupported host combinations and save failures.
- A concise summary before saving, including detected values, user assertions and unknown values.

Exact option spelling may be finalized during CLI integration, but the persisted path remains `targets/native.target`.

## 7. Atomic persistence and validation

- Write to a temporary file in the same directory, flush and close it, then atomically replace the destination.
- Reject duplicate keys, out-of-range values, unsupported enum names, malformed extension lists and incompatible OS/architecture/ABI combinations.
- Preserve deterministic field ordering and a schema version.
- Never save a profile as validated if required fields remain unknown.
- A valid profile is host-specific and must not be treated as a portable cross-target profile.

## 8. Automatic implementation baseline

The first C implementation uses the existing host-family .target file as its ABI/OS template, then writes a validated host-specific copy to targets/native.target. It fills the profile identity, detected vendor/model when available, core count, architecture baseline ISA, vector-register shape and conservative baseline feature list. The source template itself is never modified.

The generated file carries comments recording the host-family template, CPU detection status, identity availability, core-count source, and the conservative feature scope. Its fingerprint includes host-family identity, available CPU identity/features and the complete source-template contents. A changed host identity or changed template makes the profile stale.

Normal implicit-native selection and explicit --native create the file automatically when absent and then use it as the target profile. occ --native-profile performs the same create/validate/update operation without compiling a source file. A current valid profile is reused. A stale or malformed profile is replaced only after interactive confirmation; non-interactive invocations fail clearly instead of waiting for input.

Because the current CPU detector samples only the calling logical processor, the generated profile deliberately enables only the architecture baseline (x86-64 SSE2 or AArch64 NEON). Optional features such as AVX2/AVX-512 are not enabled until process-wide per-core feature intersection is implemented. If CPU identity is unavailable but the host family is known, OCC still creates a safe baseline profile rather than asking for details that are not required for a valid baseline build.

## 9. Remaining implementation and test checklist

- [ ] Define exact native profile fields and provenance representation compatible with the current target schema.
- [x] Add native-profile validation, stale fingerprint, source-template fingerprint and atomic save in C.
- [x] Add --native-profile management command; normal native target selection creates the profile automatically. Stale/invalid profiles require interactive replacement confirmation.\n- [ ] Add field-level provenance and explicit user-asserted optional-feature editing; current generated profile records aggregate provenance and keeps optional ISA extensions disabled.
- [ ] Add non-interactive behavior and explicit profile-management CLI entry point.
- [x] Route implicit-native and `--native` through `targets/native.target` without changing explicit `--target` behavior.
- [ ] Keep native O4 scheduling-profile evidence gate independent and fail-closed.
- [x] Register CTest coverage for profile creation, reuse, schema validation, baseline-only ISA and stale non-interactive guard. Tests are registered but not run.\n- [ ] Add coverage for partial/unknown identity, malformed profile replacement confirmation and heterogeneous-core feature intersection.
- [ ] Perform static review; build/test/CI remain subject to the project's consolidated validation window.

No implementation, build or test completion is claimed by this design document.