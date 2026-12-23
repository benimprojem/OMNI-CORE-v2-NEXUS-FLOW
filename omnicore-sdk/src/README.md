# OCC C Source Tree

This is the canonical C compiler source root. There is no language suffix directory (such as `src/c/`).

| Directory | Responsibility |
|---|---|
| `driver/` | CLI entry point and compilation orchestration |
| `core/` | Compilation context, diagnostics and failure persistence |
| `lexer/` | Tokenization |
| `parser/` | Source grammar and parser |
| `ast/` | AST model, ownership, lifecycle and serialization |
| `semantic/` | Semantic analysis, result model and import environment |
| `oir/` | OIR container, payload codecs and lowering |
| `module/` | DLL ABI, loader, resolver, scheduler and stage adapters |
| `codegen/` | Code generation |
| `target/` | Target profile/parser and automatic native host profile generator |
| `cpu/` | Runtime CPU identity, process-visible ISA detection and identity database |
| `lang/` | Diagnostic message catalogs |
| `tests/` | C tests and NEXUS Flow fixtures |
| `oce/` | Separate IDE/editor project; not part of compiler pipeline |

All production compiler implementation files are C. Module boundaries are defined by public C interfaces and CMake targets, not by source-language subdirectories.
