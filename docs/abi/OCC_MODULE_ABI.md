# OCC Shared-Module C ABI — Draft v1

**Status:** Draft; not frozen  
**Header:** `omnicore-sdk/src/c/module/occ_module_api.h`  
**Purpose:** Common in-process ABI for independently loaded compiler-stage DLL/SO/dylib modules

## 1. Boundary rule

A module boundary carries only:
- Fixed-width scalar values.
- Pointers to caller-owned byte spans.
- Versioned ABI structs containing no compiler-internal AST, Token, ParserContext, semantic symbol, allocator or C++ object layout.

The bytes in an artifact span are a complete OIR container. A module must validate the OIR envelope, artifact kind, schema version, validity and payload before consuming it. It must not trust a host-provided kind hint in place of parsing the artifact header.

The host owns every input and output buffer. A module may allocate private working memory internally, but it must release that memory before returning. It must never return a pointer to module-owned memory or retain an input/output pointer after the call.

## 2. Exported symbol

Every module exports exactly:

`occ_get_stage_module_v1()`

It returns a pointer to a static `OccStageModuleV1` descriptor whose lifetime lasts until the library is unloaded. The host calls the module's `process` function for each job invocation.

The exported symbol uses the platform C calling convention. No C++ name mangling, exceptions, STL types or runtime-owned objects cross this boundary.

## 3. Versioning

- ABI major must match exactly.
- A module may use an ABI minor no greater than the host's supported minor.
- Every public struct begins with `struct_size`; readers must check the minimum known prefix before accessing fields.
- New fields may only be appended in a compatible minor revision. Existing field meanings and offsets must not change within a major version.
- Reserved fields and invocation flags are zero in v1.0.
- A breaking field/layout or ownership change requires a new ABI major and exported symbol.

The header is a draft implementation of these rules. Its layout and exported symbol are not frozen yet.

## 4. Module descriptor

`OccStageDescriptorV1` declares:
- ABI and module semantic versions.
- Stable module ID (zero is unassigned during the draft).
- Stable compiler stage ID.
- Accepted input artifact-kind bitmask.
- Required input artifact-kind bitmask.
- Output artifact kind.
- Minimum and maximum input count.
- Capabilities: reentrant, deterministic, partial-input aware and stateless.
- Static module name.

Artifact-kind bit N is `1ULL << N`, where N is the stable OIR artifact kind ID. The accepted mask is a set; it does not express ordering or multiplicity. A stage must validate its exact input roles and counts itself. Required kinds must all be present.

Initial parser-stage descriptor direction:
- Required: one SOURCE_UNIT and one TOKEN_STREAM.
- Optional: a DIAGNOSTICS section may be carried inside an input OIR container; it is a section type, not a standalone artifact kind.
- Output: AST.
- Partial-input support is not enabled until parser recovery semantics are explicitly tested.

## 5. Invocation and result

`OccModuleInvocationV1` contains a borrowed array of OIR byte spans, one caller-owned output buffer, its 64-bit capacity, job ID and reserved flags.

`OccModuleResultV1` reports:
- Bytes written.
- Required output capacity when the module returns NEED_OUTPUT_BUFFER.
- Diagnostic count.
- Output validity.
- Stable module-specific failure code.

Status behavior:
- `OK`: one complete VALID output artifact was written.
- `PARTIAL`: one PARTIAL artifact was written and diagnostics explain omissions/recovery.
- `NEED_OUTPUT_BUFFER`: no output bytes are committed; bytes_written is zero and required_output_capacity is set. The host may retry with a larger buffer.
- `FAILED`: no output artifact is committed.
- `CANCELLED`: the invocation was cancelled; no output artifact is committed.
- `INVALID_INVOCATION`: ABI struct sizes, pointers, counts or reserved fields are invalid.

The host must independently validate every returned OIR artifact. A module status is not a substitute for validating its output.

## 6. Concurrency and lifetime

A module may be called concurrently only if it declares REENTRANT. Stateless modules may declare STATELESS. The host must serialize calls otherwise.

Input bytes, input array and output buffer remain valid only for the duration of `process`. A module may not retain them. The host must not unload a module while calls are active.

No allocator callback is part of v1.0. This deliberately avoids cross-CRT allocation/free ownership on Windows. The module allocates and frees its internal AST, token and scratch objects within its own runtime, then writes the completed OIR container into the host's buffer.

## 7. What remains before ABI freeze

