# NFS-001 — NEXUS Flow Script: Preliminary Language Design

**Document ID:** NFS-001  
**Status:** Preliminary design / exploratory specification  
**Language:** NEXUS Flow Script (NFS)  
**Source extension:** `.nfs`  
**Related language:** NEXUS Flow System (`.nxf`)  
**Compiler/toolchain:** OMNI-CORE Compiler (OCC)  
**Scope:** Language direction, runtime principles, memory architecture and future platform support

> This document records the initial design direction for NEXUS Flow Script. It is not an implementation specification, and none of the proposed features should be interpreted as already implemented. Decisions marked as preliminary remain open to refinement through later NFS documents, prototypes and benchmarks.

---

## 1. Purpose

NEXUS Flow Script (NFS) is a planned high-level scripting language within the NEXUS ecosystem. Its purpose is to provide a concise, approachable programming experience while retaining a path to efficient native execution and interoperability with NEXUS Flow System.

NFS is intended to support:

- concise syntax suitable for scripting, automation and application logic;
- dynamic collections, including arrays, dynamic arrays and maps;
- deterministic memory management without a mandatory garbage collector;
- interoperability with native NEXUS System modules;
- execution through an interpreter/runtime and, where supported, compilation to native targets;
- eventual support for ARM64 devices, including Android-based phones and tablets.

NFS is a language design initiative. It does not replace or redefine the existing NEXUS Flow System language.

## 2. Naming and source-file convention

The language name is **NEXUS Flow Script**, abbreviated **NFS**.

| Extension | Meaning |
|---|---|
| `.nxf` | NEXUS Flow System source |
| `.nfs` | NEXUS Flow Script source and NFS design documents |

NFS source and specification files use the `.nfs` extension. File names should be descriptive and use hyphens between words. Numbered specification documents use the `NFS-NNN` prefix.

Examples:

- `hello.nfs`
- `array-examples.nfs`
- `NFS-001-Language-Preliminary-Design.nfs`
- `NFS-002-Grammar-and-Syntax.nfs`

The repository directory for this specification series is `NFS Docs/`. The extension identifies the NFS document/source family; it does not imply that a document is executable source code.

## 3. Relationship with NEXUS Flow System

NFS and NEXUS Flow System are separate language levels in one ecosystem.

### 3.1 NEXUS Flow System

The existing system language remains the low-level, explicitly controlled language for work such as:

- systems programming and performance-critical components;
- explicit types and low-level data representation;
- ownership, borrowing and resource management;
- controlled memory and concurrency operations;
- native modules, operating-system interfaces and hardware-facing code.

Existing NEXUS System semantics, including the current ownership work and the `area` / `zone` model, must not be silently changed by NFS design.

### 3.2 NEXUS Flow Script

NFS is intended to offer a higher-level programming experience:

- type annotations should normally be optional;
- common operations should require less syntax;
- dynamic collections should be first-class language facilities;
- routine memory management should be compiler-managed;
- platform services should be exposed through documented libraries and permission-aware APIs.

NFS must not be merely a textual alias or a restricted spelling of NEXUS Flow System. It may have its own grammar, type rules, standard library and runtime behavior.

## 4. Syntax direction

The syntax should favor readability and low ceremony. The following examples are illustrative proposals, not finalized grammar:

```python
name = "NEXUS"
count = 100

items = [10, 20, 30]
items.append(40)

users = {
    "admin": 1,
    "guest": 2
}

print(name)
print(items)
```

Initial syntax goals:

- no mandatory semicolon at the end of ordinary statements;
- inferred types for ordinary variable declarations;
- explicit type annotations available when useful;
- readable function and module declarations;
- convenient conditions, loops and error handling;
- consistent method and function conventions;
- clear distinction between NFS facilities and system-only operations.

The exact grammar, indentation rules, blocks, generics, closures, async syntax, operator rules and compatibility behavior are deferred to a dedicated grammar specification.

## 5. Language and API boundaries

Not every NEXUS System operation should be available directly in NFS.

Low-level operations such as raw address manipulation, explicit release, direct allocator control and hardware-specific access should remain system-level capabilities unless a safe, restricted NFS interface is deliberately specified.

NFS should provide high-level alternatives for common tasks. Examples include collection methods, file APIs, strings, maps, tasks and platform services.

