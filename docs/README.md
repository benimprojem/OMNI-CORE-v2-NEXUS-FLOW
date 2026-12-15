# NEXUS Flow & OCC Engineering Documentation

This is the canonical documentation root for compiler engineering, language specifications and technical contracts. Project tracking files such as `README.md`, `ROADMAP.md`, `TASKS.md` and `PROJECT_STATUS.md` remain at repository root.

| Section | Scope |
|---|---|
| [language](language/README.md) | Normative syntax, language reference, operators, functions and language features |
| [compiler](compiler/README.md) | Compiler architecture, frontend, build, errors, targets and implementation reports |
| [semantic](semantic/README.md) | Semantic AST contract, analysis rules and completion records |
| [oir](oir/README.md) | OIR format, schemas, registries, lowering and verifier specifications |
| [abi](abi/README.md) | Module ABI, calling conventions, registers and stack alignment |
| [security](security/README.md) | Ownership, memory safety, area/zone model and deterministic error handling |
| [runtime](runtime/README.md) | Runtime, scheduling and concurrency |
| [project](project/README.md) | Repository layout and engineering workflow |
| [architecture](architecture/README.md) | Cross-cutting architecture reports |
| [research](research/README.md) | Exploratory analysis and comparisons |
| [archive/legacy](archive/legacy/) | Superseded drafts and historical variants |

Normative specifications define contracts; implementation reports describe current evidence and gaps. Architecture/research reports provide context only. Legacy files are historical and do not override current specifications.

For installation, OCC commands, build workflows, SDK APIs and practical usage, see the [SDK documentation](../omnicore-sdk/docs/README.md).