1. Assign and document stable module IDs.
2. Confirm parser invocation inputs against SOURCE_UNIT, TOKEN_STREAM and DIAGNOSTICS artifact wrappers.
3. [x] Define the stage-to-host diagnostic callback contract; output/companion artifact placement remains a separate policy decision.
4. Add a sample parser-stage shared library using this header.
5. Add dynamic load/unload tests on Windows, Linux and macOS.
6. Add ABI prefix-size, wrong-major, too-small-output and concurrent-invocation tests.
7. Review the header and this document before declaring ABI 1.0 frozen.

The draft does not yet claim that lexer, parser or semantic analysis are independent shared libraries.


## 8. Host-side draft validators

`occ_module_validate_descriptor_v1()` checks the module/descriptor size prefixes, ABI major/minor compatibility, reserved fields, process pointer, nonzero stage ID, output artifact kind, input count range, accepted/required mask consistency and module name. Module ID zero is reserved as unassigned and is rejected by the descriptor validator; the current parser and fixture modules use nonzero draft IDs.

`occ_module_validate_invocation_v1()` validates invocation/result prefixes, count and pointer consistency, zero v1 flags/reserved values, and opens every input as a complete OIR container. It derives each input kind from the OIR header, checks the accepted-kind mask, and verifies that every required kind is present. It never trusts a caller-supplied artifact-kind hint.

These are host-side validation helpers. The host dynamic loader now validates the exported module descriptor at load time, validates each invocation before dispatch, and independently reopens and validates every successful output artifact. The module must still validate stage-specific input roles, schemas and validity states.

CTest: `occ_stage_module_abi_validation_helpers` supplements the original layout/process contract test. The new fixture checks a real OIR AST container as input and rejects incompatible ABI, inconsistent masks, null bytes, nonzero input flags and missing required input.


## 8. Draft implementation status

Implemented:
- `occ_module_api.h`: fixed-width, versioned C structs, module descriptor, borrowed OIR input spans, caller-owned output buffer, status/result contract and export macro.
- `occ_module_api.c`: host-side descriptor and invocation validation. It checks ABI version/struct sizes, module/stage IDs, known artifact-kind masks, required-versus-accepted masks, capability bits, input count, each complete OIR container, validity/partial-input policy and job-ID consistency.
- `test_module_abi.c` and `test_occ_module_api.c`: descriptor, input kind, required inputs, job identity, partial input, reserved flags and output-buffer retry behavior.
- Test-only shared library `occ_test_passthrough_module`: exports `occ_get_stage_module_v1`, validates one AST artifact, and copies it into the caller's output buffer without transferring memory ownership.
- `test_dynamic_stage_module.c`: loads the shared library with LoadLibrary/GetProcAddress or dlopen/dlsym, checks the descriptor, tests NEED_OUTPUT_BUFFER retry, validates the returned OIR artifact and unloads the library.

The test-only pass-through module remains an isolated ABI fixture. The first real parser-stage shared library is documented below.

The ABI remains **Draft v1.0, not frozen**. Module IDs are test values until a central registry is assigned. Dynamic-loader CI run 41161737825 passed on Windows, Ubuntu and macOS; Ubuntu CTest 34/34, ASan/UBSan and Valgrind passed.


## 9. Module-to-host diagnostic channel (draft)

Modules that advertise `OCC_MODULE_CAP_DIAGNOSTIC_REPORTING` receive an invocation-scoped `OccModuleDiagnosticSinkV1`. They report each diagnostic synchronously through its callback. The diagnostic carries a stable code/message ID, severity, source ID, half-open byte span, start/end line and column, and length-delimited message/hint text.

Ownership and trust rules:

- The sink and callback context are created and owned by OCC for one invocation; modules must not retain either pointer after `process` returns or call it asynchronously.
- Message and hint pointers are borrowed only for the duration of the callback. OCC copies their bytes into the job-owned diagnostic collector before returning.
- The stage ID is taken from the host-created callback context, not from module data. A module cannot attribute a diagnostic to another compiler stage.
- The source span and diagnostic code are module-provided and validated by the common collector.
- The callback returns nonzero only when the diagnostic was accepted and copied. Allocation failure or invalid fields return zero.
- A module that does not advertise the capability must receive an all-zero sink. A module that advertises it must receive a structurally valid sink.
- No module chooses a filesystem path or owns the collector allocation. OCC remains responsible for checkpoint persistence.
- The diagnostic collector is job-owned and is not internally synchronized. Until a synchronized host dispatcher is added, OCC must serialize callbacks that target the same collector, even when the module itself declares REENTRANT.

The public ABI uses fixed-width 64-bit text lengths. The host bridge checks conversion to `size_t`, reserved fields, flags and pointer/length consistency before forwarding to `occ_diagnostics_add()`. The callback is synchronous and does not transfer memory ownership.