NFS libraries are divided into two preliminary groups: a **Core Standard Library** that defines the common baseline and an **Extended Library Set** that provides broader, optional capabilities. These lists are proposals; module names, APIs and exact inclusion rules will be finalized in dedicated library specifications.

### 5.1 Core Standard Library

The core library should remain compact, portable and available by default wherever the target supports the required primitive facilities.

| Module | Planned responsibilities |
|---|---|
| `Core` | Fundamental types, basic conversions, constants and common language helpers |
| `Collections` | Array, DynamicArray, Map, Set, Tuple and iteration interfaces |
| `String` | UTF text, string operations, formatting and parsing |
| `Math` | Basic numeric operations, common functions and constants |
| `IO` | Standard input/output and stream abstractions |
| `FileSystem` | Basic file and directory operations, subject to platform permissions |
| `Path` | Portable path construction, normalization and path inspection |
| `JSON` | JSON parsing, generation and value representation |
| `Time` | Duration, date/time values and monotonic clock interfaces |
| `Errors` | Common error/result types and error propagation support |
| `Iterators` | Common iteration protocols and iterator adapters |

Core does not mean that every operation is universally available on every target. For example, filesystem access may be restricted by a mobile sandbox, and standard input may not exist in a GUI-only application. Such differences must be reported through documented capability and error behavior rather than silently emulated.

### 5.2 Extended Library Set

Extended libraries provide optional capabilities for applications that need more than the portable core. They may be shipped with the NFS SDK, installed as separate packages, or supplied by a platform-specific provider.

| Module group | Planned responsibilities |
|---|---|
| `Network` | HTTP/HTTPS, TCP, UDP, WebSocket and higher-level network clients |
| `Async` | Tasks, futures, async/await support and cancellation |
| `System` | Process information, environment, signals and permitted OS services |
| `Crypto` | Cryptographic primitives, secure random generation and hashing |
| `Compression` | Common compression and archive formats |
| `Regex` | Regular expressions and pattern matching |
| `Database` | Database interfaces, drivers and transaction helpers |
| `Serialization` | Binary and structured-data serialization beyond JSON |
| `Logging` | Structured logging, filtering and log destinations |
| `Testing` | Unit-test, assertion, mock and test-runner facilities |
| `Process` | Subprocess creation, pipes and process supervision where supported |
| `GUI` | Cross-platform windows, controls, events and layout abstractions |
| `Graphics` | 2D/3D rendering, drawing and GPU-facing abstractions |
| `Image` | Image loading, encoding and pixel operations |
| `Audio` | Audio playback, capture and processing |
| `Mobile` | Mobile lifecycle, permissions, notifications and device integration |
| `Sensors` | Camera, location, motion and other device sensor interfaces |
| `Data` | Tabular data, CSV and data transformation helpers |
| `Scientific` | Numerical computing, statistics and scientific algorithms |
| `Package` | Package metadata, dependency resolution and library discovery |

Extended modules must not inflate the mandatory runtime. Applications should only need to link or package the capabilities they use, subject to dependency and platform requirements.

### 5.3 Library design rules

- Keep the core library small and stable; prefer optional modules for specialized capabilities.
- Define consistent naming, error handling, ownership and resource cleanup across modules.
- Avoid hidden background services or implicit heavyweight runtime dependencies.
- Expose platform-specific features through explicit capability checks and documented adapters.
- Keep APIs portable where practical, while allowing native implementations per target.
- Make optional dependencies and their transitive dependencies visible to the build/package system.
- Specify security-sensitive APIs, especially filesystem, network, process, cryptography and device access, with explicit permission and failure behavior.
- Allow NEXUS System modules to provide optimized native implementations through a documented ABI without making those implementations mandatory for every NFS target.

Availability may differ by target. For example, camera or sensor APIs are platform services and cannot be assumed to exist on every desktop or operating system.

### 5.4 Library locations and central dependency collection

The repository and installed SDK distinguish three library locations; they must not be conflated:

| Location | Responsibility |
|---|---|
| `occ/libs/` | Libraries used internally by OCC itself |
| `occ/dsplibs/` | Central collection of dependency libraries shared by projects |
| `project/libs/` | Libraries created or maintained by the user for that specific project |

The central dependency collection lives under the OCC root. Projects should not need separate physical copies of centrally managed libraries. Project-specific libraries remain in the project's own `libs/` directory and do not need to be published to the central collection.

