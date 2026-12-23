# OCC Project Configuration — `occ.ocf`

**Document ID:** OC2-OCC-PROJECT-OCF-001  
**Version:** 1.0.00  
**Status:** Normative schema design; parser/API integration and project sample are pending.  
**Branch:** `refactor/c-core-roadmap`

## 1. Purpose and ownership

`occ.ocf` is the declarative configuration of one OCC project. It describes package identity, include/search paths, dependency declarations and the intended output artifact, including application-header metadata.

It is not a shell script and cannot execute commands. It does not replace `occ.nxrun`:
- `occ.ocf` describes one project's build inputs and output contract.
- `occ.nxrun` is the ordered multi-source compilation manifest.
- OCM owns dependency package acquisition, version selection and dependency graph resolution.
- OCC owns parsing/validation of project configuration and the compiler pipeline.
- Codegen/linker owns actual artifact and header emission. Configuration metadata does not imply that NX64 output or linking is already implemented.

## 2. Schema 1

The project-local file is named `occ.ocf` and is placed at the project root.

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

The example dependency is illustrative only; projects must declare packages they actually use.

## 3. Sections and keys

### `[project]`

- `schema`: required integer, exactly `1`.
- `name`: required non-empty project/package identifier.
- `version`: optional package version string.
- `edition`: optional language edition.
- `language`: optional source-language identifier; defaults to NEXUS Flow when omitted.

### `[include]`

- Repeatable `path` entries are resolved relative to the directory containing `occ.ocf`.
- Paths are search roots, not source files.
- The project root and OCC's built-in `occ/libs/` remain distinct from OCM's shared external package store `occ/dsplibs/`.
- The parser preserves declaration order and rejects duplicate entries, empty paths, control characters and configured path/count limits.
- Path normalization and containment checks occur before the driver uses a path. A project path must not escape the project root unless an explicit absolute-path policy is later added.

### `[dependencies]`

- Repeatable `package` entries declare OCM package requirements using `name@version-range`.
- OCC validates bounded syntax and forwards declarations to OCM; it does not download packages or invent a resolver.
- Duplicate package declarations and malformed/empty version ranges are rejected.
- A dependency declaration is not proof that the package is installed or compatible. OCM must resolve and validate it before compilation.

### `[build]`

- `target`: optional profile name from the unified `targets/` registry; omitted means native host selection.
- `optimization`: optional `none`, `o1`, `o2`, `o3`, or `o4`. O4 additionally requires a compatible, evidence-complete CPU profile through the existing `--cpu`/resolved-profile contract; this field alone cannot enable it.
- `stop_after_verify`: optional boolean. When true, Codegen is not invoked.

### `[output]`

- `kind`: required output intent. Schema 1 accepts `application`; future library/driver kinds require their own ABI and linker contracts.
- `format`: required output format identifier. `NX64` is the intended native application format.
- `file`: required relative output filename. It is metadata until the relevant backend/linker supports it.

### `[output.header]`

- `schema`: required header metadata schema, currently `1`.
- `title`: required application display name.
- `version`: required application version.
- `abi`: required ABI identifier, currently intended to be `NXABI`.
- `entry_point`: required entry symbol, initially `_start`.
- `target`: optional target profile name; if present it must agree with `[build].target`.

These are semantic fields, not a user-supplied binary header blob. OCC must serialize the NX64 header from a fixed, versioned C wire contract; it must never dump a compiler C struct directly into the executable.

## 4. Parser and safety contract

- Bounded file size, line length, path length, package count and include count.
- Strict section/key allowlist; unknown keys, duplicate singleton keys and malformed values fail closed.
- Repeatable keys are permitted only where explicitly defined above (`include.path`, `dependencies.package`).
- Quoted strings are bounded UTF-8 text; control characters and embedded NUL are rejected.
- Comments are recognized only outside quoted strings.
- Parse into a temporary owned structure; publish it only after the entire file validates. On every failure, free all partially allocated fields and leave the output object zeroed.
- The parser does not access the filesystem to resolve dependency packages and does not invoke shell commands.

## 5. Implementation boundaries

The existing `occ_project_config` C module currently reads include paths only. It intentionally leaves `[dependencies]` to OCM. It must be expanded to own bounded package/build/output/header metadata while preserving the separation between declaration parsing and OCM resolution.

The project-local `myprojem/occ.ocf` must be added only after the parser accepts schema 1. The compiler's own `src/occ.ocf` remains the compiler package configuration and must not be mistaken for a user application manifest.

## 6. Completion gate

- Extend the public C configuration record and parser for all schema 1 sections.
- Add cleanup and allocation-failure handling for every owned field.
- Add positive/negative C tests for repeatable dependencies/includes, duplicate singleton keys, unknown sections/keys, path bounds, malformed strings, target mismatch and NX64 header metadata.
- Integrate configuration loading with the host driver without coupling OCM package resolution to the Target Profile or Codegen modules.
- Add the project-local `myprojem/occ.ocf` and link it from the project documentation.
- Keep NX64 header emission explicitly pending until a supported Codegen/linker artifact contract exists.