CTest coverage: the ABI contract test reports a parser-stage error with source ID, byte range `[15,16)`, line 2, columns 7–8, message and hint; it verifies that the host collector owns the copied text and assigns the stage ID. The dynamic-loader fixture also invokes the callback from the loaded shared library on the successful output-buffer retry. Malformed reserved fields and sink flags are rejected.


## 10. First real parser stage module

`omnicore-sdk/src/c/module/parser_stage_module.c` is the first production-path stage adapter. It exports the standard `occ_get_stage_module_v1` entry point and is built as `occ_parser_stage` (DLL/SO/dylib).

Input contract:

- Exactly two OIR artifacts are required, in this order: `OIR_KIND_SOURCE_UNIT`, then `OIR_KIND_TOKEN_STREAM`.
- Both artifacts must belong to the same job. Their payloads are validated before parser initialization.
- TOKEN_STREAM source ID and source length must match SOURCE_UNIT. An optional TOKEN_STREAM DIAGNOSTICS section is validated; token diagnostic IDs resolve into that section.
- Token lexemes are reconstructed as borrowed spans into the validated SOURCE_UNIT bytes. The parser context copies the source bytes and retains the filename only for the invocation lifetime.

Execution and output:

- The module calls `parser_init_source()` and `parser_attach_token_stream()`; it does not open the original source path.
- On success it builds the deterministic frontend AST index and writes a canonical `OIR_KIND_AST` artifact with the same job ID.
- If the caller's output buffer is too small, the module returns `NEED_OUTPUT_BUFFER` and the exact required capacity. The retry reparses the same immutable inputs; it does not retain cross-call state.
- Parser diagnostics are sent synchronously through the invocation diagnostic sink. Their exact token byte range and line/column are retained. Upstream lexer diagnostics remain attributed to the lexer stage and are not re-attributed by the parser module.
- On parse failure the module returns `FAILED`, `OIR_VALIDITY_NONE`, and zero output bytes. A partial AST is destroyed and never published as valid AST OIR.
- The module does not advertise reentrancy or statelessness. OCC must serialize calls to a shared job collector unless a synchronized dispatcher is used.

CTest `real_parser_stage_source_token_to_ast_module` loads the actual shared library, builds both input artifacts, exercises the output-buffer retry and validates the AST OIR envelope. It also sends invalid syntax through the same DLL and verifies the callback's exact source span `[6,7)`, line 1, columns 7–8, and absence of output.


## 11. OCC host dynamic loader and invocation gate (draft)

The host-side implementation is omnicore-sdk/src/c/module/occ_module_loader.h/.c, built as the static utility target occ_module_loader. It owns the operating-system library handle and retains the module descriptor only while that handle is open.

Load sequence:

1. Open the exact configured library path (LoadLibraryA on Windows; dlopen(RTLD_NOW | RTLD_LOCAL) on POSIX).
2. Resolve OCC_MODULE_API_SYMBOL (occ_get_stage_module_v1).
3. Call the entry point and validate the returned module/descriptor before publishing the handle to the caller.
4. On any failure, close the library and leave the host handle empty.

Invocation sequence:

1. The host supplies immutable OIR input spans, job ID, caller-owned diagnostic collector and bounded output capacity.
2. The loader initializes the invocation-scoped diagnostic sink when the descriptor advertises diagnostic reporting.
3. The common ABI validator reopens every input artifact before dispatch.
4. NEED_OUTPUT_BUFFER is accepted only with zero bytes written, OIR_VALIDITY_NONE, no failure code and a strictly larger requested capacity within the host maximum. The loader reallocates and retries at most twice.
5. OK and PARTIAL are accepted only with matching validity, nonempty bounded output, zero failure code and no residual capacity request.
6. The host independently reopens the output OIR and verifies artifact kind, producer stage ID, job ID and validity against the descriptor and result.
7. Failed calls never return an output pointer. The caller owns and frees successful output bytes.

occ_module_loader_close() unloads the shared library and clears the handle. The caller must not close a module while an invocation is active, and must serialize callbacks targeting the same unsynchronized diagnostic collector. Per-module concurrency policy and the synchronized OCC dispatcher remain open work.

CTest coverage:
- occ_dynamic_module_loader_invocation_validation_and_unload: pass-through shared library, exact output-buffer retry, diagnostic callback, missing export and missing library.
- real_parser_stage_source_token_to_ast_module: the real parser DLL is now loaded and invoked through the OCC host loader for both successful AST output and invalid-source diagnostic failure.