OCM is responsible for project creation and dependency/library management. It resolves project requirements against the central collection and the project's local libraries. OCC consumes the resolved build inputs and performs compilation, symbol analysis and linking; OCC's internal `libs/` remains separate from user dependency libraries.

Project-local metadata may record resolved library identities, versions or compatible ranges for reproducible builds, without duplicating centrally managed source or binary payloads. Platform-specific variants may coexist in the central collection and be selected for the active target. Compatibility checks must prevent updates from silently breaking projects that depend on earlier APIs or ABIs.

### 5.5 OCM project, dependency and library management

OCM is the user-facing management layer for creating new projects and managing their dependencies and libraries. NFS must integrate with this existing OCM responsibility rather than introducing a separate package or project manager.

The intended division of responsibilities is:

- **OCM:** create and configure projects; declare, resolve, add, remove and update dependencies; select compatible library versions; maintain reproducible dependency metadata; manage project-local libraries and the central dependency collection.
- **OCC:** compile the selected source languages; analyze symbols and dependency reachability; perform Micro-Linking; produce the requested target output.

A future OCM extension is planned:

**OCM-LIB — Library Development and Publishing**

This planned module should provide a managed lifecycle for collection libraries:

1. Create a library package with identity, metadata and version.
2. Develop and build the library.
3. Run tests and validate dependencies, target compatibility, API/ABI compatibility and package integrity.
4. Package the library and its metadata.
5. Publish an approved version into the central dependency collection or a configured publication source.
6. Discover, install, update and verify published versions through OCM.
7. Deprecate or withdraw versions through controlled procedures, without silently breaking projects already locked to them.

Publishing must be an explicit OCM operation. A project-local library must not become a shared collection library merely because it exists in `project/libs/`. Development or test versions should be distinguishable from validated stable releases. The exact repository/registry transport, trust model, signing, review policy and versioning rules require a later OCM specification.

This is a roadmap item, not an implemented OCM feature.

### 5.6 Dependency-aware Micro-Linking

OCC should provide a common **Micro-Linking** capability usable by both NEXUS Flow System and NFS. It must operate at function and method granularity rather than treating an entire library or module as the indivisible linking unit.

The linker should:

1. identify functions, methods and other linkable symbols actually reachable from the program's entry points;
2. follow direct and transitive dependencies, including dependencies declared by dependent libraries;
3. include only the required symbols and their required support data or initialization routines;
4. omit unused functions, methods and their exclusive dependencies from the final linked output;
5. report unresolved, incompatible or unsupported dependencies clearly.

This rule applies recursively across the complete dependency graph. If an NFS program uses one method from a library, and that method calls a helper in another library, only the reachable required parts of both libraries should be selected—not either library in its entirety.

A library being present in the central OCC collection does not mean it is automatically included in an application. Central storage and application linking are separate concerns: the collection is shared, while each output contains or references only what its selected linking mode requires.

Dynamic calls, reflection, runtime symbol lookup, plugin entry points, registration tables, global initializers and other implicitly reached symbols need an explicit preservation or dependency-declaration mechanism. Micro-Linking must not remove code that is required through such mechanisms.

The linker design must also distinguish link-time inclusion from runtime packaging. A selected component may be statically linked, or remain an explicit shared/runtime dependency where the target and deployment model require it. Micro-Linking should minimize unnecessary code without breaking ABI boundaries or runtime loading rules.

The symbol reachability algorithm, object/library metadata format, dead-code rules, dynamic-symbol preservation and diagnostics belong in a dedicated OCC linker specification.

## 6. Preliminary memory-management policy

### 6.1 Core goals

NFS targets deterministic, compiler-controlled memory management without a mandatory tracing garbage collector.

The preliminary policy is:

- no mandatory tracing garbage collector;
- no mandatory per-object reference counting;
- compiler-assisted ownership and lifetime analysis;
- deterministic cleanup when an owned lifetime ends;
- explicit low-level allocation and release where justified;
- safe handling of values that escape their original scope;
- support for dynamic collections without requiring users to manually manage every allocation.

Avoiding a garbage collector does not mean that memory management is automatic by magic. The compiler, runtime and language rules must make ownership and lifetime behavior safe and predictable.

### 6.2 Hybrid memory architecture

The proposed architecture combines several allocation strategies:

