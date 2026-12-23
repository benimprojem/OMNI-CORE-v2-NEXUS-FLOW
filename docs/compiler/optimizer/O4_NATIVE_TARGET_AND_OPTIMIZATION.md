# Native Target Selection and Optimization Independence

**Document ID:** OC2-CLI-NATIVE-001  
**Version:** 1.0.00  
**Status:** Normative CLI behavior; CPU auto-resolution for native O4 is planned and not yet implemented.  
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
occ --native program.nxf
```

This selects the host target and skips the Optimizer. It is a normal compilation request, not an O4 request. The independent OIR Verifier remains mandatory.

### Native compilation with an explicit optimization level

```sh
occ --native --o1 program.nxf
occ --native --o2 program.nxf
occ --native --o3 program.nxf
occ --native --o4 --cpu <cpu_profile> program.nxf
```

Only one optimization level may be selected per compilation job. O4 remains gated by a concrete CPU implementation profile with complete schema 2.2 evidence.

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

The initial C CPU detection API and identity-only database are now implemented under `omnicore-sdk/src/cpu/`. They are not yet wired into the CLI or target-profile resolver. Until that integration is complete, the current O4 CLI requires explicit `--cpu <cpu_profile>`. Runtime detection must resolve to a separate evidence-complete schema 2.2 scheduling profile; an identity database match is not sufficient and must not weaken the existing host and Optimizer independent profile validation.

## 4. Stage invariants

- Native target selection does not bypass AST, Semantic, OIR or independent Verifier stages.
- No-optimization mode skips only the Optimizer; it does not skip required verification.
- O4 remains target-aware and must consume the same resolved target/CPU descriptor contract validated by the host and Optimizer.
- Codegen receives the selected target independently of whether optimization ran.
- Unsupported native host/architecture combinations fail with a diagnostic; they must not fall back to an unrelated target.

## 5. Implementation and validation status

The existing CLI already supports explicit native family selection and defaults to native target resolution when no target is supplied. The existing O4 implementation still requires an explicit CPU profile. The initial runtime CPU detection/database module and its registered CTest fixture are implemented; CLI integration and additional platform/identity coverage remain planned. No build, test or CI result is claimed by this document.

