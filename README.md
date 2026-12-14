# OMNI-CORE Compiler (OCC) · NEXUS Flow

**OCC** is the C compiler/toolchain for **NEXUS Flow**. This repository contains the language specification, compiler architecture, OIR contracts, C implementation, SDK and engineering records.

> **Status:** Active development. A specification or source file is not proof that a complete feature or target backend is production-ready.

## Compiler boundaries

```text
NEXUS Flow
   |
   v
Lexer -> Parser -> AST
   |
   v
Semantic
   |
   v
OIR
   |
   v
Independent Verifier
   |
   v
Optimizer
   |
   v
Codegen -> Target artifact
```

Each stage has a separate responsibility and explicit C interface. The implementation order remains AST, Semantic, OIR, Verifier, then Codegen. Repository organization and branch synchronization are being completed before further OIR work.

## Repository map

| Path | Responsibility |
|---|---|
| `docs/language/` | Normative NEXUS Flow language reference |
| `docs/semantic/` | Semantic design contracts |
| `docs/oir/` | OIR format, lowering and validation contracts |
| `docs/compiler/` | Compiler architecture, modules, build and implementation |
| `docs/runtime/` | Runtime and concurrency |
| `docs/abi/` | ABI and calling conventions |
| `docs/security/` | Ownership, memory safety and error flow |
| `omnicore-sdk/src/driver/` | OCC command-line entry point and orchestration |
| `omnicore-sdk/src/lexer/` | Lexer |
| `omnicore-sdk/src/parser/` | Parser |
| `omnicore-sdk/src/ast/` | AST model, ownership and serialization |
| `omnicore-sdk/src/semantic/` | Semantic analysis and semantic result model |
| `omnicore-sdk/src/oir/` | OIR representation, codecs and lowering |
| `omnicore-sdk/src/module/` | DLL ABI, loader, resolver and stage adapters |
| `omnicore-sdk/src/codegen/` | Code-generation implementation |
| `omnicore-sdk/src/target/` | Target profiles and target parsing |
| `omnicore-sdk/src/core/` | Compilation context, diagnostics and failure persistence |
| `omnicore-sdk/src/tests/` | C tests and NEXUS Flow fixtures |
| `omnicore-sdk/src/lang/` | Diagnostic message catalogs |
| `omnicore-sdk/occ/libs/` | OCC-internal NEXUS Flow libraries |
| `omnicore-sdk/occ/dsplibs/` | Central dependency-library collection |
| `omnicore-sdk/docs/` | SDK usage documentation |
| `temp/` | Historical sources, duplicate documents and build artifacts |

The C source root is directly `omnicore-sdk/src/`. There is intentionally no `src/c/` layer because the compiler implementation is C-only. Every compiler subsystem has its own directory. `omnicore-sdk/src/oce/` remains a separate IDE/editor project and is not part of the compiler pipeline.

The root `docs/` directory is the canonical engineering/specification documentation. `omnicore-sdk/docs/` contains SDK installation, CLI, API and usage guidance; the two documentation areas are not merged.

## Normative language reference

Start with [NEXUS-FLOW-SYNTAX-REFERENCE.md](docs/language/NEXUS-FLOW-SYNTAX-REFERENCE.md). This is the authoritative syntax reference.

## Build and verification

The project is C-only and uses CMake. Build and test instructions are in [omnicore-sdk/BUILDING.md](omnicore-sdk/BUILDING.md). The current main-branch source reorganization must pass its own Windows, Ubuntu, macOS, ASan/UBSan and Valgrind CI before being treated as verified. Earlier CI runs do not validate later commits.

## Project tracking

- [Project status](PROJECT_STATUS.md)
- [Roadmap](ROADMAP.md)
- [Tasks](TASKS.md)
- [Architecture decisions](ARCHITECTURE_DECISIONS.md)
- [Repository layout](PROPOSED_LAYOUT.md)
- [C source index](CODEBASE_INDEX.md)
- [AST coverage dashboard](NEXUS_FLOW_AST_COVERAGE_DASHBOARD.md)
- [Semantic completion record](SEMANTIC_COMPLETION_PLAN.md)

## Protected scope

`NFS Docs/` is maintained separately and is not part of this compiler source reorganization.

## License

The repository includes the custom **NexusFlow Alt Yapı ve Derleyici Lisansı (N-AAL)**. Read [LICENSE](LICENSE) before copying, modifying, redistributing or using any part of the project.