| Strategy | Intended role | Typical cleanup |
|---|---|---|
| Stack / inline storage | Small local values and eligible short-lived data | Scope exit |
| Arena / region | Groups of temporary values with a shared lifetime | Region reset or destruction |
| Owned heap | Dynamic or long-lived values | End of ownership |
| Shared zone | Explicitly shared data and concurrent access | Defined shared-lifetime protocol |

An arena is an allocation strategy, not a separate physical memory type. It may obtain storage from an appropriate stack-backed or heap-backed region.

The existing NEXUS System `area` and `zone` concepts remain system-language concepts. Any mapping between them and NFS runtime regions must be specified separately and must preserve existing System semantics.

### 6.3 Hybrid heap lifetime

The intended model combines:

1. **Compiler ownership and lifetime analysis** to determine which value owns a resource and when its lifetime ends.
2. **Scope-based deterministic cleanup** for resources whose lifetime is bounded by a lexical or explicitly defined region.
3. **Explicit release or allocator control** for advanced use cases where direct control is necessary.

NFS should make the common path simple while retaining explicit control for systems-oriented code and native interoperation.

### 6.4 Hybrid stack-to-heap promotion

The proposed strategy combines compile-time analysis and safe runtime behavior:

- compile-time escape and lifetime analysis selects stack or inline storage when safe;
- small collections may use inline storage (Small Buffer Optimization);
- when a dynamic value outgrows its inline capacity, it may be promoted to heap storage;
- values returned from a function or otherwise escaping a scope must remain valid;
- borrowed references must never silently become dangling references during promotion.

Promotion must preserve observable program behavior. The implementation may use stable handles, indirection, compiler-updated references or another verified mechanism. The exact representation is open.

### 6.5 Ownership and sharing

The preferred default is single ownership with temporary borrowing.

Potential facilities include:

- owned values;
- immutable borrowing;
- exclusive mutable borrowing;
- explicit shared ownership or shared-region protocols where required;
- weak/non-owning references for relationships that must not extend lifetime.

Mandatory reference counting is not a design goal. Cyclic ownership must be prevented by the ownership rules or handled through explicitly designed weak-reference or region patterns. The language must not silently leak cyclic object graphs.

## 7. Collections and data representation

The following are core NFS requirements:

- **Array:** fixed-size or fixed-length collection semantics, with precise rules to be specified;
- **DynamicArray:** resizable sequence with capacity management and possible inline-to-heap promotion;
- **Map:** key-value collection with documented key, hashing, iteration and lifetime rules;
- **String:** ergonomic text type with a specified encoding and mutation model.

Small values may use inline storage. Larger or growing values may use heap storage. The threshold must not become a user-visible semantic guarantee unless explicitly specified; it is an implementation detail that may vary by target.

Collection operations must define invalidation behavior for references and iterators when the collection grows, moves or changes capacity.

## 8. Performance principles

NFS should pursue performance through predictable representation and compiler optimization rather than a heavyweight mandatory runtime.

Candidate techniques include:

- escape analysis;
- stack and inline allocation;
- Small Buffer Optimization;
- arena allocation;
- move semantics and ownership transfer;
- copy-on-write where measurement justifies it;
- allocation elision and lifetime-based reuse;
- cache-aware data layout;
- lazy allocation for rarely used storage;
- profiling-guided hot/cold data separation.

These are candidate techniques, not promises that every technique will be implemented. Each optimization must preserve language semantics and be evaluated with reproducible benchmarks.

## 9. OCC architecture and execution

NFS should be integrated into OCC without coupling its language definition to one compiler implementation.

The intended direction is:

- an NFS-specific lexer/parser and grammar;
- NFS-specific semantic checks where its rules differ from System;
- shared, versioned compiler infrastructure where representations and semantics genuinely match;
- an intermediate representation capable of expressing NFS dynamic values, ownership and runtime operations without loss of meaning;
- an interpreter/runtime for script execution;
- native code generation where supported;
- a documented ABI and FFI boundary for calling NEXUS System modules.

A shared IR must not erase NFS-specific semantics or weaken existing NEXUS System verification. Any common representation must preserve the required type, lifetime, ownership and source-diagnostic information.

## 10. Native interoperability

NFS should be able to call selected functions implemented in NEXUS Flow System.

A future interoperability design must define:

