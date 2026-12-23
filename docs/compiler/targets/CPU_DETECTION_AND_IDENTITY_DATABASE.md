# OCC Runtime CPU Detection and Identity Database

**Document ID:** OC2-CPU-DETECT-001  
**Version:** 1.0.00  
**Status:** Initial C API and native-O4 identity lookup are implemented; evidence-backed scheduling-profile registration and expanded platform identity remain pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Responsibility boundary

The CPU detection module reports properties observed on the logical processor currently executing the detection call. This is not yet a process-wide feature intersection across every core. It does not choose an output target family, grant execution permission to unsupported instructions, or manufacture O4 scheduling facts.

The module is separate from the `targets/*.target` family and CPU-implementation profiles:

- **Runtime detection** reports CPU identity and process-visible ISA features.
- **CPU identity database** maps vendor/family/model signatures to a microarchitecture label and an identity profile key.
- **Target profile registry** remains the authoritative source for target family compatibility and evidence-backed CPU scheduling profiles.
- **O4** may consume a resolved scheduling profile only after the existing schema 2.2 host and Optimizer validation gates accept it.

A CPU database identity match is not an O4 scheduling profile.

## 2. Public C interface

Header: `omnicore-sdk/src/cpu/cpu_detect.h`

- `occ_cpu_detect(OccCpuInfo*)` — detects architecture, vendor/brand where available, family/model/stepping on x86, visible ISA features and logical processor count.
- `occ_cpu_database_resolve(const OccCpuInfo*, OccCpuDatabaseMatch*)` — identity-only microarchitecture lookup.
- `occ_cpu_supports(const OccCpuInfo*, uint64_t)` — checks a feature mask only when feature detection data is available.

Status values distinguish successful detection, partial detection, invalid arguments, unsupported architectures and detection failure. The caller must not interpret absent data as a negative hardware fact or fill it with guessed values. `occ_cpu_supports` returns true only when every requested feature was positively detected; false means availability was not established, not necessarily that the hardware lacks the feature.

## 3. Platform coverage

### x86 / x86-64

The initial implementation uses CPUID to read vendor signature, brand string, family, model, stepping and deterministic cache descriptors. ISA feature reporting includes SSE-family features, AES, AVX, AVX2, FMA, BMI1/BMI2 and AVX-512F.

AVX-family features are exposed only when the CPU advertises the relevant instruction support and OSXSAVE/XCR0 indicate that the operating system enables the required register state. This prevents reporting hardware capability that the process cannot safely use.

Logical processor count is obtained from the operating system. Physical-core count is currently derived from CPUID leaf 4 where available; topology across heterogeneous core types is not yet modeled.

### ARM64

AArch64 is recognized separately. NEON is treated as an architectural baseline; Linux builds additionally query process-visible HWCAP bits for optional ASIMD, AES, SHA and CRC32 features when the platform headers expose them.

Detailed MIDR implementer/part/model identity, per-core heterogeneous topology, and non-Linux optional-feature APIs are pending. The initial generic ARM64 brand string is not a marketing CPU name. On x86, CPUID is sampled on the calling logical processor; this initial version does not enumerate and aggregate every heterogeneous core. Do not treat the feature mask as a process-wide dispatch guarantee on heterogeneous systems until that topology work is complete.

## 4. Identity database

The first database revision is a compile-time C identity table. It contains Intel family 6 model 0x8E and 0x9E mappings to the Kaby Lake microarchitecture identity. Matching uses vendor + family + model, not the marketing brand string. Stepping is retained in runtime identity and may be added to a mapping when a source-backed distinction is required.

The database currently contains **identity labels only**. It deliberately has no issue width, execution-resource capacity, opcode latency, initiation interval, or throughput values. A match sets `scheduling_profile_available = 0`.

Unknown CPUs resolve to the explicit `generic` identity with an unknown microarchitecture label. Unknown CPUs must not inherit guessed performance data.

## 5. Safety and integration rules

1. Runtime ISA capabilities must be derived from the process-visible CPU/OS state, not the CPU marketing name or database entry.
2. The database may classify identity but cannot add ISA feature flags.
3. The target family and ABI remain separately selected and validated.
4. A database match never bypasses O4's evidence-complete CPU schema 2.2 profile requirement.
5. Virtual-machine feature masking is respected because detection reports what the guest process can use.
6. Future heterogeneous-core support must preserve per-core feature/topology distinctions; a single aggregate feature set must not be used to dispatch instructions on a core that lacks them.
7. Detection failure or an unknown identity must fall back to conservative generic identity only; it must never fabricate scheduling facts.

## 6. Native host profile fallback

The C driver automatically creates `targets/native.target` from the matching host-family target template when implicit-native or `--native` selection is used. It also exposes `occ --native-profile` for profile creation/validation without compilation. The generated profile is structurally validated before atomic persistence, stores a host/template fingerprint plus a generated-content integrity hash and reuses an unchanged valid profile. Stale profiles require interactive replacement confirmation. Schema-valid manual edits on the same host offer keep/recreate/cancel; keeping requires the user to assert that listed optional ISA extensions apply to every execution core, and OCC records that assertion. Non-interactive use fails closed.

CPU identity/vendor/model and available topology are filled automatically. Since the current detector samples only the calling logical processor, the generated target enables only the architecture baseline (x86-64 SSE2 or AArch64 NEON); optional per-core features are deliberately disabled until process-wide feature intersection exists. When CPU identity is unavailable but the host family is known, OCC still creates the safe baseline profile and records the detection limitation. This avoids asking users for nonessential details.

The native target profile is separate from CPU scheduling profiles: generation does not add issue width, resource capacity, opcode latency/II or O4 evidence. Normative design: [Native Host Profile Creation](NATIVE_HOST_PROFILE_CREATION.md).

## 7. Current implementation and next work

Implemented:
- Public platform-neutral C API.
- x86 CPUID identity, feature and cache detection with OS-enabled AVX state checks.
- Initial AArch64 baseline/Linux HWCAP feature detection.
- OS logical-processor count.
- Identity-only Intel Kaby Lake lookup.
- Native host profile generation, schema validation, host/template fingerprint, atomic persistence and `--native-profile` CLI.
- Implicit-native and explicit `--native` selection now use `targets/native.target`.
- Registered CPU detection/database and native profile CTests.

Pending:
- Add evidence-complete scheduling-profile records and mark them eligible for native O4 only after independent evidence validation.
- Resolve a database identity to a separately maintained, evidence-complete `.target` CPU scheduling profile; do not equate the identity record with that profile.
- Add Windows/macOS ARM64 feature and CPU identity providers.
- Add per-core CPU enumeration and process-wide feature intersection before enabling optional ISA extensions in `native.target`.
- Add field-level provenance for individual detected and user-asserted optional-feature values.
- Add detailed ARM64 MIDR identity and heterogeneous-core topology, including per-core feature visibility and safe process-wide feature intersection.
- Expand the database only with traceable vendor/family/model evidence.
- Add CLI regression tests for known, unknown and partially detected CPUs; build/test/CI remain in the consolidated validation window.

No build, test or CI execution is claimed. Native O4 still fails closed unless the database entry has a validated schema 2.2 scheduling profile. No current identity mapping is marked eligible.
