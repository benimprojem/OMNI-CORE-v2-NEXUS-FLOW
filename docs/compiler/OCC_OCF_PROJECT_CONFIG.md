# OCC Project Configuration — `occ.ocf`

**Document ID:** OC2-OCC-PROJECT-OCF-001  
**Version:** 1.2.00  
**Status:** Schema 1 C parser/API and parser fixture are implemented/registered; driver integration, path-resolution enforcement and project sample remain pending. Tests are not run.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose and ownership

`occ.ocf` is the declarative configuration of one OCC project. It describes package identity, include/search paths, dependency declarations and the intended output artifact, including application-header metadata.

It does not replace `occ.nxrun`: `occ.ocf` describes one project's build contract; `occ.nxrun` is the ordered multi-source compilation manifest. OCM owns package acquisition, version selection and dependency resolution. OCC owns configuration parsing/validation. Codegen/linker owns actual artifact and header emission. Metadata does not imply that NX64 output or linking is already implemented.

## 2. Schema 1

```ini
[project]
schema = 1
name = "myprojem"
version = "0.1.0"
edition = "2026"
language = "nexus-flow"

[include]
path = "include"
path = "../occ/libs"

[dependencies]
package = "package-name@^1.2"

[build]
target = "Linux64"
optimization = "o3"
stop_after_verify = true

[output]
kind = "application"
format = "NX64"
file = "myprojem.nx64"

[output.header]
schema = 1
title = "myprojem"
version = "0.1.0"
abi = "NXABI"
entry_point = "_start"
target = "Linux64"
```

## 3. Sections

- `[project]`: required `schema=1` and non-empty `name`; optional `version`, `edition`, `language` (defaults to Nexus Flow).
- `[include]`: repeatable `path`; resolved relative to the directory containing `occ.ocf`. Search roots remain distinct from built-in `occ/libs/` and OCM's shared `occ/dsplibs/`.
- `[dependencies]`: repeatable `package` declarations in `name@version-range` form. OCC validates bounded syntax and forwards them to OCM; it does not download or resolve packages.
- `[build]`: optional `target` from `targets/`; omitted means native selection. `optimization` accepts `none`, `o1`, `o2`, `o3`, `o4`. O4 still requires an evidence-complete schema 2.2 CPU profile. `stop_after_verify` prevents Codegen.
- `[output]`: required `kind=application`, `format=NX64` and relative `file`.
- `[output.header]`: required metadata `schema=1`, `title`, `version`, `abi=NXABI`, `entry_point=_start`; optional `target` must agree with `[build].target`.

The example dependency is illustrative only; projects must declare packages they actually use.

## 4. Validation and security

- Strict section/key allowlist; reject unknown keys, duplicate singleton keys, malformed values and empty required fields.
- Repeatable keys are allowed only for `include.path` and `dependencies.package`.
- Bound file size, line length, path length, dependency count and include count.
- Reject control characters and malformed quoted strings. Comments are recognized only outside quotes.
- Resolve paths relative to the project root; normalize and enforce containment before filesystem use. Absolute paths require a separately explicit policy.
- Parse into temporary owned records; publish only after full validation. On failure, free partial allocations and leave output zeroed.
- Do not execute shell commands or resolve dependencies in the parser.
- NX64 header metadata is semantic input, not a raw binary header. Serialize through a fixed-width versioned C wire contract; never dump compiler C structs into output files.

## 5. Implementation boundary

The `occ_project_config` C module now parses bounded project identity, repeatable include paths, package dependency declarations, build selection, NX64 output metadata and application-header metadata. Package resolution remains OCM-owned. The parser does not access include/output paths; the filesystem resolver must normalize and enforce the project path policy before use. Driver integration remains separate from Target Profile and Codegen.

The compiler's own `src/occ.ocf` is a package configuration and must not be mistaken for a user's application manifest. Add `myprojem/occ.ocf` only after the parser accepts schema 1.

## 6. NX64 artifact integrity metadata\n\nThe NX64 application header will carry a mandatory SHA-256 digest in the first header schema that formally enables integrity hashing. The digest covers the complete finalized file while its own 32-byte field is treated as zero. Codegen/linker writes it only after all layout, relocation and packaging changes are complete. An independent verifier can recompute it later. This is not a configurable OCF field: the format contract owns the algorithm and field layout. See [NX64 Artifact Integrity Hash](NX64_ARTIFACT_INTEGRITY_HASH.md). The digest detects modification but does not authenticate the producer; digital signatures remain a separate future feature. Header emission remains pending until the NX64 wire layout and Codegen/linker contract are implemented.\n\n## 7. Completion gate

- Extend the public C record and parser for every schema 1 section.
- Add cleanup and allocation-failure handling for all owned fields.
- Register positive/negative C tests for repeatable keys, duplicate singleton keys, unknown keys/sections, path bounds, malformed strings, target mismatch and NX64 header metadata.
- Integrate driver loading without coupling OCM resolution to Target Profile or Codegen.
- Add `myprojem/occ.ocf` and link it from project documentation.
- Keep NX64 header emission pending until a supported Codegen/linker artifact contract exists.