- stable module and symbol identity;
- calling conventions and ABI versioning;
- value and collection representation;
- ownership transfer and borrowing across the boundary;
- error propagation;
- thread-safety and shared-memory rules;
- platform and target compatibility.

Native calls must not expose unsafe System operations to NFS without an explicit, validated interface.

## 11. Platform direction

The initial language design should remain platform-independent.

Planned target directions include:

- Windows x86-64;
- Linux x86-64 and ARM64;
- macOS and supported ARM64 targets;
- Android ARM64;
- future NEXSUS architecture support, subject to its ISA and toolchain maturity.

Mobile support has two distinct goals:

1. run NFS scripts through an ARM64-compatible runtime;
2. eventually compile supported NFS programs into native ARM64 components or applications.

Android APIs, UI, sensors, camera, storage and permissions require platform-specific libraries and adapters. Their availability must be explicit rather than assumed by portable code.

## 12. Research references and design influences

NFS design research should examine, without copying any language wholesale:

- Rust: ownership, borrowing, lifetime checking and deterministic destruction;
- Zig: explicit allocator interfaces and allocation control;
- C++: RAII, move semantics and small-object/container optimizations;
- Goose: compiler-managed data-stack concepts and allocation/lifetime constraints;
- Swift: deterministic reference-counted lifetime techniques, while avoiding mandatory reference counting as the NFS default.

Benchmark claims from language projects must be treated as project-specific results, not universal performance guarantees. NFS decisions should be supported by its own tests on desktop and ARM64 targets.

## 13. Non-goals and constraints

This preliminary design does not:

- replace NEXUS Flow System or alter its current semantics;
- promise Python source compatibility;
- require a tracing garbage collector;
- require mandatory reference counting;
- require every NFS feature to be available on every platform;
- claim that an NFS compiler, interpreter, runtime or mobile toolchain already exists;
- freeze implementation details before prototypes and measurements.

## 14. Open design questions

The following require dedicated specifications and experiments:

1. Exact NFS grammar, indentation and block rules.
2. Static, dynamic or gradual type strategy.
3. Ownership and borrow-checking rules suitable for concise scripting.
4. Lifetime inference and cleanup insertion algorithm.
5. Stack/inline size thresholds and promotion representation.
6. DynamicArray growth policy and iterator/reference invalidation.
7. Map implementation, hashing and key semantics.
8. Arena nesting, escape rules and region ownership.
9. Shared data, concurrency and cycle prevention.
10. Error handling, exceptions or result-based propagation.
11. Interpreter architecture and runtime footprint.
12. NFS-to-System ABI and FFI.
13. ARM64 runtime and Android platform integration.
14. Benchmark suite, memory accounting and energy measurements.

## 15. Proposed specification roadmap

| Document | Planned subject |
|---|---|
| NFS-001 | Language preliminary design (this document) |
| NFS-002 | Grammar and syntax |
| NFS-003 | Type system and inference |
| NFS-004 | Ownership, borrowing and lifetime rules |
| NFS-005 | Hybrid memory architecture and allocation |
| NFS-006 | Array, DynamicArray, Map and String |
| NFS-007 | Functions, methods and standard library |
| NFS-008 | Error handling and async execution |
| NFS-009 | OCC frontend, IR and runtime integration |
| NFS-010 | Native interoperability and ABI |
| NFS-011 | ARM64 and Android support |
| NFS-012 | Benchmarks and conformance tests |

The OCC Micro-Linking implementation is tracked as a separate OCC linker specification, not as an NFS-only feature. The roadmap is provisional. Work should be prioritized after the existing NEXUS Flow System and OCC milestones permit a separate NFS design track.

---

## Revision history

| Revision | Status | Notes |
|---|---|---|
| 0.1 | Preliminary | Initial NFS identity, syntax direction, hybrid memory goals and platform roadmap |
| 0.2 | Preliminary | Added proposed Core Standard Library, Extended Library Set and library design rules |\n| 0.3 | Preliminary | Added central library collection and dependency-aware Micro-Linking requirements for NFS and transitive library dependencies |
| 0.4 | Preliminary | Clarified OCC/central/project library locations, assigned project and dependency management to OCM, and added the planned OCM-LIB development and publishing module |

**Current status:** Design only. Implementation decisions remain subject to dedicated specifications, prototypes, verification and benchmarks.
