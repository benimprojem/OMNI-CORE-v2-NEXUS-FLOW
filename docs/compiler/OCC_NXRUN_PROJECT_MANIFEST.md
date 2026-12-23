# OCC Project Manifest — occ.nxrun

**Document ID:** OC2-OCC-DRIVER-NXRUN-001  
**Version:** 1.0.00  
**Status:** Implemented in the OCC host driver; build and tests are deferred.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose

`occ.nxrun` is the project-local manifest for compiling multiple NEXUS Flow source units with one OCC invocation. It is not a shell script and does not execute arbitrary commands. The driver parses a bounded, declarative format and starts one independent compilation job per source entry.

Run it from the project directory:

```sh
occ -nexus
```

The alias `--nexus` is also accepted. The driver opens `occ.nxrun` in the current working directory; it does not search parent directories or change the process working directory.

## 2. Schema 1

```ini
[project]
schema = 1
name = "sample"
target = "Linux64"
optimization = "o3"
stop_after_verify = true

[sources]
source = "src/module_a.nx"
source = "src/module_b.nx"
source = "src/main.nx"
```

### Project keys

| Key | Requirement | Meaning |
|---|---|---|
| `schema` | Required | Integer `1`; unsupported versions fail closed. |
| `name` | Required | Non-empty quoted project label. |
| `target` | Optional | Quoted profile name resolved through the existing fixed `targets/` registry. If omitted, OCC resolves the running host OS/machine architecture and uses its native family profile, exactly as in a single-source invocation. Unsupported host combinations fail closed; no cross-target is guessed. |
| `optimization` | Optional | `"none"`, `"o1"`, `"o2"` or `"o3"`; O4 remains unavailable. |
| `stop_after_verify` | Optional | Boolean `true` or `false`; true skips Codegen for each source. |

### Source entries

- `source` is repeatable and preserves declaration order.
- Each source is compiled as a separate OCC job with the same target and optimization settings.
- Source paths are relative to the process working directory (the project directory from which `occ -nexus` is run).
- Absolute paths, drive-qualified paths, parent-directory (`..`) traversal, duplicate paths and empty paths are rejected.
- Maximum 128 source entries; maximum source path length 1023 bytes; maximum manifest line length 2047 bytes.
- Quoted strings do not support escape sequences in schema 1. Inline comments are not supported; use full-line `#` comments.

## 3. Execution and failure behavior

The driver validates the complete manifest before compiling the first source. It then invokes the existing single-source CLI pipeline once per entry, preserving the normal diagnostics and artifact naming rules.

A failed source does not prevent later entries from being attempted. The batch returns non-zero if any source fails. Each source produces its own intermediate artifacts in the same relative location convention as a normal single-source invocation.

## 4. Current boundaries

Schema 1 provides **ordered independent source compilation**, not a complete multi-module build graph. It does not yet provide:

- dependency graph resolution or cross-source semantic import scheduling;
- library/DLL or object-file generation;
- final executable linking;
- release/debug build configurations or arbitrary compiler command execution.

The former draft's `-olib`, `-dll`, `-lsource` and `--release` command fragments are therefore intentionally not carried forward. They describe output/link stages that the current Codegen backend does not yet implement. Future schema versions may add declarative dependency and link sections after the relevant compiler stages exist.

## 5. Safety and compatibility

- Unknown sections, unknown keys, malformed values and unsupported schema versions fail closed.
- The manifest cannot invoke a shell, choose an arbitrary executable, or supply arbitrary CLI switches.
- An omitted `target` selects the native running host family; the single-source CLI also accepts `--native` and `-native` as explicit aliases for that default. Explicit `--target` and native selection cannot be combined.
- O1–O3 use the same target validation and independent Verifier pipeline as ordinary CLI builds. O4 is still rejected.
- The sample manifest under `omnicore-sdk/myprojem/occ.nxrun` is a project template; replace its source names with the actual project files before running it.

## 6. Exit criteria for future expansion

Before adding library or final-link sections, OCC must have a stable module dependency graph, object artifact contract, linker/backend contract, deterministic output naming and corresponding independent validation/tests. The manifest must remain declarative and must not become an unvalidated shell-command list.
