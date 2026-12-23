# Native Host Profile Creation and Validation

**Document ID:** OC2-NATIVE-PROFILE-001  
**Version:** 1.0.00  
**Status:** Normative design; implementation pending.  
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

## 8. Implementation and test checklist

- [ ] Define exact native profile fields and provenance representation compatible with the current target schema.
- [ ] Add native-profile load, validation, stale-fingerprint and atomic-save APIs in C.
- [ ] Add an interactive wizard that pre-fills detected values and prompts only for unresolved fields.
- [ ] Add non-interactive behavior and explicit profile-management CLI entry point.
- [ ] Route implicit-native and `--native` through `targets/native.target` without changing explicit `--target` behavior.
- [ ] Keep native O4 scheduling-profile evidence gate independent and fail-closed.
- [ ] Register positive/negative tests for missing, partial, stale, malformed, user-asserted and heterogeneous-core capability states.
- [ ] Perform static review; build/test/CI remain subject to the project's consolidated validation window.

No implementation, build or test completion is claimed by this design document.