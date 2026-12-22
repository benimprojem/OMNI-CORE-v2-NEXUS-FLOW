# OMNI-CORE Compiler (OCC) · NEXUS Flow

**OCC** is the C compiler/toolchain for **NEXUS Flow**. This repository contains the language specification, compiler architecture, OIR contracts, C implementation and SDK.

> **Status:** Active development. A specification or source file is not proof that a feature or target backend is complete or production-ready.

## Compiler pipeline

```text
NEXUS Flow
   |
   v
Lexer -> Parser -> AST -> Semantic
   |
   v
OIR -> Independent Verifier
   |
   +-> (optional --o1 / --o2) OIR Optimizer -> Independent Verifier
   |
   v
Codegen -> Target artifact
```

Each stage has a separate responsibility and explicit C interface. The implementation order is AST → Semantic → OIR → independent Verifier → Optimizer → Codegen. `--o1` and cumulative `--o2` are supported; `--o3` is enabled; `--o4` remains unavailable. O2 executes Pass 1–9 in numeric order and the host independently verifies every pass output before continuing. O3 Passes 10–12 have conservative C implementations and O3-gated DLL dispatch with direct/stage fixtures. The host now contains a cumulative Pass 1–12 sequence using the same per-pass independent-Verifier loop. The public `--o3` option now executes cumulative Pass 1–12 with independent verification after every pass. A CMake fixture covers the host path and keeps Codegen suppressed during verifier-only validation. O3 fixtures are authored but await consolidated validation. O4 remains unavailable. Target Profile selection uses the fixed `targets/v2/` registry: `--target <profile_name>` selects a profile, `--target list` lists profiles, and `--target new` creates paired editable scaffolds for the v2 profile and legacy backend target; both remain schema-invalid until completed. The host validates the bounded descriptor and forwards it as job-bound OIR artifact kind 13; the Optimizer DLL independently parses and validates the profile. Target Profile schema 2.1 now models issue width, functional-unit capacities and per-opcode latency/initiation interval; existing checked-in profiles remain schema 2.0 and are not yet scheduling-ready, so Pass 13 remains blocked until evidence-backed target values and complete opcode mappings are added. The legacy backend `.target` descriptor is still required alongside each v2 profile. Target Profile parser, Optimizer DLL and CLI regression fixtures are registered but have not been run; they remain for the consolidated validation window. See [O4_TARGET_PROFILE_HANDOFF_DESIGN.md](docs/compiler/optimizer/O4_TARGET_PROFILE_HANDOFF_DESIGN.md). Optimizer is optional at compile time.

## Compiler backend design

The current Codegen subset and its next implementation gates are documented in [Codegen Backend Architecture](docs/compiler/codegen/CODEGEN_BACKEND_ARCHITECTURE.md) version 1.0.00.

## Repository documentation

The root `docs/` directory is the canonical location for compiler engineering documents and technical specifications. Start with the [documentation index](docs/README.md).

| Documentation area | Contents |
|---|---|
| [Language](docs/language/README.md) | Normative NEXUS Flow syntax and language reference |
| [Compiler](docs/compiler/README.md) | Architecture, frontend, build, diagnostics, targets and reports |
| [Semantic](docs/semantic/README.md) | Semantic contracts and completion records |
| [OIR](docs/oir/README.md) | OIR format, schemas, registries, lowering and verifier contracts |
| [ABI](docs/abi/README.md) | Module ABI and calling conventions |
| [Security](docs/security/README.md) | Ownership, memory safety and error flow |
| [Runtime](docs/runtime/README.md) | Runtime and concurrency |
| [Project documents](docs/project/README.md) | Repository layout and development workflow |

**Normative language reference:** [NEXUS-FLOW-SYNTAX-REFERENCE.md](docs/language/NEXUS-FLOW-SYNTAX-REFERENCE.md).

## C implementation

The compiler implementation is C-only. Its single source root is [`omnicore-sdk/src/`](omnicore-sdk/src/README.md); there is no `src/c/` layer. The source-tree index lists the current module directories and responsibilities.

| Path | Responsibility |
|---|---|
| `omnicore-sdk/src/driver/` | OCC CLI and pipeline orchestration |
| `omnicore-sdk/src/lexer/` | Lexer |
| `omnicore-sdk/src/parser/` | Parser |
| `omnicore-sdk/src/ast/` | AST model, ownership and serialization |
| `omnicore-sdk/src/semantic/` | Semantic analysis and result model |
| `omnicore-sdk/src/oir/` | OIR representation, codecs and lowering |
| `omnicore-sdk/src/module/` | DLL ABI, loader, resolver and stage adapters |
| `omnicore-sdk/src/module/codegen_stage_module.c` | Initial x86-64/64-bit little-endian BareMetal raw NASM backend: one function, scalar i32/i64/f32/f64/bool operations, comparisons and multi-block CFG; calls, multiple functions, memory, ABI variants, register allocation and object/link output remain pending |
| `omnicore-sdk/src/target/` | Target profiles and target parsing |
| `omnicore-sdk/src/core/` | Compilation context, diagnostics and failure persistence |
| `omnicore-sdk/src/tests/` | C tests and NEXUS Flow fixtures |

Central library collections are under `omnicore-sdk/occ/libs/` (OCC-internal libraries) and `omnicore-sdk/occ/dsplibs/` (external dependencies). SDK installation, build and usage documentation remains in [omnicore-sdk/docs/](omnicore-sdk/docs/README.md); this is separate from the normative compiler specifications under `docs/`. The separate OCE editor project is outside the compiler pipeline.

## Project tracking

- [Project status](PROJECT_STATUS.md)
- [Development roadmap](ROADMAP.md)
- [Current tasks](TASKS.md)
- [License](LICENSE)

## Build and verification

Build instructions: [omnicore-sdk/BUILDING.md](omnicore-sdk/BUILDING.md). CI results apply only to the exact commit tested; consult GitHub Actions for the latest branch result.

## Protected scope

`NFS Docs/` is maintained separately and is not part of the OCC documentation reorganization.