The loader is implemented, but main.c has not yet switched from its legacy statically linked parser path. Full CLI pipeline integration and failure-checkpoint verification remain pending. ABI v1 remains draft and is not frozen.


## 12. OCC host pipeline integration — lexer, parser and semantic DLL handoff

The OCC CLI performs a real in-memory OIR handoff through the lexer and parser shared modules:

- Source file bytes and path are serialized as a `SOURCE_UNIT` artifact.
- Frontend tokens are converted to stable OIR token IDs and byte spans, then serialized as `TOKEN_STREAM`.
- Lexer diagnostics, when present, are serialized in the token artifact's optional `DIAGNOSTICS` section. Token error records reference the diagnostic table by stable 1-based IDs.
- OCC loads `occ_parser_stage` from the executable runtime directory, invokes it through `occ_module_loader_invoke()`, and receives a validated `AST` artifact.
- The host independently validates the AST artifact, then invokes the semantic DLL with the complete AST OIR artifact. The semantic DLL emits a separately validated SEMANTIC_AST artifact.

On parser failure, the callback has already copied stage diagnostics into the job collector. OCC retains the original source context and persists the invalid-source checkpoint. The CLI integration test verifies the failure checkpoint exists and contains the exact bytes read from the fixture source file.

CI run 41183789210 passed: Windows, macOS and Ubuntu build/test; Ubuntu CTest 46/46, ASan/UBSan and Valgrind. The localized executable copy receives all three frontend stage DLLs beside it.

This is intentionally a partial pipeline migration. Lexer, parser and semantic analysis now run as independent DLL stages. OCC validates the SEMANTIC_AST result, while the legacy IR/codegen path still uses the parser AST; downstream IR lowering has not yet migrated to consume SEMANTIC_AST. Codegen still uses its legacy `codegen_run` entry point rather than `OccStageModuleV1`. The ABI remains Draft v1 and is not frozen.


## 13. Independent lexer stage module

`omnicore-sdk/src/c/module/lexer_stage_module.c` is the first stage before the parser that is built and invoked as a separate shared library. Its descriptor accepts exactly one `OIR_KIND_SOURCE_UNIT` artifact and emits `OIR_KIND_TOKEN_STREAM`.

- The module validates the source OIR envelope and SOURCE_UNIT schema before creating a memory-backed lexer context.
- It emits stable token registry IDs, source byte offsets/lengths and line/column values. TOKEN_EOF is included.
- Lexer-origin errors are recorded at `OCC_STAGE_LEXER`; each TOKEN_ERROR references its diagnostic through a 1-based ID, and the same records are serialized in an optional DIAGNOSTICS section.
- The diagnostic callback is invoked only after the caller's output buffer is large enough. A `NEED_OUTPUT_BUFFER` retry therefore cannot duplicate diagnostics in the host collector.
- The module returns a structurally valid TOKEN_STREAM artifact even when it contains lexer error tokens; downstream parser sees the diagnostic references and does not re-attribute them.

The OCC CLI loads lexer, parser and semantic modules through the host loader. The in-memory chain is SOURCE_UNIT → lexer DLL → TOKEN_STREAM → parser DLL → AST OIR → semantic DLL → SEMANTIC_AST OIR. The host still materializes the parser AST for the legacy IR/codegen path.

CTest `real_lexer_stage_source_to_token_stream_module` verifies a real DLL invocation, token/diagnostic references, exact source span, diagnostic callback and output-buffer retry. CI run 41174917131 passed on Windows, Ubuntu and macOS; CTest 40/40; Ubuntu ASan/UBSan and Valgrind passed.

The semantic stage module is now implemented and tested separately (section 14). OCC now invokes the semantic DLL after the parser handoff and independently validates its output. The legacy IR/codegen path still uses the parser AST, so consuming SEMANTIC_AST downstream is the next migration step. Codegen is not yet migrated to this ABI. ABI v1 remains draft and is not frozen.


## 14. Independent semantic analysis stage module

`omnicore-sdk/src/c/module/semantic_stage_module.c` is built as `occ_semantic_stage` and exports the common `occ_get_stage_module_v1` entry point.

Input/output contract:
- Exactly one complete, valid `OIR_KIND_AST` artifact is accepted.
- The input OIR envelope, AST payload schema, node table, graph and field schema are validated before semantic analysis.
- The module materializes an invocation-local frontend AST, builds the same canonical preorder node-ID index used by the AST writer, and attaches a resolver to the semantic analyzer.
- Semantic analysis writes only to an invocation-owned `SemanticResult`; no AST pointer, `Slot`, `SemanticContext` or allocator state crosses the module boundary.
- On success, the module writes one complete `OIR_KIND_SEMANTIC_AST` artifact, preserving the exact input AST payload and the original job ID.
- The required output size is calculated before writing. An undersized caller buffer returns `NEED_OUTPUT_BUFFER`, zero committed bytes and the required capacity. The host loader retries the immutable input without retaining module state.
- Semantic diagnostics are synchronously copied through the host-owned diagnostic sink. A semantic error publishes no valid output artifact.
- The descriptor declares deterministic execution and diagnostic reporting, but does not declare reentrancy or statelessness; the host must serialize calls to the same module instance.

