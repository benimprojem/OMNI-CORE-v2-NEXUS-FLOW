# Native Target Selection and Optimization Independence

**Document ID:** OC2-CLI-NATIVE-001  
**Version:** 1.0.00  
**Status:** Normative CLI behavior; native CPU identity detection is implemented; evidence-backed scheduling-profile auto-resolution remains pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Separate concepts

Native target selection and OIR optimization are independent compiler controls:

- `--native` selects the running host's supported OS/architecture target family.
- `--o1`, `--o2`, `--o3` and `--o4` explicitly request optimization profiles.
- Omitting every optimization option means **no Optimizer stage**. The compiler still performs the required OIR verification and may continue to Codegen.
- `--native` never implies `--o4` and must not silently enable any optimization pass.
- `--native` and explicit `--target <family>` are mutually exclusive.

If no target selector is supplied, native host target resolution is the default. Supplying `--native` makes that choice explicit.

## 2. Required command behavior

### Native compilation without optimization

```sh
occ --native --stop-after-verify program.nxf
```

This selects the host target and skips the Optimizer. To validate this path without invoking Codegen, use `--stop-after-verify`. The current Codegen backend supports only the BareMetal64 raw profile; native Windows/Linux/macOS machine-code generation is not yet implemented. Therefore `occ --native program.nxf` currently reaches the native Codegen compatibility gate and fails there until a host-OS backend is added. This limitation is independent of O1–O4 selection. The independent OIR Verifier remains mandatory.

### Native compilation with an explicit optimization level

```sh
occ --native --o1 program.nxf
occ --native --o2 program.nxf
occ --native --o3 program.nxf
occ --native --o4 --cpu <cpu_profile> program.nxf
```

Only one optimization level may be selected per compilation job. O4 remains gated by a concrete CPU implementation profile with complete schema 2.2 evidence.

When `--cpu` is explicitly supplied with `--native --o4`, it is a manual profile override and bypasses automatic identity lookup. The caller must ensure that profile describes the actual host CPU. The current CLI validates the target/profile contract but does not independently prove that a manually supplied CPU profile matches the physical host identity. Omit `--cpu` to request automatic native identity resolution; that path currently fails closed because no database entry has an eligible evidence-complete scheduling profile.

### Explicit cross-target compilation

```sh
occ --target Linux64 program.nxf
occ --o4 --target Linux64 --cpu <cpu_profile> program.nxf
```

## 3. Native CPU detection and O4 profile resolution

The intended native O4 flow is:

1. Detect the CPU identity and capabilities visible to the running process using the platform backend.
2. Resolve the detected vendor/family/model (and stepping where required) against the OCC CPU implementation database.
3. Validate that the resolved CPU profile is compatible with the native target family.
4. Admit O4 only if the selected schema 2.2 profile contains complete, traceable evidence for every required scheduling fact.
5. If detection is unavailable, the CPU is unknown, the profile is missing, or evidence is incomplete, fail closed for O4. Do not invent scheduling facts or silently substitute another SKU.

The initial C CPU detection API and identity-only database are implemented under `omnicore-sdk/src/cpu/`, and native O4 now invokes them when `--cpu` is omitted. The identity lookup is not itself a scheduling profile: every current mapping reports `scheduling_profile_available = 0`, so native O4 fails closed with a diagnostic until a separate evidence-complete schema 2.2 profile is registered. Cross-target O4 continues to require explicit `--cpu <cpu_profile>`. Runtime detection must resolve to a separate evidence-complete scheduling profile; an identity database match is not sufficient and must not weaken host and Optimizer independent validation.

## 4. Native host profile fallback

When runtime CPU identity or capability detection is incomplete, OCC should offer the user an interactive native-profile wizard and persist the reviewed host profile as `targets/native.target`. The wizard pre-fills positively detected values, asks only for unresolved fields, records whether each capability is runtime-detected or user-asserted, and saves only after target-schema validation. Missing, stale or malformed profiles must not be silently accepted; non-interactive invocations fail with a stable diagnostic rather than waiting for input.

This native host profile describes OS/architecture/ABI and declared process-visible CPU capabilities. It is not an O4 scheduling profile. O4 still requires a separate CPU-implementation profile with complete schema 2.2 scheduling facts and evidence. User-entered CPU capabilities cannot supply issue width, resource capacities, opcode latency/II or evidence, and cannot bypass the O4 gate. Until per-core enumeration and safe feature intersection exist, calling-core observations must not be advertised as process-wide guarantees on heterogeneous systems.

Normative wizard and persistence design: [Native Host Profile Creation](../targets/NATIVE_HOST_PROFILE_CREATION.md).

## 5. Stage invariants

- Native target selection does not bypass AST, Semantic, OIR or independent Verifier stages.
- No-optimization mode skips only the Optimizer; it does not skip required verification.
- O4 remains target-aware and must consume the same resolved target/CPU descriptor contract validated by the host and Optimizer.
- Codegen receives the selected target independently of whether optimization ran.
- Unsupported native host/architecture combinations fail with a diagnostic; they must not fall back to an unrelated target.

## 6. Implementation and validation status

The existing CLI already supports explicit native family selection and defaults to native target resolution when no target is supplied. Native O4 performs automatic runtime CPU identity lookup but currently has no eligible scheduling-profile mapping; cross-target O4 still requires an explicit CPU profile. The initial runtime CPU detection/database module, native-O4 identity lookup, native no-optimizer Verifier-path fixture and registered CTest fixtures are implemented. Evidence-complete scheduling-profile registration, per-core CPU feature intersection/field-level native profile provenance, native OS Codegen support and additional platform/identity coverage remain pending. Automatic targets/native.target baseline generation and --native-profile are implemented; they do not bypass O4 schema 2.2 scheduling evidence. No build, test or CI result is claimed by this document.