CTest `real_semantic_stage_ast_to_semantic_ast_module` loads the actual shared library through `occ_module_loader`, creates a valid AST OIR fixture, exercises output-buffer retry, and independently opens and validates the resulting SEMANTIC_AST cross-table references and symbol/scope tables.

CI run 41183789210 passed on Windows, macOS and Ubuntu; Ubuntu CTest 46/46, ASan/UBSan and Valgrind passed. The module is invoked by OCC's main CLI, and its language catalog is loaded beside the DLL and released at the end of each invocation. ABI v1 remains draft and is not frozen.


## 15. Independent OIR lowering stage module

`omnicore-sdk/src/c/module/oir_lowering_stage_module.c` is built as `occ_oir_lowering_stage` (Windows DLL / Linux SO / macOS dylib).

Descriptor draft:
- Module ID: `0x00010004`.
- Stage ID: `OCC_STAGE_OIR_LOWERING = 7`.
- Input: exactly one valid `OIR_KIND_SEMANTIC_AST` artifact using the current SEMANTIC_AST schema.
- Output: `OIR_KIND_MODULE` with the OIR_MODULE 1.1 payload.
- Capabilities: reentrant, deterministic, stateless and diagnostic reporting.

Before lowering, the module validates the OIR envelope, artifact kind/schema, Semantic producer stage, validity, job ID, AST node table, semantic AST graph and cross-table references. It allocates all scratch/workspace memory per invocation; no frontend AST pointer, semantic pointer or allocator-owned object crosses the ABI. The current stage-specific AST input limit is 65,536 nodes; exceeding it fails explicitly with a diagnostic.

The module writes the OIR_MODULE payload into a temporary per-call buffer, wraps it in the standard OIR artifact container, and publishes it only after the caller's output capacity is sufficient. A too-small buffer returns `NEED_OUTPUT_BUFFER` with the exact complete artifact size and zero published bytes; the host loader retries. The stage does not retain mutable state between invocations.

CTest `semantic_ast_local_ssa_lowering` now loads the real DLL through `occ_module_loader`, forces the output-buffer retry from a 64-byte initial buffer, validates the OIR_MODULE envelope and payload for the supported scalar fixtures, and verifies malformed input is rejected. CI run `41365084763` passed on Windows, Ubuntu and macOS; Ubuntu ASan/UBSan and Valgrind passed.

**Integration boundary:** the module is independently built and tested, but `main.c` does not yet invoke it. OCC still materializes the parser AST for the legacy Codegen entry point. The next task is the host-side SEMANTIC_AST → lowering DLL → OIR_MODULE handoff; Codegen migration follows separately.

## 14. AST string-view C API boundary

The AST C API exposes `ASTStringView` through `ast_literal_string_view()`. This is a read-only, borrowed view over an AST-owned string literal payload; it is not an owning handle and does not transfer allocation responsibility.

- The returned pointer and byte length are valid only while the owning AST remains alive.
- The caller must not free or retain the pointer beyond the AST lifetime.
- A caller that needs persistence must allocate its own buffer and copy exactly `length` bytes. The copied buffer is then caller-owned and must be released by that caller using its own allocator.
- The view is pointer-plus-length, not NUL-terminated-string semantics. Embedded NUL bytes are preserved and included in `length`.
- A failed call returns zero and clears the output view when an output pointer is supplied.
- This API does not alter the stage-module ABI ownership rules: OIR artifact input/output spans remain invocation-scoped borrowed memory.

The parser regression verifies that caller source storage can be changed after `parser_init_source()`, that the AST view retains the decoded embedded-NUL payload, that invalid arguments are rejected, and that an explicit caller-owned copy remains valid after `parser_destroy()`. A separate C translation unit also consumes the public `ast.h`/`parser.h` API, copies the length-delimited payload, destroys the parser, and verifies the consumer-owned copy remains valid. CI run `49652580511` passed on Windows, Ubuntu and macOS, plus ASan/UBSan and Valgrind (5/5 jobs). This is an independent C consumer ABI-boundary test; it does not load an external DLL dynamically.
