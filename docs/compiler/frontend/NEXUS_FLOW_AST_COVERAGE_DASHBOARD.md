## Güncel Semantic checkpoint — 2026-12-10

- **SEM-010: VERIFIED** for the current C Semantic contract. Latest exact source/test head `1f0d629e2aefd94d63c23e410b51b83a75a519d1`; CI [48482008645](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/48482008645) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Control-flow acceptance matrix and deferred boundaries are recorded in `docs/SEM-010-CONTROL-FLOW.md`. Further select/scan permutations are not planned without a reproduced defect.
- `label:>` / `jump(label)` CFG edge and lexical-scope/lifetime legality remain assigned to OIR/MR-OIR-016. The `?->` catch error binding remains in SEM-011.
- This checkpoint closes SEM-010 only; SEM-011–SEM-014 and the overall Semantic release gate remain open. OIR and Codegen are not authorized by this status alone.

---

## Güncel Semantic checkpoint — 2026-12-15

- **SEM-011: VERIFIED** for the current C Semantic contract: `?-> (e)`, rules/apply/on, unroll/loop, Handler/flow, Thread module boundaries, OS/hardware-facing intrinsic shape rules and malformed Nexus AST checks. Full matrix: `docs/SEM-011-NEXUS-CONSTRUCTS.md`. Exact source/test head `1061a6785a646e9a51a4fd53167fa7afc38dd30a`; CI [49376883255](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49376883255), attempt 2 passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Semantic creates an implicit `e: any` binding only within the catch block, records its annotation, and restores any outer `e` after the catch. Regression cases cover in-block use, no leakage and outer binding visibility.
- `any` is a provisional Semantic payload type; the normative runtime error payload/ABI is not defined by this change.
- SEM-008–SEM-011 are VERIFIED for their documented supported contracts. Runtime error ABI, Thread race-freedom and OS/hardware runtime guarantees remain deferred by design. **SEM-012 — Diagnostics** is next. SEM-012–SEM-014 and the overall Semantic release gate remain open; OIR and Codegen remain gated.

---

# SEM-009 güncel doğrulama — 2026-12-01

- Son doğrulanmış kod head'i `0d852e4bcf755282aa1189bc617eb7360074454b`, exact-head GitHub Actions [46621277693](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46621277693): Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı.
- Doğrulanmış kod; tuple ownership transfer, forward relocation scope, execution-frame Halt cleanup, Zone/Area `<<` / `>>` Semantic kontrolleri, F05 domain-preserving ownership handoff, branch-merge ve relocation regresyonlarını içerir.
- **SEM-009 henüz kapalı değil.** `SEM-009-F05` için callee ownership identity ve memory-domain handoff ilk dilimi uygulanıp CI'dan geçti; bağımsız adversarial inceleme ve kalan kabul kriterleri açık. Nested tuple/computed source kapsam dışıdır. Zone/Area all-or-nothing runtime aktarımı Semantic aşamasında garanti edilmiş değildir.
- `m:` MUST sözleşmesi `LANG-MUST-001` olarak Semantic planına kaydedildi; SEM-009 kapandıktan sonra ele alınacak.

---

# NEXUS Flow — 8 Başlıkta Syntax → AST → Verifier Durum Tablosu


### Imported library symbol lookup — SEM-001 closure (2026-11-20)

- Semantic consumes the attached `OccSemanticImportEnvironment` for qualified function calls through import aliases and namespace selectors.
- The resolver enforces PUBLIC/EXPORTED visibility, rejects missing/ambiguous/non-function symbols, validates imported return/parameter type metadata and parameter ordinal integrity, and reuses the local call-argument validator without inserting imported symbols into local Slot storage.
- Direct Semantic regressions cover alias and namespace calls, named arguments, wrong argument types/counts, missing and non-public exports, local selector collisions, unsafe reference returns, duplicate aliases, duplicate namespaces and alias/namespace cross-collisions.
- A real Semantic Stage DLL regression now passes a Parser-produced AST containing `m.add(10, 20)` together with verified OIR import-manifest and Module Interface artifacts. The DLL must emit a valid Semantic AST artifact with no diagnostics.
- Exact-head CI for commit `0b4c699ffdca4ba80ac11327800e1de7d1b681a8`, run [44654022127](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44654022127), passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; platform CTest suites passed 74/74.
- Imported value/nominal-type closure remains assigned to SEM-003; imported default/variadic signature metadata remains assigned to SEM-007. Semantic import lookup exposes declarations only through resolved alias/namespace selectors; no implicit unqualified symbol injection is performed.
- Status: **SEM-001 VERIFIED**. Next package: **SEM-002 — Declarations and binding rules**. OIR and Verifier remain gated by the full Semantic plan.
## Semantic audit note — `exf` declaration order (2026-11-19)

- `exf` semicolon declarations parse as `AST_EXTERN_DECL`; legacy body form remains supported.
- Semantic processes extern/function declarations in the shared declaration path; call lookup uses `find_slot()`.
- Top-level declarations are traversed sequentially; no general top-level callable predeclare pass was identified in this source review. Therefore declaration-before-use is likely required, but still awaits test execution.
- Regression added: call an extern symbol before its later `exf` declaration and expect a Semantic error. Commit `b564e10f2faf36488d5beb52fa585da43e428532`.
- Validation state: **CI/runtime pending**; not marked complete.

# NEXUS Flow — 8 Başlıkta Syntax → AST → Verifier Durum Tablosu

**Dal:** `refactor/c-core-roadmap`  
**Semantic görev planı:** [SEMANTIC_COMPLETION_PLAN.md](../../semantic/SEMANTIC_COMPLETION_PLAN.md)  
**Güncelleme:** 2026-11-20  
**Amaç:** Dil referansında kayıtlı syntax yapılarını sekiz başlıkta görünür kılmak; her yapının Lexer, Parser, AST/Codec, Semantic, OIR Lowering ve bağımsız Verifier aşamalarında nerede olduğunu göstermek.

> Bu belge bir tamamlanma ilanı değildir. Durumlar aktif C dalındaki syntax referansı, syntax/AST matrisi, AST düğüm envanteri, OIR kayıtları, ilerleme kaydı ve mevcut test kanıtları birlikte değerlendirilerek verilmiştir. Bir aşamanın tamamlanması sonraki aşamaları otomatik olarak tamamlamaz.

## Durum anahtarı

| İşaret | Anlamı |
|---|---|
| ✓ | Bu satır/aşama için uygulama ve ilgili test kanıtı var |
| ~ | Kısmi; eksik kural, test, lowering veya entegrasyon var |
| ? | Satır bazında doğrulanmamış; tamamlanmış sayılmaz |
| D | Tasarım gereği ertelendi; aktif runtime syntax olarak sayılmaz |
| X | Core Parser tarafından açıkça desteklenmiyor/reddediliyor |
| — | Bu aşama için uygulanamaz |

**Sütunlar:** L = Lexer, P = Parser, A = AST payload + lifecycle + codec, S = Semantic, O = OIR lowering, V = bağımsız OIR Verifier.  
**Önemli:** Verifier ham AST almaz. AST'den Semantic AST'ye, oradan OIR'a indirgenen yürütülebilir davranışı doğrular. Bu nedenle O sütunu kapanmadan V sütunu da o syntax özelliği için kapanmış sayılamaz.

## Semantic CI triage — nullable inferred type name — 2026-11-19

- Historical green checkpoint below remains valid only for commit `3e15b23cef36fccb713b629738a48bd7138c77d6` / run `44415847403`; it is not the current branch-head status.
- Later run `44426912953` failed all five jobs. The concrete crash was `strcmp(declared_slot->type_name, "tuple")` with a null `type_name` at `semantic.c:6341`; it was not an initializer-pointer dereference. The failure appeared in Semantic OOM fault injection and persistent SemanticResult integration, with six Ubuntu CTest failures.
- Fix commits on `refactor/c-core-roadmap`: `5feba0fe9436333c2463a18f613ca87a7220e5ac` adds the null guard; `22c5ec7930461ab6e3dbcfdc87817c4f19761f7d` includes inferred `AST_TUPLE` initializers in safe-reference container checks; `650097083aae1ebf567316f4d7c84ee3e3abea90` adds a regression for `v:items = (&owner, 1)`.
- Existing regression coverage remains: `test_semantic_result_integration.c::test_immutable_vs_compile_time_constant_flags` and `test_semantic_oom.c::check_allocation_failures`.
- **Verification state: pending.** The new exact-head CI result has not yet been confirmed. No Semantic completion status is advanced based on these commits alone.

## CI verification checkpoint — 2026-11-19

- Branch: `refactor/c-core-roadmap`
- Verified commit: `3e15b23cef36fccb713b629738a48bd7138c77d6`
- GitHub Actions run: `44415847403`
- Result: all five jobs passed — Ubuntu build/tests, Windows build/tests, macOS build/tests, ASan/UBSan and Valgrind.
- CTest result: 73/73 passed on the Ubuntu test job.
- This checkpoint verifies the current pointer/reference, callback nullability, container-storage rejection and control-flow initialization regressions. It does not close the remaining Semantic rows, OIR or Verifier work.

## Group / method Semantic closure — 2026-11-12

- Group method integrity, public alias and implementation-symbol uniqueness, Group-bound nominal type visibility, inferred/explicit `self`, static/instance dispatch and external-scope Group-qualified calls are covered by source and malformed-AST regressions.
- Instance receivers are implicit: callers cannot supply `self`; remaining positional/named arguments are matched against explicit parameters, with excess, unknown, duplicate and positionally conflicting arguments rejected. Static methods require Group/type-qualified calls; instance methods require an instance receiver.
- Duplicate public names reject overloads; method implementation symbols cannot be shared by aliases or collide with direct Group functions. The normative syntax reference documents this contract.
- GitHub Actions run [43305008261](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43305008261) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Group / method Semantic is closed; OIR lowering and independent Verifier remain open.

## Ownership / Handler / Halt design checkpoint — 2026-11-12

- The user approved a single-owner, explicit-transfer ownership model with lexical lifetimes. `copy(value)` is the explicit copy operation; moved-from names become invalid.
- `&T` is the shared immutable borrow design; `&mut T` is the exclusive mutable borrow design, but the current Parser does not yet accept `&mut T`. Raw `*T` remains outside automatic borrow/lifetime guarantees.
- Handler tables `(h)` belong to their defining block. Fresh tables are created by `(h) <- expression`; the expression may be a direct value (for example, a string literal whose address is held by the table). `(h) -> ...` passes an active table into a processing flow; the target is not restricted to a lambda. Valid target spellings may include a function/call expression such as `(hand) -> process(hand)` and a block-bearing callable form such as `(hand) -> process(hand) { ... }`; `(hand) -> f:(hand) { ... }` is another possible spelling, not a mandatory grammar shape. `_>` is a forward relocation: it routes data and ownership from a source handler to a target handler declared later in source order and in another scope. At the target's own code position, the activated target table is passed onward to its processing target; it does not evaluate a second source-producing `<- expression`. `_>` does not jump execution or run the target scope early. Parser regression `test_handler_capture_string_and_call_flow_ast` covers direct string capture, a plain function-call target, a function-call target with an attached ordinary block, and AST serialize/deserialize preservation of that block. `ASTNexusFlow` exposes `target_block` as an alias of the legacy optional serialized block slot, keeping processing blocks distinct in the API from catch blocks without changing the serialized layout. GitHub Actions run [43320604680](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43320604680) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan and Valgrind). Parser regression coverage for capture, call targets, attached processing blocks and AST codec round-trip is verified. Semantic ownership and forward target resolution remain open; this does not close Handler Semantic.
- Both `?;` and block-end `}?;` are defined as global active-resource Halt forms for the current execution context. Their difference is syntactic placement, not cleanup scope.
- The normative syntax reference records these decisions, fresh-table creation, processing-flow activation, and a forward cross-scope relocation example. This is a design/documentation checkpoint only: forward target resolution, Semantic ownership/borrow tracking, Halt control-flow effects, OIR metadata/lowering and independent Verifier checks remain open. No dashboard completion mark is granted.
- Pointer/reference regression fixture was corrected to avoid unsupported `&*T` syntax. GitHub Actions run [43309269784](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43309269784) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. This verifies the corrected type-compatibility fixtures, not ownership/lifetime Semantic completion.

## Relocation Semantic checkpoint — 2026-11-15

- Added `Slot.is_moved` ownership state and negative regression cases for use-after-move, source==destination, unknown target and type mismatch. Initial implementation placed transfer handling in `AST_BINARY_EXPR`, but Parser emits `AST_RELOCATE`; CI exposed the mismatch (use-after-move expected 1 diagnostic, got 0).
- Corrected ownership transfer to the actual `AST_RELOCATE` Semantic branch, added a valid relocation regression, and suppressed duplicate diagnostics when an operand is unresolved. GitHub Actions run [43644983426](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43644983426) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan and Valgrind). Variable-level relocation tests are now verified; this is **not** full ownership completion. Forward `(h) _> (hand)` Handler target pre-resolution, branch/loop route validation, borrow/lifetime, and cleanup remain open.
- Commits: `7568545c425e588806db4f8164e9ca038fa87f1d`, `3cd9803991e02e80c785d52d5411c1a80149ab4c`, `b82c12f65eb0e4d3f5f965491d6e5c38b480e3c9`, `90ccc4633fbfac2d9d313dffdf2c3586edd1752e`.
- Latest branch-head verification: GitHub Actions run [43645518307](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43645518307) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan and Valgrind), including the valid destination-read and double-move regressions. Variable-level relocation is CI-verified; the broader ownership/Handler Semantic row remains open.
## Function default-parameter Semantic checkpoint — 2026-11-15

- Function signature registration now distinguishes total fixed parameters from required parameters. Default initializers must form a trailing suffix; required parameters after a default are diagnosed. Call arity accepts omission only for that suffix while still checking explicitly supplied arguments.
- Regression cases cover omitted and explicit defaults, missing required arguments and invalid required-after-default order. The normative syntax reference now records this contract; default-expression synthesis at call sites remains OIR/lowering work.
- Implementation commits: `b61c3f90644b4db697924fc143f3d15064ed47ff`, `92c299d5b3a5115743e07a7f4f401ad6f6d9be98`, `becad7d3cdc2a499cade70907d576f9c3701dc62`; tests: `28a8549b9bd7dda7bdf98199ea93fb928b16a5ae`.
- CI run 43642220852: Ubuntu, Windows, macOS and ASan/UBSan green; Valgrind still running. Dashboard Semantic cell is not marked complete until the run is fully green.
## Handler Semantic source-binding checkpoint — 2026-11-15

- Handler capture now evaluates its source expression before introducing the destination symbol, preventing self-capture from resolving to the newly created, uninitialized Handler.
- Capture slots now retain the source expression's inferred type instead of being registered as untyped. Added Semantic regressions for captured-string type preservation, self-capture rejection and duplicate Handler declarations.
- Commits: `62812e3866906813aa0591cd84f2157dd4af08eb` (Semantic implementation), `8dcb417a4c41ff4aa3addf714e50d31bb7f6e736` (fixture escaping fix; tests included).
- GitHub Actions run [43642004210](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43642004210) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan and Valgrind). The capture-binding regressions are verified. This is a narrow capture-binding improvement, not ownership/move/lifetime completion; Handler Semantic remains open.
## Thread module boundary checkpoint — 2026-11-12

- `spawn`, `listen`, `send`, `receive` and `done` now parse as ordinary identifier callees and produce generic `AST_FUNC_CALL` nodes; their runtime/API semantics belong to the Thread library.
- Core Semantic no longer assigns Thread-specific intrinsic identity or scheduler/IPC/lifetime behavior. Legacy serialized `AST_SPAWN`, `AST_SEND`, `AST_RECEIVE`, `AST_DONE` tags are retained for codec compatibility and traversed without new Thread rules; legacy `AST_LISTEN` is rejected rather than treated as an active core construct.
- The old `!(listen): ...` special form is no longer part of the active Parser grammar; use `listen(...)` from the Thread module.
- `AST_THREAD_BLOCK` is core syntax for a complete named payload. Core validates its structure, uniqueness and isolated lexical scope; Semantic collects only explicit copy(...) captures and marks their identifier annotations; direct outer-variable access is rejected. Core does not create or schedule a thread.
- Parser/Semantic regression fixture covers all five ordinary API call spellings and legacy AST_LISTEN rejection. Tests are committed but not executed here; CI remains unverified.

## OS / Thread / I/O intrinsic identity checkpoint — 2026-11-12

- `echo` remains a Core/OS intrinsic identity check. `spawn`, `listen`, `send`, `receive` and `done` are generic Thread module calls; Core does not impose their module signatures or runtime identity rules.
- `prnt`, `prmt`, `write`, `fwrite` use their existing exact AST callee-name validation; malformed/missing/non-identifier callees produce Semantic diagnostics.
- `intr` is also mapped to its exact intrinsic AST callee name; direct AST regression coverage includes the `AST_INTR` tag.
- Direct AST fixtures cover all four accepted identities and a mismatched `fwrite` callee; existing `echo` source fixture remains.
- This validates only front-end AST identity. It does not impose I/O provider, stream, device, file-system, or Thread runtime behavior.
- Tests are committed but not executed in this GitHub workspace; CI status must be checked independently.

## IRQ / register intrinsic audit — 2026-11-12

| AST intrinsic | Semantic signature checkpoint | Tests | Remaining |
|---|:---:|:---:|---|
| `AST_IRQ` / `irq(number, handler)` | ✓ | ✓ | target IRQ range, privilege, handler ABI/callable resolution |\n| `AST_INTR` / `intr(number)` | ✓ | ✓ | target interrupt range and privilege semantics |
| `AST_REG` / `reg(r/w,...)` | ✓ | ✓ | architecture register whitelist, read/write availability, privilege and width |
| Intrinsic callee identity (`irq`, `reg`) | ✓ | ✓ | generic malformed AST argument payload audit remains |

## Semantic intrinsic signature audit — 2026-11-12

Intrinsic signature checks and parser-source regression fixtures have been added for the following subset. This is a focused audit checkpoint, not completion of intrinsic semantics; hardware effects, target capability, privilege, memory safety and lowering remain open.

| Intrinsic family | Structural/signature checks | Regression cases | Remaining |
|---|:---:|:---:|---|
| `addr`, `len`, `peek`, `poke` | ✓ | ✓ | pointer validity/lifetime, bounds/alignment, access width/effects |
| `inb`, `outb` | ✓ | ✓ | target capability, privilege and port width |
| `area`, `zone`, `free` | ✓ | ✓ | ownership/region lifetime, allocation failure, target mapping |
| Intrinsic AST direct malformed fixtures | ✓ | ✓ | Missing/wrong callee identifier regression ✓; null argument and named-arg payload audit remains |

## AST structural audit checkpoint — 2026-11-11

A direct source comparison found **108/108 unique AST tags** with explicit dispatch in the factory-size table, destructor, printer, serializer, deserializer and graph validator. The all-tag codec fixture iterates through the current final tag, `AST_TYPE_EXPR`. This is a structural/lifecycle closure only: it does not imply that all 108 tags are active Parser productions, semantically complete, lowerable to OIR or covered by Verifier.

Parser source spans are stored on AST nodes, validated and serialized. Parser stamping exists across the main production families, but the production-by-production assertion matrix is still open; OIR optional source-span TLVs are also open.

## 1. Bildirimler ve tür sistemi

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| Program ve blok | `AST_PROGRAM`, `AST_BLOCK` | ✓ | ✓ | ✓ | ✓ | ~ | ~ | Program declaration chain için AST graph/codec doğrulaması, `no:osmodule` policy/span ve ortak node source-span codec round-trip; OIR span metadata ayrı aşamada |
| Değişken `v:`, sabit `c:` | `AST_VAR_DECL` | ✓ | ✓ | ✓ | ✓ | ~ | ~ | `c:` compile-time initializer; `v:` inference, declared-type compatibility, inline array/vector, recursive type validation and extended numeric primitive recognition Semantic ✓; inline_type/type_expr payload round-trip ve ortak source-span codec açık |
| Immutable `m:` | `AST_MUST_DECL` (103) | ✓ | ✓ | ✓ | ✓ | D | — | Derleme zamanı/sabit değer sınırları; runtime lowering gerektirmeyen karar korunmalı |
| NewType `nt:` | `AST_NEWTYPE_DECL` | ✓ | ✓ | ✓ | ✓ | ? | ? | Nominal type identity, alias-chain target validation, assignment/call/return compatibility ve recursive target validation Semantic ✓; target_type_expr payload round-trip ve OIR/Verifier açık |
| Struct / packed Struct | `AST_STRUCT_DECL` | ✓ | ✓ | ✓ | ✓ | ? | ? | Name/duplicate field/type/visibility/export/packed metadata Semantic ✓; ordered field payload round-trip, physical layout and lowering açık |
| Struct literal | `AST_STRUCT_LITERAL`, `AST_STRUCT_FIELD_INIT` (106–107) | ✓ | ✓ | ✓ | ✓ | ~ | ~ | Instance initialization/layout lowering ve Verifier invariant'ları |
| Enum / variant / payload | `AST_ENUM_DECL`, `AST_ENUM_VARIANT` | ✓ | ✓ | ✓ | ✓ | ? | ? | Variant/payload validation, recursive payload type checks, constructor resolution/argument binding, scan payload binding/exhaustiveness and signed-i64 discriminants covered by Semantic regressions; full CI verified; OIR/Verifier enum representation remains open |
| Union | `AST_UNION_DECL` | ✓ | ✓ | ✓ | ✓ | ? | ? | C-like shared-storage contract: no active-member tracking; cross-member reads are permitted as target-ABI-dependent reinterpretation; field/type/member diagnostics and regression fixtures pass full CI; union layout/ABI and OIR lowering remain open |
| Group / method | `AST_GROUP_DECL`, `AST_METHOD` | ✓ | ✓ | ✓ | ✓ | ? | ? | Public alias/implementation uniqueness, Group-bound nominal type visibility, inferred/explicit `self`, static/instance dispatch, implicit receiver exclusion, positional/named/default/variadic binding, receiver visibility/type/order and malformed AST validation have positive/negative regressions. Required named parameters are checked by binding, not argument count alone. Overload is unsupported by unique-public-name contract. OIR/Verifier remain separate. |
| Pointer / reference `*T`, `**T`, `&T`, `&mut T` | Type-name string + SemanticResult type layers | ✓ | ✓ | ✓ | ✓ | ? | ? | Semantic contract complete with conservative boundaries: projection-aware struct/index/union borrow, call-temporary borrow, direct function/Group and known named-callback parameter-origin returns, parameter/global lifetime anchors, longer-lived escape rejection, definite initialization and control-flow merges. Local alias/computed/unknown callback return origins and aggregate/Map/Vec/tuple/any safe-reference storage and any/raw-pointer-to-safe-reference casts are rejected fail-closed. No explicit lifetime-extension syntax exists. Raw pointers are explicitly unsafe and provide no alias/bounds/non-null guarantee. Target ABI and OIR remain later stages. |
| Implicit type variable `t` | Type-name string / `AST_TYPE_EXPR` | ✓ | ✓ | ✓ | ✓ | D | — | Per-call repeated `t` inference and consistent return substitution work for standalone, raw-pointer `*t`, safe-reference `&t`, array element and nested callback signatures; conflicting nested arguments are rejected. Generic Map/Vec element types and trait/constraint syntax are not part of the current language contract; broader generic scopes remain deferred. |
| Map | Adlandırılmış type-name | ✓ | ✓ | ✓ | ✓ | ? | ? | Static Semantic contract: indexed read yields `any`, heterogeneous values accepted, string/numeric keys and Map parameters tested, writes through constant Map binding rejected; safe references cannot be stored through Map/Vec/any member/index targets without element-level provenance. Key whitelist is explicit: numeric scalar, str, char, bool, enum and scalar NewType keys; aggregate, pointer/reference, null and any keys are rejected. Generic `map<K,V>` is not part of the language contract; heterogeneous values remain `any`. Runtime storage/ownership/copy and OIR/Verifier remain open |
| Vec / SIMD `Vec2`, `Vec3`, `Vec4` | Adlandırılmış type-name | ✓ | ✓ | ✓ | ✓ | ? | ? | Fixed dimensions, numeric initializer components, component-wise `+`, `-`, `*`, `/`, `%`, `^^`, unary `-`, and same-dimension `+=`, `-=`, `*=`, `/=` are covered; scalar mixing, dimension mismatch and invalid compound combinations are rejected. CI run [43650721958](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43650721958) passed 5/5. OIR/SIMD backend representation and lowering remain open |

## 2. Fonksiyonlar, callback'ler ve modüller

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| Fonksiyon `f:name(...)` | `AST_FUNC_DECL` | ✓ | ✓ | ✓ | ✓ | ~ | ~ | Function parameters, inferred default parameter types, variadic tail, exact call signatures, return type checks and all-path return analysis are Semantic-complete. All-path termination covers blocks, if/else, select/default, scan/else and proven infinite loops. Calling-convention, target ABI and OIR lowering remain open. |
| Extern `exf:` | `AST_EXTERN_DECL` | ✓ | ✓ | ✓ | ✓ | ? | ? | External signature, symbol/linkname ve calling convention |
| Lambda / anonymous function | `AST_LAMBDA` (94) | ✓ | ✓ | ✓ | ✓ | ~ | ? | Direct invocation, explicit value/reference capture, capture lifetime/escape checks and argument/default validation are Semantic-complete. First-class callable closure values, ownership capture and runtime closure conversion are explicitly deferred; OIR/Codegen closure ABI remains open. |
| Callback/function type `f:(...)!R` | `AST_TYPE_EXPR` (108) ve recursive type payload | ✓ | ✓ | ✓ | ✓ | ? | ? | Direct callback parameter and NewType alias arity/named/type/variadic/return validation; nullability and flow refinement; exact named-function assignment/reassignment signature matching; recursive nested callback type-variable unification; named-function reference-return origin propagation across copies and conservative if/loop/select/scan merges. Unknown/rebound callback targets and lambda/closure assignment are fail-closed; target function-pointer ABI/OIR remains open. |
| Variadic parameter `...` | `AST_VARIADIC_PARAM` (101) | ✓ | ✓ | ✓ | ✓ | D | — | Final-position/arity and call validation complete. Safe references and values containing them are rejected in untyped variadic tails; explicitly managed raw pointers remain permitted. Positive/negative direct-function and Group-method regressions pass. Default promotions/calling convention/ABI lowering belong to OIR/Codegen. |
| Named argument | `AST_NAMED_ARG` (102) | ✓ | ✓ | ✓ | ✓ | D | — | Parameter-name binding, required-parameter presence, positional/named collisions, callback and Group method dispatch, type validation covered. Duplicate named labels and positional-after-named are rejected by Parser. Default/variadic interaction tested. OIR argument materialization remains open. |
| Default parameter | `AST_VAR_DECL.initializer` | ✓ | ✓ | ✓ | ✓ | ? | ? | Default initializer determines inferred parameter type; call-site positional/named values are checked against that inferred type. Required parameters cannot be skipped by supplying only a later named optional parameter. Explicit type plus default initializer is not currently grammar; default injection/lowering remains OIR/Codegen. |
| Fonksiyon çağrısı | `AST_FUNC_CALL` | ✓ | ✓ | ✓ | ✓ | ? | ? | Direct function, Group method and callback target resolution; exact arity/required named binding; argument type and variadic safety; return type substitution and reference-origin propagation validated. Overload resolution is not part of the current unique-name contract. OIR call ABI/lowering and Verifier call invariants remain open. |
| Module import `use` / alias / dotted path | `AST_USE` | ✓ | ✓ | ✓ | ~ | D | — | Arama sırası, module resolution, import graph ve diagnostics |
| Link directive / external symbol metadata | Mevcut directive/extern alanları | ✓ | ✓ | ✓ | ~ | ? | ? | EXTERN linkname string ve AST payload round-trip; build/link integration AST dışı sorumluluk |

## 3. İfadeler, operatörler ve temel değerler

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| Sayı/string/char/bool/null literal | `AST_LITERAL` | ✓ | ✓ | ✓ | ~ | ~ | ~ | Numeric primitive type set now includes i128/u128/f128/d128; overflow/conversion, null compatibility and literal suffix/inference edge cases remain |
| Identifier / symbol reference | `AST_IDENTIFIER` | ✓ | ✓ | ✓ | ~ | ~ | ~ | Symbol resolution ve Semantic use-site ilişkileri |
| Unary / postfix (`!`, `~`, `++`, `--`) | `AST_UNARY_EXPR`, `AST_POSTFIX_EXPR` | ✓ | ✓ | ✓ | ~ | ? | ? | Parser fixture verifies postfix `++` / `--`, exact spans and rejects non-normative prefix forms; lvalue, operand type, side effect ve lowering remain later-stage work |
| Arithmetic `+ - * / % ^^ ` | `AST_BINARY_EXPR` | ✓ | ✓ | ✓ | ~ | ~ | ~ | Promotion, overflow, divide-by-zero ve power opcode/lowering |
| Compare/equality | `AST_BINARY_EXPR` | ✓ | ✓ | ✓ | ~ | ~ | ~ | Parser fixtures verify relational `>=` / `<=`, equality `==`, `!=`, `===`, `==!`, unary `!` / `~` and exact expression spans; type rules and lowering remain later-stage work |
| Logical `&& \|\|` | `AST_BINARY_EXPR` | ✓ | ✓ | ✓ | ✓ | ~ | ~ | Short-circuit CFG/lowering ve verifier CFG invariants |
| Bitwise `&, \|, ^, ~`|.. | ✓ | ✓ | ✓ | ~ | ~ | ~ | Width/promotion ve tüm operand kombinasyonları |
| Shift `<<< >>>` | `AST_BINARY_EXPR`; OIR 26/27 | ✓ | ✓ | ✓ | ~ | ~ | ✓ | Scalar lowering sınırlarını genişlet; negatif dinamik count trap ve genişlik kuralları |
| Assignment / compound assignment | `AST_ASSIGNMENT` | ✓ | ✓ | ✓ | ~ | ~ | ~ | Lvalue, compound equivalence, mutation effects ve opcode lowering |
| String append `.=` | `AST_ASSIGNMENT` | ✓ | ✓ | ✓ | ~ | ? | ? | AST_ASSIGNMENT operator token `.=` round-trip; Semantic string type ve runtime concat açık |
| Cast | `AST_CAST` | ✓ | ✓ | ✓ | ~ | ? | ? | Conversion legality, truncation/sign/float behavior ve lowering |
| Tuple | `AST_TUPLE` | ✓ | ✓ | ✓ | ? | ? | ? | Tuple type, destructuring, member/index ve lowering |
| Member access | `AST_MEMBER_ACCESS` | ✓ | ✓ | ✓ | ~ | ? | ? | Field/method resolution, visibility ve address/value category |
| Function/member call | `AST_FUNC_CALL` + member target | ✓ | ✓ | ✓ | ~ | ? | ? | Receiver, dispatch ve call ABI |
| Range `..` | `AST_BINARY_EXPR(TOKEN_RANGE)` | ✓ | ✓ | ✓ | ~ | ? | ? | Inclusive endpoint type, iteration semantics ve loop lowering |

## 4. Diziler, aggregate erişimi ve bellek işlemleri

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| Array literal `[a,b]` / nested / empty | `AST_ARRAY_LITERAL` (97) | ✓ | ✓ | ✓ | ~ | ? | ? | Aggregate allocation/value representation ve executable lowering |
| Array type `T[]`, `T[n]`, `T[m][n]` | `AST_ARRAY_TYPE` (98), `AST_ARRAY_DIMENSION` (99), `AST_TYPE_EXPR` (108) | ✓ | ✓ | ✓ | ~ | ? | ? | Type compatibility tamamlanmış dilimlerinin lowering'i ve bounds/runtime layout |
| Array index / indexed assignment | `AST_INDEX_ACCESS` (21) | ✓ | ✓ | ✓ | ✓ | ? | ? | Bounds check, multidimensional flattening, load/store lowering |
| Struct field initialization/access | Struct literal + Semantic field relation | ✓ | ✓ | ✓ | ✓ | ~ | ~ | Aggregate instance layout, field address/value ve Verifier checks |
| Address/length `addr`, `len` | `AST_ADDR`, `AST_LEN` | ✓ | ✓ | ✓ | ~ | ? | ? | Signature checks/tests ✓; pointer lifetime ve lowering açık |
| Memory access `peek`, `poke` | `AST_PEEK`, `AST_POKE` | ✓ | ✓ | ✓ | ~ | ? | ? | Arity/type tests ✓; width, alignment, bounds ve target effects açık |
| Map / Vec indexing and operations | Generic member/index representation | ✓ | ✓ | ✓ | ✓ | ? | ? | Map key whitelist/read/write typing and Vec2/Vec3/Vec4 scalar index typing, integer-index checks and constant bounds are Semantic-tested; dynamic vector bounds checks and storage/lowering remain OIR/runtime responsibilities |
| Packed bit storage `bit`, width-qualified bit/byte types | Scalar/array type payloads | ✓ | ✓ | ✓ | ~ | ~ | ~ | bit/byte width type strings round-trip; packed indexing, LSB-first bounds/read-modify-write ve OIR contract açık |

## 5. Kontrol akışı, döngüler ve fonksiyon çıkışı

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| `if / elsif / els` | `AST_IF` (24) | ✓ | ✓ | ✓ | ~ | ~ | ~ | Chain canonicalization, scope/condition typing ve CFG round-trip |
| Unified `loop` (range/count/foreach/conditional/infinite) | `AST_LOOP` (25) | ✓ | ✓ | ✓ | ~ | ? | ? | Bound validation, iteration semantics ve CFG lowering |
| `unroll` | `AST_UNROLL` (96) | ✓ | ✓ | ✓ | ~ | ? | ? | Compile-time count, legality ve canonical loop lowering |
| `break / continue` | `AST_BREAK`, `AST_CONTINUE` | ✓ | ✓ | ✓ | ? | ? | ? | Loop target resolution ve CFG edge generation |
| Return `ret` | `AST_RETURN` (26) | ✓ | ✓ | ✓ | ~ | ~ | ~ | Return type, all-path return ve terminator contract |
| Conditional control `(cond) ? action [: alternative]` | Canonical `AST_IF` | ✓ | ✓ | ✓ | ~ | ~ | ~ | Parser follows normative `?` grammar for control-transfer, expression and block arms; `->` remains data Flow pipe; loop context, action legality ve round-trip remain later-stage work |
| Labels / jump `label:>`, `?>(label)`, `jump(label)` | `AST_NEXUS_LABEL`, `AST_NEXUS_JUMP` | ✓ | ✓ | ✓ | ~ | ? | ? | Label identity/scope, duplicate/missing target ve CFG lowering |
| Global Halt `?;` | `AST_NEXUS_HALT` | ✓ | ✓ | ✓ | ? | ? | ? | Global active-resource cleanup, defer ordering and terminal CFG behavior |
| Block-end global Halt `}?;` | `AST_BLOCK_HALT` (100) | ✓ | ✓ | ✓ | ? | ? | ? | Parser requires block-end placement; Semantic global cleanup effect, defer ordering, OIR cleanup lowering and Verifier invariants remain open |
| `defer` | `AST_DEFER` (69) | ✓ | ✓ | ✓ | ? | ? | ? | Scope exit ordering, unwind and cleanup lowering |
| `panic(...)` | `AST_PANIC` (39) | ✓ | ✓ | ✓ | ~ | ? | ? | Message restriction tests, trap/abort semantics ve lowering |

## 6. Pattern matching ve rule engine

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| `select` / arms | `AST_SELECT`, `AST_SELECT_ARM` (81–82) | ✓ | ✓ | ✓ | ~ | ? | ? | Subject expression type now propagates into arm bindings; closed-enum constructor/type resolution, exhaustiveness ve lowering |
| `scan` / arms | `AST_SCAN`, `AST_SCAN_ARM` (83–84) | ✓ | ✓ | ✓ | ~ | ? | ? | Enum constructor lookup, payload binding types/arity and invalid bare payload variant checks ✓; duplicate arm detection, exhaustiveness and non-enum structural patterns open |
| Pattern binding | `AST_PATTERN_BINDING` (85) | ✓ | ✓ | ✓ | ~ | ? | ? | Enum payload field type propagation and bare no-payload variant tags ✓; duplicate pattern binding and binding lifetime constraints open |
| Constructor pattern | `AST_PATTERN_CONSTRUCTOR` (86) | ✓ | ✓ | ✓ | ~ | ? | ? | Enum/variant identity, positional payload arity/type validation and typed binding ✓; duplicate coverage, exhaustive scan and constructor expression validation open |
| `when` guard | Arm body içindeki canonical `AST_IF` | ✓ | ✓ | ✓ | ~ | ? | ? | Pattern binding type inference ve guard evaluation lowering |
| Ruleset / barrier / trigger / always / default | `AST_RULESET_DECL` + rule nodes (87–91) | ✓ | ✓ | ✓ | ~ | ? | ? | Ordering, termination, effects, event dispatch ve lowering |
| Rule application `apply` | `AST_APPLY_RULES` (92) | ✓ | ✓ | ✓ | ~ | ? | ? | Active apply context, injected effects ve lowering |
| `on` blocks | `AST_ON_BLOCK` (93) | ✓ | ✓ | ✓ | ~ | ? | ? | Active apply context, trigger dispatch ve effects |

## 7. Nexus Flow, ownership, memory, I/O ve intrinsics

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| Flow pipe / zone operators `-> >> <<` and catch/fallback/ignore | `AST_NEXUS_FLOW`, `AST_NEXUS_PIPE` | ✓ | ✓ | ✓ | ~ | ? | ? | Parser fixtures verify `<<` / `>>` distinct from numeric `<<<` / `>>>`, `?->` / `?=>` / `!->`, `(e)` binding and catch-block spans; obsolete `=?>` / `<--` forms are rejected; pipe/zone semantics and execution lowering remain later-stage work |
| Handler capture `(h)<-expr` | `AST_NEXUS_CAPTURE` | ✓ | ✓ | ✓ | ~ | ? | ? | Occupancy, ownership, move/copy and lifetime |
| Relocate `_>` | `AST_RELOCATE` (95) | ✓ | ✓ | ✓ | ~ | ? | ? | Source invalidation, destination initialization and explicit move effect |
| Legacy unpack spelling `...>` | Reserved `AST_UNPACK` (38); no active production | ✓ (legacy token) | X | ✓ (reserved codec tag) | D | D | — | Infix operator is rejected by Core Parser. When needed, expose decoding as an ordinary `coremodule.unpack(data)` function after its input/output and error contract is specified; file I/O and normalization remain separate operations |
| `area / zone` | `AST_AREA`, `AST_ZONE` | ✓ | ✓ | ✓ | ~ | ? | ? | Size checks and static ownership/domain tracking ✓; physical placement and shared-memory target mapping/runtime contract open |
| I/O `echo/prnt/prmt/write/fwrite` | Matching intrinsic AST tags | ✓ | ✓ | ✓ | ? | ? | ? | Central intrinsic signature/effect registry and OS module lowering |
| Port I/O `inb/outb`, interrupt `irq/intr`, register `reg` | Matching intrinsic AST tags | ✓ | ✓ | ✓ | ~ | ? | ? | `inb/outb` + `irq/reg/intr` signature tests ✓; target capability/privilege open |
| Reflection `typeof/sizeof/is_*` | Matching intrinsic AST tags | ✓ | ✓ | ✓ | ~ | ? | ? | Compile-time/runtime distinction, type result and lowering |
| Date/time/clock/free | Matching intrinsic AST tags | ✓ | ✓ | ✓ | ? | ? | ? | Signature, platform service and effect contract |
| Zone sync/view/lock member calls | Generic member/call AST; reserved dedicated tags | ✓ | ✓ | ✓ | ? | ? | ? | Intrinsic registry; do not count reserved tags as active productions |
| Intrinsic AST inventory (exit/swap/option checks/date/time/clock/free/zone) | `AST_EXIT`, `AST_SWAP`, `AST_IS_OK`, `AST_IS_ERR`, `AST_IS_SOME`, `AST_IS_NONE`, `AST_IS_NULL`, `AST_DATE`, `AST_DATENOW`, `AST_TIME`, `AST_CLOCK`, `AST_FREE`, `AST_ZONE` | ✓ | ✓ | ✓ | ? | ? | ? | Central signature/effect registry, compile-time/runtime distinction and per-intrinsic type/effect tests |
| Ownership/copy/move and cleanup | Capture/relocate/defer/halt nodes; `copy()` is a generic call | ✓ | ✓ | ✓ | ~ | ? | ? | capture, relocate, defer, halt ve capture-assignment operator payload round-trip; Semantic ownership/effect açık |

## 8. Concurrency, FASTEXEC/ASM ve ertelenmiş syntax

| Syntax / özellik | AST temsili | L | P | A | S | O | V | Kalan ana iş |
|---|---|:---:|:---:|:---:|:---:|:---:|:---:|---|
| Thread block `(name)>{...}` | `AST_THREAD_BLOCK` (70) | ✓ | ✓ | ✓ | ~ | ? | ? | explicit-copy capture metadata eklendi; runtime snapshot/transfer, lifetime ve cancel/sync |
| `spawn(name)` | `AST_FUNC_CALL(identifier)` | ✓ | ✓ | ✓ | ~ | ? | ? | Semantic named-payload lookup/arity/type validation; Thread runtime create/schedule/transfer |
| `listen/send/receive/done` | `AST_FUNC_CALL(identifier)` | ✓ | ✓ | ✓ | ? | ? | ? | Thread module signatures, payload/event effects, synchronization ve lowering |
| FASTEXEC block | `AST_FASTEXEC_BLOCK` (104) | ✓ | ✓ | ✓ | ~ | D | — | ordered statement payload ve node source-span round-trip; target/capability Semantic checks açık |
| ASM label/raw body | `AST_ASM_LABEL` (105), opaque ASM token | ✓ | ✓ | ✓ | ~ | D | — | label/source_text/source_length ve source-span payload round-trip; asmcall/jmp placeholders, register/clobber, ABI ve target checks açık |
| Intent `@` | `AST_NEXUS_INTENT` (36) | D | D | ✓ | D | D | — | Tasarım aktif edilene kadar davranış eklenmeyecek |
| AI logic `??` | `AST_AI_LOGIC` (37) | D | D | ✓ | D | D | — | Payload ve semantics tasarlanmadan uygulanmayacak |
| Legacy generic ASM block | `AST_ASM_BLOCK` (29) | D | X | ✓ | D | D | — | ID/codec uyumluluğu korunur; güncel syntax FASTEXEC/ASM |
| Reserved zone sync/view/lock tags | `AST_ZONE_SYNC/VIEW/LOCK` (78–80) | D | X | ✓ | D | D | — | Üye çağrıları generic call AST olarak temsil edilir |
| Compile-time macros / preprocessing directives | Runtime AST dışında | ? | X | — | — | — | — | Ayrı compile-unit/preprocessor katmanı tasarlanmalı |

---

## Öncelik sırası — bundan sonra neyi bitireceğiz?

Geliştirme sırası kullanıcı tarafından sabitlenmiştir. Her aşama kendi kapsamı, testleri ve belgeleriyle kapatılmadan sonraki aşamaya geçilmez:

| Sıra | Aşama | Kapsam | Aşamayı kapatma ölçütü |
|---:|---|---|---|
| 1 | **L — Lexer** | Token envanteri, spelling, longest-match, literal/escape, source span ve hata davranışı | Normatif syntax/token envanteri eşleşir; pozitif/negatif Lexer testleri geçer. Mevcut durum büyük ölçüde tamam; yalnızca kalan farklar kapatılır. |
| 2 | **P — Parser** | Her aktif syntax için grammar production, precedence/associativity, ambiguity, recovery ve exact source span | Her aktif satır parser fonksiyonu ve pozitif/negatif fixture ile kanıtlanır; ertelenen/ret edilen syntax açıkça işaretlenir. |
| 3 | **A — AST + Payload** | Node payload alanları, child/list/sibling, ownership, lifecycle, source span ve codec | Her aktif üretim doğru AST'yi üretir; field-level round-trip, malformed input, OOM ve graph validation testleri geçer. |
| 4 | **S — Semantic** | Symbol/scope/type/conversion/value category/ownership/effect/control-flow | Aktif syntax'ın anlam kuralları pozitif/negatif testlerle kapanır; Semantic AST artifact zorunlu annotation ve referansları doğrulanır. |
| 5 | **O — OIR** | Semantic AST → OIR lowering, opcode/type/effect/memory/CFG sözleşmeleri | Her executable özellik desteklenir veya konumlu fail-closed diagnostic ile açıkça ertelenir; lowering testleri geçer. |
| 6 | **V — Verifier** | OIR schema, structural/type/SSA/CFG/ownership/resource invariants ve pipeline gate | Geçerli artifact kabul edilir; bozuk/adversarial artifact reddedilir; host downstream aşamaları durdurur; CI matrisi geçer. |

**Çalışma kuralı:** L (Lexer) ve P (Parser) kapıları tamamlandı. A (AST + Payload) kapsamındaki tüm aktif payload aileleri artık round-trip, kaynak aralığı ve sahiplik doğrulamasıyla kapatılmıştır. `X` ve `D` satırları bilinçli olarak aktif kapsam dışındadır. Sıradaki aşama **S — Semantic**; ardından O ve V sırası korunacaktır. Her aşama kendi test ve sözleşmeleriyle kapanmadan sonraki aşamaya geçilmez.

## Mevcut doğrulanmış ilerleme

**A kapanış kanıtı (2026-11-11):** 108 AST tag için lifecycle dispatch ve canonical round-trip; her tag için source-span round-trip; `ASTProgram` policy/span, variable/function/newtype recursive type payloads, EXF linkname, USE namespace, assignment operator variants, six recursive type-expression kinds, bit/byte type strings, FASTEXEC/ASM payloads ve ownership/cleanup nodes test fixture'larında dolu alanlarla doğrulandı. CI run `43088573355` 5/5 başarılı (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind).
**L/P kapanış kanıtı (2026-11-11):** Aktif Lexer tokenları ve Parser üretimleri test kapsamıyla eşleştirildi. Parser testleri ayrı/bitişik declaration öneklerini, expression-body function span'lerini, indexed capture assignment, Vec2/3/4 ve tüm tanımlı bit/byte width type yazımlarını, copy() generic call biçimini kapsar. `...>` aktif operatör değildir; `spawn`, legacy ASM ve diğer `D/X` satırları açık kapsam sınırlarıdır.

**Parser kanıtı:** Bu satırlardaki P=✓ işareti, ilgili üretimin aktif Parser fixture'ı ve AST/source-span doğrulaması bulunduğunu gösterir; Semantic/OIR/Verifier tamamlandığı anlamına gelmez.

- AST Graph Validator, versioned AST codec ve allocation-failure testlerinin önemli bir bölümü mevcut; ancak bu, tüm syntax/AST payload sözleşmelerinin kapandığı anlamına gelmiyor.
- Callback/function-type, array, Struct literal, select/scan, ruleset, FASTEXEC/ASM gibi AST köprüleri eklenmiş durumda; ilgili Semantic veya lowering işleri açık kalabiliyor.
- OIR Verifier için schema 1.2, opcode/type/SSA/CFG ve mixed-width shift-count testleri var. Host'un verifier reddinde downstream aşamaları durdurduğu negatif entegrasyon testi de mevcut.
- 2026-11-11 tarihli CI run **43073952941**: Ubuntu, Windows, macOS, ASan/UBSan ve Valgrind **5/5 başarılı**. Bu CI, son Verifier karmaşıklık/çalışma alanı iyileştirmelerini doğrular; Verifier aşamasının tamamlandığını göstermez.

## Kaynak belgeler

- [Normatif Syntax Reference](../../language/syntax-reference.md)
- [Ayrıntılı Syntax ↔ AST Matrix](NEXSUS_AST_SYNTAX_MATRIX.md)
- [OCC Pipeline Progress](../reports/OCC_PIPELINE_PROGRESS.md)
- [AST Representation Gaps](../../AST_REPRESENTATION_GAPS.md)
- [OIR Opcode Registry](../../oir/OIR_OPCODE_REGISTRY.md)
- [OIR Verifier Specification](../../oir/OIR_VERIFIER_SPEC.md)

**Güncelleme kuralı:** Bu dashboard'daki bir hücre yalnızca ilgili kaynak kodu, test ve CI kanıtı incelendikten sonra ✓ yapılır. Bir syntax satırının tamamı ancak gerekli tüm aşamalar kapanınca tamamlanmış sayılır.

## P — Parser tamamlanma kontrolü

Bu bölüm yalnızca Parser kapsamını izler. Lexer, AST payload, Semantic, OIR ve Verifier sütunlarının durumunu değiştirmez.

| Parser alt kapsamı | Güncel doğrulama | Durum |
|---|---|---|
| Operatör AST üretimi | `.=` , `==`, `!=`, `===`, `==!`, `>=`, `<=`, `!`, `~`, postfix `++/--`, `<<< / >>>` ve `<< / >>` için AST/operand/span fixture'ları eklendi | CI bekliyor |
| Flow ve koşullu kontrol | `?->`, `?=>`, `!->`, `(e){...}`, `(condition) ? action [: alternative]`, normal `->` pipe ve rolling-retry ayrımı için fixture'lar eklendi | CI bekliyor |
| Bildirim ve payload kaynak aralıkları | Fonksiyon imzası/parametreler, EXF, pointer/reference, implicit type, Group/method/nested default, literal ve modulo düğümleri için exact-span assertion'ları genişletildi | CI bekliyor |
| Eski/ertelenmiş syntax sınırı | `...>`, `=?>`, `<--`, `@`, `??`, prefix `++/--` ve eski `(condition)->action` biçimleri negatif Parser fixture'larıyla reddediliyor | CI bekliyor |
| Tüm aktif üretimlerin son taraması | Her aktif syntax satırının pozitif/negatif fixture ve exact source-span kanıtı son kez çapraz kontrol edilecek | Açık |

**Doğrulama notu:** Son Parser değişiklikleri aktif dalda; GitHub Actions işleri henüz kuyruğa alınmış durumda. Bu nedenle yeni fixture'lar başarılı test olarak işaretlenmedi. CI tamamlanınca bu tablo ve ana P sütunu sonuçlara göre güncellenecek.


### Semantic checkpoint — subject-aware Select/Scan binding — 2026-11-12

- Select selector and Scan subject are semantically checked before their arm scopes are analyzed.
- Pattern binding slots inherit the checked subject expression type instead of unconditional `any`; recursive constructor-pattern bindings currently inherit that same subject type until enum payload-specific mapping is implemented.
- SemanticResult symbol type IDs are updated for inferred arm bindings, and durable annotations use the inferred type.
- Added positive and negative Semantic tests for Select/Scan binding inference (`i32` binding accepted, incompatible `str` assignment rejected).
- Commits: `92f43cbb` (implementation), `2af1952e` (tests). CI result pending at checkpoint.
- This is a focused Semantic improvement, not closure of pattern matching: constructor payload-specific typing, enum variant validation, exhaustiveness, and lowering remain open.


### Semantic/Parser CI correction — 2026-11-12

- First checkpoint CI exposed stale Semantic control-flow fixtures using the retired `(condition) -> action` spelling. Updated them to the normative `(condition) ? action` syntax; parser remains strict and does not revive the old form.
- Parser regression fixture had six `ast_validate(root)` calls missing the required diagnostic-output argument; corrected them to `ast_validate(root, NULL)`.
- These are test-harness corrections, not new language syntax. Re-run CI and only mark Semantic checkpoint verified after the latest commit matrix passes.


### Semantic checkpoint — block cleanup marker — 2026-11-12

- `AST_BLOCK_HALT` (`}?;`) now receives a SemanticResult annotation as a `void` rvalue cleanup marker instead of falling through silently.
- Semantic explicitly treats the node as a valid cleanup instruction; execution/unwind ordering remains an OIR cleanup contract and is not claimed implemented here.
- Added a valid nested-block cleanup Semantic fixture.
- Commits: `5db1589f` (Semantic annotation), `3eece891` (test). CI pending.


### Semantic checkpoint — implicit `t` generic inference — 2026-11-12

- `t` is now recognized as the language's implicit type-variable marker and represented by `SEMANTIC_RESULT_TYPE_INFERRED` rather than an unknown named type.
- Type compatibility treats `t` as a unification placeholder. Generic function calls whose return is `t` infer the call expression's result from the first actual argument (the current minimal inference rule).
- Numeric validation permits arithmetic on matching `t` operands inside generic bodies; concrete call-site constraints beyond argument/return compatibility remain limited.
- Added generic identity and generic sum Semantic fixtures with concrete `i32` call sites.
- Commits: `1a8f8765` (Semantic), `18583bf6` (tests). CI pending.
- Limit explicitly retained: no general multi-parameter type-variable unification or constrained generic type system yet.


### Parser span correction — parenthesized Nexus Flow right operand — 2026-11-12

- `AST_NEXUS_FLOW` source range previously ended at the inner right-expression token when the right operand was parenthesized (for example `operation() ?=> (data)`), excluding the closing grouping delimiter.
- Parser now stamps the Flow production from its left child through the actual final consumed token, preserving the full grouped operand span.
- The catch/fallback/ignore exact-span fixture retains the closing `)` and now verifies the complete source production.
- Commit: `5d301071`. CI pending.


### Semantic checkpoint — tuple values and static indexing — 2026-11-12

- Removed the previous fail-closed tuple diagnostic: tuple elements are semantically visited, the tuple expression is annotated as `tuple`, and SemanticResult uses its existing `TYPE_TUPLE` kind.
- Static tuple indexing now returns the selected element's inferred type; negative and out-of-range constant indexes emit Semantic diagnostics. Dynamic tuple indexes remain `any` (runtime dispatch/bounds belongs to OIR).
- Added heterogeneous tuple inference/index positive cases and out-of-range negative case.
- Commits: `37c87fea`, `0b06e621` (Semantic), `cd3795d9` (tests). CI pending.


- Tuple implementation also moved `AST_TUPLE` out of the Semantic fail-closed regression list; `AST_ASM_BLOCK` remains intentionally rejected pending its explicit semantic/ABI contract. The earlier CI failure was a stale test expectation, not a tuple implementation failure.


- Follow-up test exposed that constant tuple indexing through an identifier initially lacked access to the initializer's tuple shape. Semantic now follows the identifier's declaration to its tuple initializer before resolving the element; this fixes both element-type inference and static out-of-range diagnostics. Commit `45752564`; CI pending.


### Parser semantic grammar closure — catch-flow handler block — 2026-11-12

- The normative `?-> (error) { handler }` catch form now requires its handler block; `?-> (error);` no longer parses as a valid catch flow.
- This closes a parser regression fixture that previously passed only because the grammar accepted a missing handler. It is a grammar enforcement correction; Semantic still handles arm/catch scope/effects separately.
- Commit: `4c057072`; CI pending.


### Semantic checkpoint — Loop condition and range validation — 2026-11-12

- Loop conditions are now required to be Boolean unless represented as the language's range form.
- Range endpoints must have compatible numeric types; invalid scalar conditions and incompatible/non-numeric ranges emit Semantic diagnostics.
- Added a negative fixture for `loop(1)`; canonical Boolean loops remain valid.
- Commits: `2f8d4e50` (Semantic), `040fdccd` (tests). CI pending.


### Semantic checkpoint — function type / NewType target validation — 2026-11-12

- Recursive callback/function signature spellings `f:(...)` are now recognized as Semantic function types and interned as `SEMANTIC_RESULT_TYPE_FUNCTION`.
- NewType declarations validate their target type instead of silently accepting unresolved names; callback aliases remain valid targets.
- Added positive callback NewType and negative unknown NewType target fixtures.
- Commits: `88997965` Semantic, `5f287a01` tests. CI pending.


### Semantic checkpoint — variadic function parameters — 2026-11-12

- Semantic function signatures now separate fixed parameters from the final `AST_VARIADIC_PARAM` marker. Fixed parameter type slots no longer cast the marker as an `ASTVarDecl`.
- Variadic calls enforce the minimum fixed argument count and accept extra arguments; fixed arguments remain type-checked. SemanticResult function-parameter relations safely emit a marker relation with no fake variable symbol.
- Added positive variadic call and missing-fixed-argument negative tests.
- Commits: `f081c798` (Slot contract), `2bfddd11`, `f1d1940a`, `0cf7f812` (Semantic), `115ac855` (tests). CI pending.


### Semantic checkpoint — named call arguments — 2026-11-12

- `AST_NAMED_ARG` values now receive Semantic checking and rvalue type annotations.
- Call validation resolves each named argument against the declared parameter name, uses that parameter's type for compatibility, and reports unknown names instead of silently skipping the wrapper.
- Added reordered named-argument success and unknown-name failure fixtures.
- Commits: `e20b2624` (argument mapping), `da982f2a` (node checking/annotation), `24c0cd38` (tests). CI pending.


- Tuple bounds diagnostics were initially emitted both during type inference and during AST index checking. Moved the diagnostic to the dedicated index-check pass so an invalid constant index produces exactly one error. Commit `9ce304ae`; CI pending.


### Semantic checkpoint — inferred array literal element compatibility — 2026-11-12

- Inferred array literals now semantically visit elements, annotate as `array`, and require a compatible common element type. Heterogeneous inferred arrays no longer silently pass.
- Added homogeneous positive and heterogeneous negative fixtures.
- Commits: `7017200b` Semantic, `8102116e` tests. CI pending.


- CI compile caught a missing local `int64_t constant_index` declaration in the tuple AST index checker; added it before the next run. Commit `48ab91cf`. No behavior change.


- Array literal compatibility was already centralized in `get_expr_type`; the first implementation duplicated its diagnostic path. Removed the duplicate Semantic traversal check and retained the single authoritative element compatibility/type annotation path. Commit `aa81d9ae`.


### Semantic test suite checkpoint — 2026-11-12

- On the `aa81d9ae` CI head, Semantic tests (including generic inference, tuple indexing/bounds, NewType, variadic, named args, cleanup marker, loop condition and array homogeneity) passed; the CTest matrix reached 72/73.
- The historical `aa81d9ae` run had one Parser fixture failure. This was subsequently corrected; current branch-head CI run #4269 passes the full matrix.


- Named-argument follow-up: duplicate parameter binding and positional-after-named forms now produce Semantic diagnostics. Added regression fixtures. Commits `3f86c6da` Semantic, `cfb75499` tests; included in green branch-head CI run #4269.


### Lexer/Parser correction — contextual `(e)` catch handler — 2026-11-12

- Lexer no longer collapses every literal `(e)` into a special token. That tokenization broke ordinary expressions such as `echo(e)` inside a catch body.
- Parser now recognizes `(e)` contextually only after `?->`, constructs the handler identifier and consumes its parentheses, then attaches the following block.
- This restores normal call/group tokenization while preserving the catch syntax. Added Parser diagnostic tracing; the exact fixture and cross-platform matrix pass in branch-head CI run #4269.
- Commits: `81f1da3e` (Lexer), `76176c20` (Parser).


- Ownership split correction: duplicate named labels and positional-after-named are already rejected by Parser (and covered in its variadic/named argument regression); removed those parser-invalid sources from Semantic's `check_source` fixtures. Semantic coverage remains reordered named-argument type checking and unknown-name diagnostics, with defensive duplicate/order checks for externally constructed ASTs.


### Semantic checkpoint — shift count operand-width validation — 2026-11-12

- Constant shift counts are now validated against the left operand's integer width: count < width is required.
- Negative counts remain rejected with the offending count in the message. Out-of-range diagnostics now include the actual shift count, left operand type/bit width, and valid range (e.g. `u8`, 8-bit, `0..7`).
- Semantic errors are attached to the binary shift AST node's source span; the collector carries file/line/column, and the legacy Error record retains line/column. i32 shifts by 32/33 and u8 shifts by 8 now produce Semantic errors; boundary-valid u8 << 7 and i64 >> 63 remain accepted.
- Dynamic shift counts remain accepted at Semantic time because their value is not statically known; OIR/runtime must define fail-safe behavior for counts at or above the value width (trap/diagnostic rather than undefined host behavior).
- Added boundary fixtures to test_semantic_arithmetic.c.
- Commits: b1852e7e (Semantic), f0114097 (diagnostic clarity), c6d64269 (tests). Branch-head CI run #4269 passed Linux, Windows, macOS, ASan/UBSan and Valgrind.


### Semantic diagnostics and conditional-control parser correction — 2026-11-12

- Semantic diagnostics now copy the complete AST source span into the shared collector; legacy Error line/column fields fall back to the AST span when compatibility mirrors are absent.
- Shift diagnostics identify the offending count, left operand type and width, and valid range. Bitwise and compound-bitwise diagnostics identify the operator and actual operand types.
- Added regression assertions for diagnostic message content and exact source line/column.
- Arithmetic, shift, comparison, and logical-operator diagnostics now include the operator spelling and offending operand types; `%` explicitly reports its integer-only requirement.
- Unary logical negation and bitwise complement diagnostics identify the rejected operand type. Bitwise regression coverage now includes fixed-width `8bit` operands, mixed representation/integer operands, and compound-assignment diagnostics.
- Assignment validation now fails safely for malformed ASTs with missing target/value children. Compound numeric, bitwise and string-append diagnostics report the exact assignment operator and both operand types.
- Direct variable, indexed-element and aggregate-field assignment mismatches now identify the assignment operator, destination, expected type and supplied value type.
- Named and anonymous struct/union field lists now reject non-field nodes, unnamed fields and duplicate field names; regression fixtures cover duplicate struct and union members.
- NewType targets are validated before symbol registration; invalid targets no longer leak unusable type names into later declarations. Valid alias chains and invalid-target non-leakage have regression fixtures. Nominal identity is also checked for same-type assignment, base-type rejection, sibling-NewType rejection, and function argument/return compatibility.
- Invalid function return types no longer trigger a second dependent return-value mismatch from the function body; the original type diagnostic remains authoritative.
- Added diagnostic regressions for mismatched arithmetic types, invalid shift operand types, non-boolean logical operands, and exact source locations. CI run #4269 (`198f6005`) passed Linux, Windows, macOS, ASan/UBSan and Valgrind after the assignment-diagnostic and duplicate-`AST_FREE` fixes. This confirms the current diagnostic checkpoint; the broader Semantic phase remains open.
- Conditional-control expression arms can now be followed directly by the alternative separator, e.g. `(j == k) ? process(j) : process(k);`; the first expression arm defers its semicolon only when the separator follows.
- Corrected the Parser allocation-failure fixture: it had included the deferred-AI token `??` in a source expected to parse successfully. The fixture now uses the valid halt form `?;`.
- CI run #4195 (`91a7b6e3`) passed the full platform/sanitizer/Valgrind matrix. Semantic as a whole remains open; this checkpoint closes only the documented diagnostic and conditional-control corrections.


### Semantic checkpoint — unary and bitwise operator validation — 2026-11-12

- Unary logical negation now requires a boolean condition; unary minus requires a numeric operand; bitwise complement requires an integer or supported bit-representation operand.
- Unary diagnostics identify the operator and actual operand type. Binary and compound bitwise diagnostics identify the operator and both actual operand types.
- Added positive/negative tests for unary operators, 8bit representation operations, mixed representation/integer operands, and compound &=, |=, ^= operations.
- Added collector assertions for Semantic stage ID, complete source range, and line/column reporting.
- Fixed malformed multi-character C character constants in pointer/reference type validation (`'\\0'` → `'\0'`), parser newline coordinate mapping (`'\\n'` → `'\n'`), and diagnostic test line handling. This also removes compiler warnings and restores the intended terminator/newline checks.
- Valgrind exposed an uninitialized `SemanticContext.current_fast_exec_owner` read in FASTEXEC intrinsic validation. `semantic_init()` now initializes that scope pointer and the reserved `Language` state; regression coverage already exercises `asmcall`/`asmjmp` both inside and outside FASTEXEC.
- After the SemanticContext initialization fix, the latest CI run passed all Linux CTest tests, ASan/UBSan, macOS, and Valgrind (including the FASTEXEC semantic test). Windows also passed; the full CI matrix is green for this checkpoint. This validates the listed changes but does not close the broader Semantic phase.


### Semantic checkpoint — Range expression validation and iterator inference — 2026-11-12

- Range endpoints are now checked for compatible numeric types in every expression context, not only when the range is used as a loop condition.
- Loop range iterator `it` now inherits the lower endpoint's inferred type rather than being hard-coded to i32.
- Added valid/invalid standalone range tests, loop range tests, iterator type-inference coverage, and a source-located diagnostic assertion naming both endpoint types.
- The latest range follow-up is included in branch-head CI run #4269, which passed Linux, Windows, macOS, ASan/UBSan and Valgrind.


### Semantic checkpoint — recursive AST type-expression validation — 2026-11-12

- Recursive type expressions are now semantically validated for named, pointer, reference, array, function and qualified forms.
- Validation is wired into variable declarations, function parameters and return types, NewType targets, and Struct/Enum/Union fields. Unknown nested type names and malformed type-expression shapes report diagnostics at their own AST source spans.
- Function type parameter names must be unique; a variadic marker must be final. The Parser owns rejection of non-final variadic syntax, with a dedicated Parser regression fixture; Semantic retains defensive validation for externally constructed ASTs.
- Invalid NewType targets are not registered in the symbol table. Alias chains and nominal assignment identity are covered: same-NewType assignment is valid, base-type and sibling-NewType assignment are rejected.
- Unknown type diagnostics now name the missing type and its declaration/recursive-type context instead of relying on an untranslated message lookup.
- CI run #4228 (`1628fcda`) passed Ubuntu, macOS, Windows, ASan/UBSan and Valgrind. Semantic remains open for remaining AST families and complete SemanticResult type identity coverage.


### Semantic checkpoint — postfix lvalues, control-flow conditions and array indexing — 2026-11-12

- Postfix increment/decrement now accepts mutable numeric identifiers, aggregate fields and indexed elements; constant/immutable lvalues and non-numeric operands are rejected with operator-specific diagnostics.
- `if`/`elsif` and non-range `loop` conditions now report the actual operand type when it is not `bool`; unknown-name and unary/logical operand diagnostics are not redundantly repeated.
- Array indexing infers an element type from an array-literal initializer, enabling typed indexed operations. Constant negative and out-of-range indices are rejected with the index, array length and valid range; fixed dimensions are checked when available.
- Added tests for identifier/member/index postfix operations, constness, non-numeric operands, if/loop condition types, array element inference and bounds diagnostics.
- This checkpoint is included in branch-head CI run #4269; Linux, Windows, macOS, ASan/UBSan and Valgrind all passed.


### Semantic checkpoint — bit/byte representation operator matrix — 2026-11-12

- Expanded the Semantic arithmetic regression matrix to cover every currently documented bit-vector width (`8bit`, `16bit`, `32bit`, `64bit`, `128bit`), every byte-block width (`1byte`, `2byte`, `4byte`, `8byte`, `16byte`), and scalar `bit` / `byte` operands.
- Added positive binary-operation cases for the full representation matrix, plus focused `128bit`, `16byte`, scalar-bit complement, and compound byte-operation cases.
- Added negative cases for decimal `d64` bitwise operands and incompatible `128bit` / `16byte` representations. Existing diagnostic tests continue to assert operator and actual operand type reporting with exact source locations.
- No Semantic implementation behavior was changed in this checkpoint; the current rule remains that both operands must be bitwise-capable and type-compatible. This closes a coverage gap, not the Semantic phase.
- Test commit: `dad4b6df`. CI verification: pending; do not mark this matrix green until the new branch-head run completes.


### Semantic checkpoint — radix and wide shift-count constants — 2026-11-12

- Closed a constant-evaluation hole in shift validation: the prior signed decimal-only evaluator treated radix-prefixed (`0x`, `0b`, `0o`) and underscore-separated integer literals as non-constant, allowing out-of-width counts to bypass the static range check. Values above `INT64_MAX` could also be mistaken for dynamic counts.
- Added a bounded unsigned-literal parser for decimal/radix forms and digit separators, with explicit `uint64_t` overflow detection. The signed constant evaluator now reuses it for representable non-negative integer literals.
- Shift validation now distinguishes negative constants, in-range unsigned constants, values outside the left operand width, constants exceeding the 64-bit count representation, and genuinely dynamic expressions. Dynamic counts remain deferred to the OIR/runtime trap contract.
- Added positive/negative tests for hexadecimal, binary, octal, digit separators, negative radix counts, `UINT64_MAX`, and values above `UINT64_MAX`; diagnostic tests assert the offending count/range and exact source line.
- Implementation commit: `d074c887`; regression tests: `bdc45c55`. CI verification: pending; do not mark the new cases green until the branch-head run completes.

- Follow-up tests also verify that arithmetic constant expressions containing radix literals are folded for shift-range validation (`0x10 * 2` rejected for i32, `0x3 + 4` accepted for u8). Updated test commit: `d39719dc`.


### Semantic checkpoint — shifts on fixed-width bit/byte values — 2026-11-12

- Found a Semantic mismatch: binary bitwise operators accepted fixed-width representations, but shift validation still required both operands to be ordinary integer primitives. This incorrectly rejected shifts on `bit`, `byte`, `Nbit`, and `Nbyte` values.
- Split the shift contract: the left operand must be bitwise-capable; the shift count must remain an integer primitive. Width validation now uses the exact representation width (`bit`=1, `byte`=8, `Nbit`=N, `Nbyte`=8×N) as well as ordinary integer widths.
- Diagnostics now explain the distinct left-value and count requirements and retain the actual operand types. Added boundary coverage for every documented bit-vector and byte-block width, plus scalar `bit`/`byte`, including out-of-range cases and exact source-line diagnostics.
- Implementation commits: `8421f4c8`, `504ff486`; tests: `35156308`, `cc8fd0e7`. CI verification pending; no green status is claimed until a branch-head workflow confirms the tests.
- Follow-up preserved the existing no-duplicate-diagnostic behavior for unresolved operand types (unknown-name diagnostics remain the primary error). Implementation follow-up: `585020e3`.


### Semantic checkpoint — Map indexing and dynamic values — 2026-11-12

- Aligned Map indexing with the normative syntax examples: documented string-key reads/writes are accepted, and an integer-key case is covered by tests. No key-type whitelist is imposed while the syntax reference leaves key constraints open.
- Map values are intentionally heterogeneous/dynamic in the current language contract, so indexed reads retain the conservative `any` type and indexed writes do not invent a fixed key/value type pair. Key hashability/allowed-type constraints are deliberately left open because the syntax reference does not yet define them.
- Constant-container indexed writes now use a container-neutral diagnostic. Map access no longer receives the array-only integer-index restriction.
- Added positive tests for string-key read/write and integer-key access; no unsupported Map key restriction is introduced.
- Test execution and CI for this checkpoint remain pending; this entry records implementation and regression fixtures, not a green test claim.


### Semantic checkpoint — Vec2/Vec3/Vec4 initializer and arithmetic rules — 2026-11-12

- Implemented the documented fixed dimensions for Vec2, Vec3 and Vec4 array-literal initializers; each component must be numeric and the literal must contain exactly 2, 3 or 4 values respectively.
- Enabled component-wise vector arithmetic for matching Vec2/Vec3/Vec4 dimensions: `+`, `-`, `*`, `/`, `%`, and `^^`; unary minus and compound `+=`, `-=`, `*=`, `/=` are also accepted. Mixed dimensions and vector/scalar mixing remain rejected until a scalar-broadcast rule is specified.
- Added positive Vec2/Vec3/Vec4 initializer tests and Vec3 coverage for every binary arithmetic operator, unary minus and compound arithmetic; negative tests cover dimension mismatch, non-numeric components and vector/scalar mixing. The dimension diagnostic asserts expected/actual component counts and source line.
- Test execution and CI for this checkpoint remain pending; implementation and fixtures are not represented as a green test result.


### Semantic checkpoint — Vector arithmetic syntax and dimension matrix — 2026-11-12

- Normative syntax reference now documents the complete current Vec2/Vec3/Vec4 arithmetic contract: `+`, `-`, `*`, `/`, `%`, `^^`; unary negation; and `+=`, `-=`, `*=`, `/=`.
- The reference explicitly states equal-dimension requirements, rejects scalar/vector mixing pending a language-level broadcast decision, and distinguishes Semantic acceptance from future SIMD Codegen behavior.
- Extended arithmetic regression fixtures so Vec2 and Vec4, like the existing Vec3 fixtures, exercise all six binary arithmetic operators, unary minus and all four documented compound assignments.
- CI status remains pending until a branch-head workflow confirms the expanded test matrix.


### Semantic checkpoint — return statement function context — 2026-11-12

- SemanticContext now tracks function-body nesting independently from the declared return-type pointer. This avoids confusing an invalid/unresolved function return type with being outside a function.
- `ret` at module scope is rejected with an explicit diagnostic; nested/local function bodies establish and restore their own function context naturally.
- Added a module-scope negative fixture and nested-function positive fixture. Syntax reference now documents scope and return-type rules.
- CI remains pending until the updated branch head is tested.


### Semantic checkpoint — nested loop control-flow scope — 2026-11-12

- Confirmed the existing Semantic implementation increments/decrements loop depth around each loop body and resets the inherited loop depth while checking a nested function body, preventing a nested function from borrowing its enclosing loop's control-transfer context.
- Extended the dedicated `test_semantic.c` control-flow suite with nested-loop success, post-loop scope restoration (both `break` and `continue` rejected), and nested-function `continue` rejection. Existing tests already cover loop-external transfers, conditional transfers, invalid loop conditions, and nested-function `break` rejection.
- No Semantic implementation change was necessary: the inspected scope handling already enforces these rules. New fixtures and normative syntax text were committed; CI remains pending.
- Test commit: `bd3a3ebc`.


### Semantic checkpoint — conditional AST structural validation — 2026-11-12

- AST_IF now fails closed when its condition expression or primary branch is absent. Missing condition and missing primary branch produce explicit Semantic diagnostics rather than silently skipping the malformed node.
- Added direct malformed-AST regression fixtures to `test_semantic.c`, covering both missing-condition and missing-primary-branch cases. Existing source fixtures continue to cover boolean conditions, elsif/else chains, and conditional break/continue behavior.
- Syntax reference records the required AST shape and optional else branch. Branch-head CI is not available yet; tests are committed but not marked passed.
- Semantic implementation: `3a538992`; tests: `df8d2bcd`.


### Semantic checkpoint — SELECT/SCAN branch structure — 2026-11-12

- Semantic now validates required selector/subject expressions and arm bodies, rejects invalid arm node kinds, and checks that non-default SELECT arms carry a pattern while the default arm does not.
- SELECT default is unique and final. SCAN else is unique and final; Parser already rejects a non-final SCAN else, while Semantic now defensively validates externally constructed ASTs.
- Added regressions for SELECT default ordering and valid SCAN else placement. Existing fixtures cover boolean guard validation, pattern-binding visibility inside guards, duplicate pattern bindings, and arm-local binding scope.
- The SCAN non-final-else rejection remains Parser-owned and is intentionally not duplicated as a Semantic source fixture.
- Semantic implementation commit: `26f2659e`; regression test commits: `6e9195ac`, `2954d695`.
- CI verification: pending; no test-pass claim is made.


### Semantic checkpoint — pattern AST fail-closed validation — 2026-11-12

- Pattern binding nodes now require a non-empty identifier.
- Constructor patterns require a non-empty constructor name and at least one binding, matching Parser's accepted syntax.
- Pattern lists accept only binding, constructor, and literal nodes; unsupported external AST nodes now emit a Semantic diagnostic instead of being silently ignored.
- Standalone SELECT/SCAN arm nodes now reject missing bodies; SELECT arms enforce default/pattern consistency.
- Added a direct malformed-AST regression using an unsupported pattern node.
- Semantic commit: `4d1f4dc6`; test commit: `fa23a52d`.
- CI verification: pending; no test-pass claim is made.


### Semantic checkpoint — Multi-Rule Engine AST integrity — 2026-11-12

- RuleSet declarations now require a non-empty name and validate that every parameter node is an AST variable declaration before signature registration. Invalid parameter nodes are not cast as variable declarations.
- Rule barriers require both a boolean condition and a diagnostic message; the message must be `str`. Trigger rules require a boolean condition and an action/event name. `always` and `default` require their action/event node.
- `apply rules` requires a RuleSet name. `on` blocks require RuleSet name, event name, and body before name/event resolution.
- Duplicate trigger event names now produce an explicit Semantic diagnostic instead of being silently discarded during event registration.
- Added direct malformed-AST fixtures for missing RuleSet/barrier/trigger/always/default/apply/on fields, plus a source-level duplicate-event fixture.
- Corrected the syntax reference to match the actual Parser AST tags and current grammar: `always`/`default` block syntax is not currently parsed; only the arrow form is supported.
- Semantic commit: `b4c070f3` and parameter safety follow-up: `54614fc9`; test commits: `60ae71b3` and `228e25b3`; syntax reference: `ea1008e7`.
- CI and local execution are not available in this workspace; this checkpoint remains unverified and is not marked test-passing.


### Semantic checkpoint — expression, cast and loop AST integrity — 2026-11-12

- Binary expression and Nexus Flow operation nodes now reject missing left/right operands with explicit Semantic diagnostics.
- Loop nodes reject unsupported loop kinds and missing bodies. Foreach requires both iterator and collection; conditional loop kind requires a condition.
- Cast nodes require both source value and target type. The reserved legacy AST_UNPACK node requires its source expression even though Parser does not emit it.
- Added direct malformed-AST fixtures for binary expression, Nexus Flow operation, loop body, foreach fields, cast and reserved unpack.
- Semantic commit: `b6779629`; tests: `b100fd6d`; syntax reference: `f455bd5c`.
- Local build/test and branch CI remain unavailable/pending; these fixtures are not marked passed.


### Semantic checkpoint — declaration identity validation — 2026-11-12

- Semantic now rejects empty/missing names on immutable `m:`, variable, and `group` declarations before symbol lookup/registration.
- Added direct malformed-AST regression fixtures for all three declaration kinds.
- Semantic commit: `f21111ea`; tests: `29e1b532`; syntax reference: `2e0ae0d7`.
- CI/local test execution remains pending; no test-pass claim is made.


### Semantic checkpoint — function/control AST structural integrity — 2026-11-12

- Function declarations now reject missing names; ordinary function nodes reject missing bodies while method implementation naming remains supported through the enclosing method context.
- Nexus label and jump nodes reject missing/empty label names; forward target resolution is deliberately deferred to control-flow validation.
- defer rejects a missing body. thread_block rejects missing names and bodies before entering its local scope.
- Added direct malformed-AST regression fixtures for each required field and missing function/thread bodies.
- Local build/test and CI evidence remain pending.


### Semantic checkpoint — reserved AI logic node fails closed — 2026-11-12

- AST_AI_LOGIC had an empty Semantic case despite having no active Parser production or defined query validation. It now emits an explicit Semantic diagnostic when encountered in a supplied/legacy AST.
- Extended fail-closed regression coverage for AST_AI_LOGIC alongside the existing raw inline-ASM case. Active source grammar is unchanged.
- Local build/test and CI verification remain pending.


## Semantic alt-kapsam tikleri — 2026-11-12

> Bu tikler ilgili Semantic AST yapısal kontrolünün kodda bulunup regression fixture ile temsil edildiğini gösterir. Ana tabloda S=~ kalır; çünkü fonksiyon ABI/return-flow, label hedef çözümü, defer unwind ve thread scheduling/lifetime gibi tam Semantic sözleşmeleri henüz kapanmadı. CI bu yeni commit için henüz doğrulanmadı.

| AST / özellik | Kontrol edilen alt sözleşme | Kod | Regression fixture | CI |
|---|---|:---:|:---:|:---:|
| AST_FUNC_DECL (4) | Boş isim ve normal fonksiyonda eksik body reddi; method public-name fallback korunur | ✓ | ✓ | ? |
| AST_EXTERN_DECL (12) | Önceki signature/linkname Semantic işleri mevcut; calling convention/ABI tamamlanmadı | ~ | ~ | ? |
| AST_NEXUS_LABEL (33) | Boş label adı reddi | ✓ | ✓ | ? |
| AST_NEXUS_JUMP (34) | Boş hedef adı reddi; forward target çözümü ayrı CFG işi | ✓ | ✓ | ? |
| AST_NEXUS_HALT (35) | Payload/cleanup ve terminal control-flow sözleşmesi açık | ~ | ~ | ? |
| AST_DEFER (69) | Eksik body reddi; unwind/cleanup sıralaması OIR işi | ✓ | ✓ | ? |
| AST_THREAD_BLOCK (70) | Boş isim, eksik/yanlış body, nested/duplicate payload reddi; explicit copy(...) dış SLOT_VAR capture listesi; direct access reddi; child AST_BLOCK tek lexical scope sahibi | ✓ | ✓ | ? |
| AST_AI_LOGIC (37, reserved) | Parser üretimi yok; dışarıdan gelen reserved AST fail-closed | ✓ | ✓ | ? |


### Semantic checkpoint — Nexus/argument AST structural integrity — 2026-11-12

- Added fail-closed validation for AST_NEXUS_CAPTURE (handler + expression), AST_NEXUS_PIPE (both operands), AST_NAMED_ARG (name + value) and AST_LISTEN (handler name before scope entry).
- Added direct malformed-AST regression fixtures. Full handler/event lifetime, pipe effects and listen runtime semantics remain open.
- Dashboard alt-coverage checkmarks represent implementation + fixture presence; CI is pending.


### Semantic checkpoint — OS I/O ve Thread module sınırı — 2026-11-12

| AST/API | Core Semantic | Sahip modül | Not |
|---|:---:|---|---|
| `AST_ECHO` / `echo(...)` | ✓ (callee identity + AST traversal) | OS module | Terminal/console bağımlılığı; bare-metal garantisi yok |
| `input(...)` | — | OS module / target input driver | AST özel intrinsic değil; module API olarak çözülür |
| `AST_PRNT` / `prnt(...)` | ~ (genel call traversal) | Runtime output sink (tasarım açık) | UART/framebuffer/debug/host callback ortak ABI henüz yok |
| `AST_PRMT` / `prmt(...)` | ~ (genel call traversal) | Runtime input/prompt sink (tasarım açık) | Bare-metal provider arayüzü kararlaştırılmalı |
| `AST_WRITE` / `AST_FWRITE` | ~ (genel call traversal) | File/stream module | Filesystem/stream provider'a bağlı |
| `spawn(name)` generic call | ✓ (named payload registry + argument validation) | Thread module | Scheduler, transfer ve thread lifetime Core dışında |
| `listen/send/receive/done` generic calls | ~ (AST call traversal only) | Thread module | API signatures, IPC, handle/lifetime Semantic'i Thread modülünde |

> OS ve Thread modülü ayrımı syntax reference'a işlendi. Bu checkpoint, modül API imzalarını veya bare-metal driver ABI'sini tamamlamaz; ana Semantic sütunları `~` kalır. Test/CI pending.


### Semantic alt-kapsam — OS / Thread AST call identity — 2026-11-12

| AST | Structural kontrol | Regression fixture | CI |
|---|:---:|:---:|:---:|
| AST_ECHO | callee identifier zorunlu ve adı `echo` | ✓ | ? |
| Legacy AST_SPAWN / AST_SEND / AST_RECEIVE / AST_DONE | Codec compatibility tags only; new Parser emits generic AST_FUNC_CALL | ✓ | ? |
| `spawn(name)` | One identifier argument must resolve in the thread payload registry | ✓ | ? |
| `listen/send/receive/done` | Generic module calls; Core does not validate Thread module signatures | ✓ | ? |

Bu iş yalnızca AST tag/callee bütünlüğünü doğrular; Thread modülünün scheduler/IPC/handle sözleşmesi core Semantic kapsamına alınmadı. `prnt/prmt` ve `write/fwrite` genel call traversal aşamasında; API imza kuralları sağlayıcı modülünde tanımlanacak.


### Semantic checkpoint — thread_block AST body and lexical-scope ownership — 2026-11-12

- Core Semantic now requires `thread_block.body` to be an actual `AST_BLOCK`, not merely a non-NULL node. Malformed externally supplied ASTs fail with an explicit diagnostic.
- Removed the extra scope previously opened by `AST_THREAD_BLOCK`. Its child `AST_BLOCK` is the single owner of lexical scope creation and cleanup; this avoids a redundant SemanticResult scope level while preserving local isolation.
- Added regression fixtures for a non-block body, a valid local reference inside the block, and rejection of a local variable referenced after the thread block.
- Thread names are unique registry keys. Only outer variable references inside explicit copy(...) calls are captured by value; direct access is rejected. Scheduler/IPC semantics remain outside Core.
- Implementation and fixture commits are recorded separately; CI remains pending until a workflow reports a result.


### Semantic checkpoint — independent thread payload boundary — 2026-11-12

- `thread_block` represents one complete payload to be transferred by the Thread module's `spawn(worker)` API to a newly created thread. It is not an ordinary nested execution block in the caller's flow.
- Nested `thread_block` declarations are rejected by Core Semantic. A context depth guard ensures the rule also applies to manually constructed ASTs.
- The payload's child `AST_BLOCK` remains the sole lexical-scope owner. Core does not implement thread creation, scheduling, IPC or execution.
- Added a source-level regression fixture proving nested payload rejection. CI remains pending; tests have not been reported as executed.


### Semantic checkpoint — thread payload registry and spawn resolution — 2026-11-12

- Added a SemanticContext-owned registry for named AST_THREAD_BLOCK payloads. Entries borrow the AST declaration pointer and own only a copied name; the registry is released by semantic_destroy.
- Duplicate thread-block names are rejected. spawn is validated against this registry and requires exactly one identifier argument that resolves to a registered payload. The payload name is treated as a registry key, not as an ordinary variable/function identifier.
- Initialized the thread-block depth and registry pointers explicitly in semantic_init.
- Added source fixtures for a valid registered payload, unknown payload names, invalid argument count/type, and duplicate declarations. Existing Thread module calls (listen/send/receive/done) remain ordinary calls and are not assigned Core runtime semantics.
- Current lookup follows Semantic AST traversal order: the payload declaration must be encountered before its spawn use. Forward-reference collection has not been added yet. This ordering is recorded as current implementation behavior, not as a finalized language-wide declaration-order decision.
- CI/local execution remains pending; tests are committed but not reported as executed.


### Semantic checkpoint — thread payload explicit-copy capture — 2026-11-12

- `ThreadBlockEntry` now records a deduplicated capture list only for outer-scope variable symbols referenced inside explicit copy(...) arguments. Each record stores symbol identity, type, source scope/depth, declaration and first-use AST references; owned names/types are released with the registry.
- Capture collection is active only while checking explicit copy(...) arguments in the payload. Direct outer-variable references are rejected. Symbols declared inside the payload (including nested lexical blocks) are not captured. Function/type/group symbols are not value captures.
- Explicit copy capture means copying the variable value into the spawned payload at spawn time. It does not copy the caller's stack address. Capturing a pointer copies the pointer value only; pointed-to storage is not implicitly deep-copied. Actual snapshot/transfer is a Thread runtime and OIR/Codegen responsibility.
- Added regression fixtures that verify explicit copy captures one outer variable exactly once, direct outer access is rejected, and payload-local variables are excluded.
- `listen`/`done` result transport remains owned by the Thread module and is not reimplemented in Core Semantic. Runtime spec documents the done payload kinds and listen consumer behavior.
- Tests are committed but not executed here; CI remains pending.


### Semantic checkpoint — thread payload capture refinement — 2026-11-12

- Outer `SLOT_VAR` references inside a named payload are rejected unless they occur within an explicit `copy(...)` argument. Explicit captures are collected once by symbol identity. Payload-local declarations, including nested lexical-block locals, are excluded from capture metadata.
- Capture metadata records the variable's type, source scope/depth, declaration and first-use node. Each outer identifier annotation also receives `SEMANTIC_RESULT_ANNOTATION_FLAG_THREAD_CAPTURE`, making the capture signal durable in the SemanticResult artifact. The regression fixture checks the flag and verifies payload-local references are not marked; another fixture verifies duplicate uses are captured once.
- Capture is explicit through `copy(...)` and becomes a value snapshot at spawn time. Direct outer-variable access is rejected. Pointer values are copied shallowly; the pointed-to allocation is not deep-copied. `done`/`listen` output transport remains governed by the Thread runtime specification.
- Earlier dashboard statements claiming thread names had no uniqueness rule or that Core performed `spawn` callee-identity validation are superseded by the current registry implementation above.
- Tests added; execution and CI remain pending.


### SemanticResult / OIR artifact capture-flag compatibility — 2026-11-12

- Added `SEMANTIC_RESULT_ANNOTATION_FLAG_THREAD_CAPTURE` and its OIR annotation flag counterpart. The OIR Semantic AST annotation reader/writer now accepts this defined flag while continuing to reject unknown bits.
- Added SemanticResult integration coverage proving explicit-copy outer references are marked, direct outer references are rejected, and payload-local references are not marked. Added artifact-level annotation round-trip coverage for the capture flag; legacy schema 1.0 remains readable with zero annotation flags.
- Artifact serialization copies annotation flags field-for-field, so no AST payload schema version bump was needed (current Semantic AST schema minor is already 4).
- CI/local execution remains pending.


### Explicit-copy capture validation refinement — 2026-11-12

- Thread payloads now reject direct references to outer `SLOT_VAR` symbols with a location-aware Semantic error. An outer value is admitted only inside `copy(...)` in the payload; that call requires exactly one source expression.
- Repeated copies of the same outer symbol are deduplicated by symbol identity. Payload-local references remain ordinary local accesses and are not captured.
- Regression fixtures cover valid repeated copy capture, direct outer access rejection, zero/multiple copy arguments and payload-local non-capture. SemanticResult integration checks the capture annotation flag.
- Thread module `listen`/`done` behavior is unchanged and remains in the existing runtime specification.


### Semantic checkpoint — Program ve block declaration scope — 2026-11-12

- Program-level declarations share the root semantic scope and are visible to function bodies declared in the same program.
- Each `AST_BLOCK` opens and closes a lexical scope. Nested scopes may shadow outer declarations; declarations do not leak into sibling or enclosing scopes.
- Added source-level regression fixtures for global-to-function visibility, duplicate global declarations, nested shadowing, nested-block leakage and sibling-block isolation.
- Program/block Semantic scope is marked complete in the dashboard. Program declaration-chain AST graph/codec validation, `no:osmodule` policy/source-span handling and OIR span metadata remain separate open work.
- Test fixtures are committed; execution and CI status have not yet been verified.


### Semantic checkpoint — `c:` compile-time constant rules — 2026-11-12

- `c:` declarations now require an initializer. Semantic accepts literal expressions, pure unary/binary constant expressions, constant array/tuple/struct literals, casts of constant values and references to previously declared `c:` values.
- Runtime function calls, mutable variable reads and `m:` runtime-immutable values are rejected as `c:` initializers. The distinction is preserved: `m:` remains an immutable binding whose initializer may execute at runtime.
- Added positive and negative source fixtures for literals, arithmetic, prior-constant references, aggregate constants, missing initializers, runtime calls, mutable reads and `m:` reads.
- Updated the normative syntax reference. The declaration row remains partial because inferred `v:` typing, recursive `type_expr` integration and source-span payload coverage are still open.
- Test source and implementation are committed; local execution and CI remain pending.


### Semantic review — Variable, NewType and Struct declarations — 2026-11-12

- Closed the remaining `c:` constant-initializer gap: compile-time constants require a value and reject runtime calls, mutable reads and `m:` values.
- Reviewed the existing `v:` path: initializer inference, declared-type checks, inline array dimensions/initializer validation, vector component count/type validation and recursive `type_expr` validation are already present and covered by Semantic fixtures.
- Reviewed NewType semantics: target resolution, recursive target validation, nominal identity, alias chains, and assignment/function argument/function return compatibility are covered by positive and negative fixtures.
- Reviewed Struct semantics: name/duplicate field/type checks, packed/public/exported metadata, field visibility and aggregate access/literal checks are covered by Semantic implementation and fixtures.
- Marked only the Semantic column complete for these rows. AST payload round-trip, physical aggregate layout, OIR lowering and Verifier remain open.
- CI for the new `c:` fixtures is still pending/unreported; these marks describe implementation plus committed regression coverage, not a verified test run.


### Semantic checkpoint — Enum variant and payload validation — 2026-11-12

- Enum declarations now reject missing type names; variant lists reject non-variant nodes, empty names and duplicate variant names.
- Variant payloads reject non-field nodes, empty/duplicate field names, missing field types and unknown named types. Recursive payload type expressions continue through the shared type-expression validator.
- Added direct AST regressions for valid payload declarations, malformed variant/payload node kinds, missing enum/variant names, duplicate variant names, duplicate payload field names and missing payload types.
- Updated the normative syntax reference with the enforced name/type rules and explicitly left constructor resolution, payload argument binding and exhaustiveness open.
- Constructor, payload, pattern binding, scan exhaustiveness and discriminant checks are now covered by the green branch-head C workflow (73/73 CTest; ASan/UBSan and Valgrind also green). The Enum Semantic column is closed; OIR representation and independent Verifier work remain open.


### Semantic checkpoint — Struct/Union field declaration validation — 2026-11-12

- Struct and Union fields require an explicit type unless a recursive `type_expr` supplies it. Missing field types produce a source diagnostic.
- Hardened named and inline aggregate field walks: non-`AST_VAR_DECL` payload nodes are skipped after the shared validator reports them, rather than being blindly cast.
- Direct AST regressions cover untyped Struct/Union fields and malformed aggregate field node kinds. Source fixtures cover duplicate names, unknown types and member type compatibility.
- Union now has an explicit C-like shared-storage contract: Semantic does not track an active member and permits reading a different declared member. The resulting reinterpretation is target-ABI-dependent, not a portable conversion or safety guarantee.
- Added source regressions for cross-member read/write, unknown Union member, incompatible member write and unknown member type. Struct and Union Semantic checks pass the green branch-head C workflow (73/73 CTest; ASan/UBSan and Valgrind also green).
- Updated the normative syntax reference and AST syntax matrix. Union layout/ABI and OIR representation remain open.


### Semantic checkpoint — Enum scan constructor binding — 2026-11-12

- `scan` constructor patterns now resolve against the enum type of the subject expression. Unknown variants and constructor patterns on non-enum subjects produce diagnostics.
- Payload bindings are matched positionally to the variant's declared fields; each local binding receives the corresponding field type. Incorrect payload arity, invalid binding node kinds and bare matching of payload-bearing variants are rejected.
- Bare variant identifiers are treated as tag matches only when the enum variant has no payload; other identifiers remain ordinary pattern bindings.
- Added direct Semantic AST regressions for valid typed payload binding, unknown variant, wrong payload arity and invalid bare payload-variant matching.
- Updated the syntax reference and coverage rows. Constructor expression calls and exhaustive enum scan coverage are implemented and pass the green branch-head C workflow. Non-enum structural pattern semantics remain open.


### Semantic checkpoint — Enum scan exhaustiveness — 2026-11-12

- Added an explicit `has_guard` field to `ASTScanArm`; Parser records whether an arm came from a `when` clause instead of relying on ambiguous `AST_IF` body shape.
- Enum scans now detect repeated unguarded variant arms and report every uncovered declared variant. Guarded arms do not count toward exhaustive coverage; an `else` arm suppresses missing-variant diagnostics.
- Added Semantic AST fixtures for exhaustive coverage, unknown/malformed patterns, duplicate variants, guard-only coverage and else fallback.
- Constructor expression resolution, positional/named payload argument validation and enum SemanticResult annotations are implemented; the complete branch-head C workflow passes. OIR representation and independent Verifier rules remain open.


### Semantic checkpoint — Enum constructor expressions — 2026-11-12

- Calls shaped as `EnumType.Variant(...)` are now resolved before Group method dispatch, preventing the enum type qualifier from being misdiagnosed as a runtime value/member receiver.
- Constructor resolution verifies that the enum exists and the variant belongs to it. Positional payloads follow declaration order; named payloads resolve by declared field name.
- Added checks for unknown variants, argument count, payload type compatibility, unknown named fields, duplicate named fields and omitted named fields. The call and callee receive SemanticResult annotations as enum-valued constructor expressions.
- Added direct AST regression fixtures for valid positional/named construction and invalid variant, arity, payload type and named-field cases. Enum Semantic remains partial for discriminant representation and recursive payload type-expression compatibility.
- Fixtures are committed but have not been compiled or executed in this workspace; CI remains unverified.


### Semantic checkpoint — Group method uniqueness regressions — 2026-11-12

- Added source regressions for duplicate public method aliases, duplicate implementation function names across aliases, and a method implementation name colliding with a direct Group function.
- Existing coverage also exercises inferred/explicit `self`, static versus instance dispatch, calls before declaration, external-scope Group-qualified calls, unknown methods, argument count/type, and malformed method AST payloads.
- Group / method Semantic remains partial (`~`): the current C test suite passes, including uniqueness regressions. Receiver visibility and the remaining signature contract are still open; overload behavior is not inferred from duplicate-name rejection.


### Semantic checkpoint — implicit receiver argument mapping — 2026-11-12

- Fixed named-argument parameter lookup for instance methods: the implicit `self` parameter is skipped when resolving caller-supplied names, while the resolved parameter index retains the receiver offset for type validation.
- Added regressions proving `instance.method(value: 7)` resolves the first explicit parameter and that callers cannot pass `self:` as a named argument.
- Documented the object/static method contract and Group-owned nominal type visibility. The green branch-head C workflow verifies the receiver-offset named-argument mapping and rejects caller-supplied `self:`; Group / Method remains partial because other signature-contract details remain open.


### Pointer/reference Semantic regression checkpoint — 2026-11-14
- Corrected the nested-reference test fixture: `&*T` is not an active source type spelling in the current grammar (`*T`, `**T`, and `&T` are the supported forms). The fixture was removed rather than silently broadening the language grammar.
- The remaining supported-form tests verify pointer/reference distinction, base/depth compatibility, function parameter/return compatibility, pointer and reference dereference, rejection of dereferencing a non-pointer, raw-pointer pointee assignment, immutable shared-reference write rejection, and pointee assignment type mismatch.
- GitHub Actions run [43647987014](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43647987014) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan and Valgrind).
- This is a verified regression checkpoint only. Borrow provenance and owner tracking, shared-borrow conflict enforcement, local-reference escape/lifetime checks, `&mut T`, nullability, and target ABI remain incomplete. The Pointer/reference Semantic row stays partial.


### Pointer/reference model decision — 2026-11-15

- Approved a two-level model: C-like raw `*T` remains available for explicit low-level memory access, while safe references use `&T` (shared immutable) and `&mut T` (exclusive mutable).
- Approved borrow-expression spellings: `&value` and `&mut value`. Shared borrows may coexist; writes through the owner are blocked while shared borrows are active. A mutable borrow is exclusive: no simultaneous shared/mutable borrow or owner access is allowed.
- Safe references must not outlive their source owner's lexical lifetime. References escaping a scope or returned from a function require source-lifetime validation; invalid/unknown provenance must not be accepted as safe.
- Raw pointers do not receive automatic null, bounds, aliasing or lifetime guarantees. Pointer arithmetic, nullability contract, unsafe-region syntax and target ABI remain separate design items.
- This is a language-design approval only. The current Parser still does not produce borrow expressions; AST representation, provenance tracking, conflict checks and escape/lifetime diagnostics are pending. The Pointer/reference Semantic row remains partial and must not be ticked yet.

## Pointer/reference Semantic checkpoint — compound assignment — 2026-11-15

- Compound writes through unary dereference now apply the same immutable shared-reference restriction as ordinary assignment. `*r += 1` is rejected for `&T`; `*p += 1` remains accepted for raw `*T`.
- Regression fixtures cover ordinary and compound assignment through immutable references and compound assignment through raw pointers.
- The first test run exposed that the compound-assignment path did not enforce the immutable-reference rule. The Semantic check was added to the compound-assignment branch; this was a genuine semantic fix, not a test expectation adjustment.
- GitHub Actions run [43649025246](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43649025246) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- Expanded the regression matrix to `-=`, `*=`, `/=` and `&=` through immutable references, plus `&=` through raw pointers. The syntax-reference documentation and dashboard updates each passed their own five-job workflows ([43649382891](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43649382891), [43649367036](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43649367036)); the expanded test commit passed all five jobs in [43649444956](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43649444956).
- Pointer/reference Semantic remains partial. The current grammar declares `&T` types but does not yet provide a source expression that creates a borrow from an owner; `addr()` returns `u64`. Borrow provenance, shared/exclusive conflict checks, local-reference escape/lifetime validation, `&mut T`, nullability and target ABI must remain open until the language-level borrow construction contract and AST representation are specified.

#
## Pointer/reference Semantic checkpoint — aggregate-root provenance — 2026-11-15

- The Semantic borrow registry previously tracked only a direct identifier owner even though Parser/Semantic accepted member and index lvalues. This left &point.field and &items[index] without conflict tracking.
- Added root-owner resolution for identifier/member/index lvalues. The initial policy is deliberately conservative: every field/index of one aggregate shares the same borrow unit, so disjoint fields or indices cannot bypass shared/exclusive conflicts.
- Assignment checks now resolve the same root owner, preventing writes through another member or index while any borrow of that aggregate is active.
- Safe borrows rooted in raw-pointer dereferences or computed lvalues without a statically known owner are rejected with a Semantic diagnostic rather than silently accepted without provenance.
- Added nine regression cases covering array-index conflicts, writes through other indices, Struct-member conflicts, multiple shared member borrows, and fail-closed raw-pointer dereference borrowing.
- Implementation commit: c37853cf563dee45fbd68c1d2c60337afb2941f4.
- Initial CI run [43667759390](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43667759390) built successfully but exposed one duplicate-diagnostic regression (72/73). The provenance registration was corrected to defer non-lvalue errors to the unary-borrow validator; fix commit: `bae218a6202dbda93005c8df654529e9fe46bd39`.
- Follow-up CI run [43667995370](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43667995370) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Ubuntu and ASan/UBSan each passed 73/73 CTest cases; Valgrind reported 0 errors. The aggregate-root provenance slice is verified, but the overall Pointer/reference Semantic row remains partial (~) because the remaining items in the table are still open.


## Pointer/reference Semantic checkpoint — exclusive owner access — 2026-11-15

- Exclusive mutable borrow now blocks reads through the original owner identifier and through member/index paths rooted in that owner. Shared borrows continue to permit reads.
- Borrow-operand traversal is tracked separately, so constructing a borrow is not misdiagnosed as an ordinary owner read; the borrow registry remains responsible for overlap diagnostics.
- Assignment-target traversal is tracked separately from RHS reads. A borrowed owner used as the target receives the write diagnostic without an additional false read diagnostic for its LHS or same-owner RHS.
- Added five regression cases: direct owner read during exclusive borrow (reject), owner read during shared borrow (allow), Struct member read (reject), array index read (reject), and assignment diagnostic de-duplication.
- Added and explicitly initialized SemanticContext state for borrow operand depth, assignment target depth, and assignment guard owner. Valgrind initially caught these fields as uninitialized; semantic_init now sets them to zero/NULL.
- Verification: GitHub Actions run [43668478300](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43668478300) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind). Ubuntu and ASan/UBSan each passed 73/73 CTest cases; Valgrind completed with 0 errors.
- The overall Pointer/reference Semantic row remains partial (~): reference reassignment, temporary call borrows, field/element-granular provenance, raw-pointer aliasing, outer-scope escape/lifetime, nullability and target ABI remain open.


## Pointer/reference Semantic checkpoint — reassignment and local lifetime — 2026-11-15

- Reference bindings may be reassigned from a new borrow expression. The previous owner binding is released only after the new owner, type and conflict checks succeed.
- Shared reference copies are supported and increment the same owner borrow count; rebinding releases the target's previous borrow first. Exclusive mutable reference copies are rejected to prevent aliasing.
- Copying/rebinding a stored reference through member, index or pointer-dereference lvalues is fail-closed rejected until aggregate storage provenance is modeled.
- A borrower cannot outlive its owner: binding/rebinding is rejected when the borrower scope is shallower than the owner scope.
- Scope exit and semantic_destroy now release all borrow links before freeing any Slot, preventing cleanup order from dereferencing an already-freed owner. A regression fixture covers a reference declared before its later owner.
- Added six regression cases for previous-owner release, new-owner tracking, shared-copy provenance, exclusive-copy rejection, inner-owner escape rejection and cleanup order.
- CI run [43668940035](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43668940035) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Ubuntu CTest passed 73/73; Valgrind reported 0 errors.
- Pointer/reference Semantic remains partial (~): field/element-granular provenance, temporary call borrows, raw-pointer aliasing, function return/parameter lifetime relationships, nullability and target ABI remain open.


## Pointer/reference Semantic checkpoint — safe-reference return origins — 2026-11-15

- Safe references to function-local storage may not be returned. Both direct borrow expressions (for example, &local) and local reference bindings whose owner is local are rejected.
- Direct forwarding of a reference parameter is preserved for compatibility; function parameters are explicitly marked on their Slot declarations. References rooted in global/static storage are also accepted.
- Returning a reference from an opaque call or an origin that cannot be proven is rejected conservatively.
- Added three regression cases: direct local-reference return (reject), local reference-binding return (reject), and reference-parameter forwarding (allow).
- The first run rejected the established parameter-forwarding case; the follow-up retained it using explicit parameter provenance rather than blanket rejection.
- CI run [43669434570](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43669434570) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Ubuntu CTest passed 73/73; Valgrind reported 0 errors.
- Pointer/reference Semantic remains partial (~): explicit lifetime annotations, call-return and aggregate-contained reference provenance, temporary call borrows, raw-pointer aliasing, nullability and target ABI remain open.

## Pointer/reference Semantic checkpoint — reference reassignment and stable return origins — 2026-11-15
- Reference reassignment now releases the prior borrow only after the replacement borrow has passed owner, scope and conflict checks; shared-reference assignment copies owner provenance and updates counts. Exclusive mutable references cannot be copied. Stored-reference assignment through member/index/pointer-dereference remains fail-closed.
- Safe-reference returns reject local owners and local reference bindings, while direct reference-parameter forwarding and global/static roots are accepted. Call-produced/opaque reference origins remain rejected pending call-return provenance.
- Added regression coverage for reassignment releasing/tracking owners, shared reference assignment, mutable-reference reassignment, mutable-copy rejection, scope escape and cleanup order; return-origin tests cover local rejection and parameter forwarding.
- CI run [43669798077](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43669798077) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind); Ubuntu CTest 73/73 and Valgrind 0 errors.
- Pointer/reference Semantic remains partial (~): field/element precision, temporary call borrows, raw-pointer aliasing, explicit lifetime annotations, aggregate-contained reference provenance, nullability and target ABI remain open.


## Semantic checkpoint — implicit function type variable `t` — 2026-11-15

- The standalone type placeholder `t` is distinct from the reserved declaration prefix `t:`. The normative syntax reference now records this distinction and the current function-signature rule.
- Repeated standalone `t` parameters in one signature share one call-site binding. The first argument corresponding to a `t` parameter establishes the concrete type; subsequent `t` arguments must be compatible.
- A function return type `t` is inferred from the argument corresponding to the first `t` parameter, rather than blindly from the first call argument. Positional and named argument mapping are covered.
- Regression cases cover valid `identity(7)`, valid `sum(2, 3)`, rejection of `sum(2, "wrong")`, and return inference from a later `t` parameter using positional and named arguments.
- GitHub Actions run [43650163515](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43650163515) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- Semantic remains partial: only standalone `t` is covered. Nested pointer/reference type variables, aggregate element variables, generic scope constraints and broader unification remain open.

### Semantic checkpoint — Map and Vec types — 2026-11-15

- Map index reads retain the conservative `any` type; writes permit heterogeneous values. Regression tests cover Map parameter compatibility, string and numeric keys, heterogeneous writes/reads, and rejection of writes through a constant Map binding.
- Map key-type restrictions/hashability remain deliberately open: the normative syntax reference does not define a whitelist. `map<...>` generic syntax and runtime storage, ownership and copy behavior are not claimed complete.
- Vec2/Vec3/Vec4 Semantic validation now has regression coverage for fixed initializer dimension, numeric components, same-dimension component-wise arithmetic (`+`, `-`, `*`, `/`, `%`, `^^`), unary negation, and compound arithmetic (`+=`, `-=`, `*=`, `/=`). Scalar mixing, cross-dimension operations and invalid compound assignments are rejected.
- Map test coverage passed all five CI jobs in [43650535595](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43650535595); normative Map documentation passed [43650735582](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43650735582). Expanded Vec negative regressions passed all five jobs in [43650721958](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43650721958).
- Vec Semantic is closed for the documented fixed-size component-wise contract; OIR/SIMD representation and backend lowering remain later-stage work. Map Semantic remains partial because key constraints are not yet defined.

## Pointer/reference Semantic checkpoint — call-scoped temporary borrows — 2026-11-15

- Added temporary borrow tracking to function/method argument validation for direct `&owner` and `&mut owner` arguments when the corresponding parameter is a reference type. Borrow conflicts are checked against persistent owner state and earlier arguments in the same call; shared/shared is permitted, shared/exclusive and exclusive/exclusive overlap is rejected.
- Temporary borrow counters/flags are released after argument processing in reverse acquisition order, including calls whose arguments produce Semantic diagnostics. Existing reference identifiers reuse their already-tracked binding rather than acquiring a duplicate direct-owner borrow.
- Added regressions: shared call borrow conflicts with active mutable borrow; mutable call borrow conflicts with active shared borrow; two shared call arguments are accepted; overlapping mutable/shared arguments are rejected; named shared and mutable borrows are accepted; temporary exclusive borrow is released before the next statement; mismatched borrow mutability emits type+borrow diagnostics.
- Normative syntax reference now documents call-scoped borrow lifetime and mutability matching.
- Implementation commit: `d39689744813a7726db20a28bdc99d02eb5fcbd0`; tests: `a6e0ae676c81cfe13df609db6c9df9e8f41d28cf`, registration correction: `ee84e0713cf997825dbe265208ec79631d45038a`, named/release regressions: `8b6dc132a059a76ee766c8bca5e169c4b55d8ce6`, mutable/named mode regressions: `58cc636212bf00a6b96ec7a91972875172c6c2ed`, diagnostic expectation correction: `4d39aa5813bb209f3c26eb687ba5c88aee2709d7`; syntax: `3fa343be3715752086c42ea8cb33dca7e08d3656`.
- GitHub Actions run [43696760348](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43696252076) passed all five jobs (Ubuntu, Windows, macOS, ASan/UBSan, Valgrind). Call temporary-borrow regressions are verified. This does **not** complete the full pointer/reference Semantic row: field/element-granular provenance, raw-pointer alias analysis, explicit lifetime annotations, aggregate-contained reference origins, nullability and target ABI remain open.

## Pointer/reference Semantic checkpoint — call-return reference parameter provenance — 2026-11-15

- Direct named-function calls and Group instance-method calls can now carry a returned reference parameter's actual owner and borrow kind into a caller-side reference binding. This covers direct `&owner` / `&mut owner` arguments and already-tracked reference identifiers.
- Return-origin analysis requires the supported return paths to resolve consistently to the same reference parameter. Positional and named arguments are mapped back to the corresponding parameter; Group instance methods exclude the implicit `self` receiver from explicit argument mapping. Shared and exclusive mutable provenance are preserved.
- A returned shared reference keeps the owner shared-borrowed; a returned mutable reference keeps the exclusive borrow active. Later owner access or a conflicting borrow is rejected. Opaque/computed origins, non-reference parameter returns and inconsistent return parameters fail closed.
- Regression coverage includes direct shared and mutable borrows, forwarding an existing reference binding, named-argument mapping, consistent conditional returns, inconsistent conditional return origins, an opaque/invalid return source and a Group instance-method return.
- Implementation: `5fe747422b46ea2311223d9181ab6b4eb78cdb6e`; structured return-path coverage: `9efeb3fd1b16b5199658eda91211b45068815c38`; regression additions and correction: `12ff677d70e053f7904b2a4100cd55eb7541902e`, `0e589d1c19cb5e49e6b46c8eb93a367616386377`; Group instance-method support: `082c2dc495ffd9b18ef6125515135dcbfc9514b2`; method regression: `c2a4f8dae6b71c5a0b46d568f16f4107376d7bf5`.
- GitHub Actions run [43699775775](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43699775775) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. Ubuntu CTest passed 73/73; Valgrind reported 0 errors.
- Pointer/reference Semantic remains partial (~): field/element-granular provenance, raw-pointer alias analysis, explicit lifetime annotations, aggregate-contained reference origins, nullability and target ABI remain open. This checkpoint does not close the full pointer/reference row.
- Group instance-method extension CI run [43700236363](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43700236363) passed all five jobs; Ubuntu CTest passed 73/73 and Valgrind reported 0 errors.


## Pointer/reference Semantic checkpoint — projection-aware borrow paths — 2026-11-15

- Borrow conflict tracking now records a projection path relative to the root owner: struct member steps (.field), constant array indexes ([N]), dynamic-index wildcard ([*]) and union storage projection (.*).
- Different struct fields and different known constant indexes are independent. The same field/index, a root or common ancestor path, and any overlapping descendant conflict according to shared/exclusive borrow rules.
- Dynamic indexes conservatively overlap every index. Raw-pointer dereferences and computed lvalues have unknown provenance; they are not accepted as safe borrow sources. Unknown paths are treated as overlapping when checked against active borrows.
- Every member projection of a union is normalized to the same .* storage path, including nested union members. This preserves the independent sibling-struct-field case while correctly rejecting borrows through distinct members of the same union.
- Function-call temporary borrows use the same path-overlap rules against persistent borrows and earlier arguments in the same call. Conflict diagnostics report the requested path, active borrow name/path and a scope/reassignment suggestion.
- Regression coverage includes independent struct fields and constant indexes, same-field/same-index conflicts, dynamic-index conservatism, nested union-member conflicts, independent outer sibling fields, disjoint temporary call borrows and overlapping temporary call borrows.
- Implementation commits: 5f48abe81934105e4e21a9ad40689bc7da2dff12, c540d89fb886f88f9644b7c97ce80bd555c30303, 230cd2ee6e3a3bcd1057f7d83ecd614a1ba4bb0e, 814fad46aedd50a13b75b14ef5d3bfd6352ffc76, 440519552fef42841e870bbfe60d797109c5d035.
- GitHub Actions run [43711392134](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43711392134) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- This closes the field/element projection precision slice only. Pointer/reference Semantic remains partial (~): raw-pointer alias analysis, explicit lifetime annotations, aggregate-contained reference origins, function-value call provenance, nullability and target ABI remain open.


## Pointer/reference Semantic checkpoint — aggregate-contained reference fail-closed boundary — 2026-11-15

- Struct and union fields whose type is a safe reference (&T or &mut T) are rejected because the current Semantic model does not store per-field borrow owner, projection and lifetime metadata.
- The rejection follows NewType aliases and recursively checks nested named structs/unions, preventing a reference field from being hidden inside another aggregate.
- Diagnostics identify the aggregate and field and suggest keeping the reference in a local reference binding until aggregate provenance/lifetime tracking is implemented. The check is applied to both Struct and Union declarations.
- Regression coverage includes shared and mutable reference fields, a NewType alias to a reference, a union containing a reference nested inside a struct, a struct containing a reference nested inside another struct, and the existing stored-reference member-assignment rejection.
- Implementation commits: a6c0a6ef8180a29bea686adad470d7316d6a2fbe, df34a678ea1877d2ee0e37852cc376f4143540af, 4da722ecb138d096feeda09102f64ca2b161cf98, 63168869b883e0fcca24aea34a4d9e0deb0c29dd, eb49ad428890cd808d5ee5a7aa713aeaafa2bb92.
- GitHub Actions run [43712781704](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43712781704) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- This is a fail-closed safety boundary, not aggregate reference support. Aggregate-contained reference provenance remains open. Raw pointers intentionally have no automatic alias/lifetime/null/bounds guarantees; explicit unsafe-region syntax, pointer arithmetic, nullability contract and target ABI remain separate design items.


## Pointer/reference Semantic checkpoint — reference parameter origin and scope escape — 2026-11-15

- Reference parameters and global reference bindings now act as non-owning lifetime-origin anchors for reference aliases whose concrete local owner is not available to the current function.
- Shared-reference local initialization/reassignment preserves the origin anchor. A supported direct-function or Group-method call that returns the same reference parameter propagates the caller argument's owner/projection or parameter/global origin into the result binding.
- A reference derived from a function parameter cannot be stored in a global or other binding whose scope outlives that origin. The failed reassignment preserves the target's previous binding; the diagnostic identifies source, target and origin scope and includes a corrective suggestion.
- Return-origin analysis remains deliberately conservative: direct return of the same reference parameter and global/static reference origins are supported; return through a local alias is not yet recognized by call-return mapping and is rejected. Unknown mutable-reference aliases are not copied.
- Regression coverage includes local shared aliases of reference parameters, forwarding a parameter through a supported call, direct parameter-to-global escape, local-alias-to-global escape, call-return alias-to-global escape, rejection of local-alias return and source-location/suggestion assertions for the escape diagnostic.
- Implementation commits: 1d10681d1a046c565305454d6dea5926a24a7beb, 4e1555162d3a38eff18ff295c820435c06aa776a, 2463b2909606ae504e9aaeb376cde9209cb63730.
- GitHub Actions run [43713558032](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/43713558032) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- Pointer/reference Semantic remains partial (~). Aggregate-contained reference storage, function-value return-origin mapping, local-alias return-origin inference, explicit lifetime extensions, nullability and target ABI remain open. Raw-pointer alias/lifetime/null/bounds guarantees are intentionally outside the safe-reference contract; explicit unsafe-region syntax and pointer arithmetic remain separate design items.


### EXF / imported external symbol contract — 2026-11-19

- Normative rule clarified: symbols must be known to Semantic before use, either through a preceding explicit `exf:` declaration or a verified imported Module Interface publishing the symbol as PUBLIC/EXPORTED. Imported public symbols do not need duplicate EXF declarations.
- Linker-only symbol discovery is not Semantic validation. Private symbols stay hidden; alias/namespace qualification, collisions, ambiguity and call signatures are Semantic responsibilities.
- Current state remains **~ / integration gap**: import bundle is built in the Semantic stage but the Semantic import environment is not attached to the resolver. End-to-end imported-call behavior is not verified.
- Detailed contract and implementation order: [SEMANTIC_COMPLETION_PLAN.md](../../semantic/SEMANTIC_COMPLETION_PLAN.md), normative syntax: [docs/language/syntax-reference.md](../../language/syntax-reference.md#15-exf--external-function-declarations-ve-linkage).


### SEM-001 — import environment attachment checkpoint (2026-11-19)

- [x] Borrowed read-only import-environment pointer/API added to SemanticContext.
- [x] Semantic stage initializes and attaches the job-local environment from the verified import bundle.
- [x] Cleanup order preserves environment and backing bundle/interface lifetimes.
- [x] Semantic stage links the import-environment library.
- [ ] Alias/namespace symbol resolution in AST_MEMBER_ACCESS calls.
- [ ] PUBLIC/EXPORTED access enforcement and local/import ambiguity policy.
- [~] Bounded imported function-relation enumeration API and unit test added; exact-head CI pending. Full signature validation is not connected.
- [ ] End-to-end positive/negative import-call tests and exact-head CI.
- **Status:** environment attachment and relation-enumeration groundwork implemented; resolver integration and imported calls are not yet supported/verified.


- CI checkpoint `2a63c5c7` built and linked the Semantic import environment; import-environment unit test (23) and Semantic stage DLL test (51) passed on Ubuntu. Overall CI is **not green**: CTest/ASan report unrelated test 68 callback/NewType safe-reference merge failure; Windows/Valgrind final state still requires inspection. Imported symbol resolution remains unimplemented.


### Correction / latest Semantic checkpoint — 2026-11-19

- The earlier 'import environment not attached' note is historical. Attachment, job-owned initialization/cleanup and DLL linkage are now implemented and were compiled in CI run 44444419211; tests 23 and 51 passed on Ubuntu.
- Added bounded read-only imported interface relation enumeration for function-parameter metadata. This is groundwork only; no qualified imported function call is yet resolved by Semantic.
- Run 44444419211 finished with all five jobs failed at the CTest phase. The four platform/sanitizer runs identify test 68 (semantic_checks_valid_and_undefined_symbols) as the callback/NewType safe-reference classifier regression. Valgrind Memcheck log entries show zero reported memory errors, but its CTest step failed and the job is not green.
- Root cause: callback function signatures containing safe-reference parameters/results were misclassified as aggregate storage. Commit 4b27cc6bed4c44a7416385a45a1eb3bfe5bb92d4 changes the classifier so a function signature is not treated as reference storage. Existing callback control-flow test covers the failure.
- Relation API commits: 92e153a3423b9af16990e419375ae08594d472d3, 5ae53c9e6c610529c7b932ef369cfd7c0d606d69, 48617e2883487053ec42cb867ef02ca9bd45a11a.
- Latest exact-head CI is still pending. Keep Semantic/SEM-001 open; no completion checkbox is advanced.


### Callback type safety refinement — 2026-11-19

- Callback function signatures are no longer misclassified as stored safe references, so a local RefGetter NewType binding can be analyzed by callback target/control-flow rules.
- Safe-reference callback contracts are still rejected where the contract is erased or crosses an unverified ABI: EXF/extern declarations and calls, variadic arguments, and any-typed arguments. The any check still traverses aggregate/tuple expressions.
- Added a regression that rejects passing a reference-bearing callback contract through any. Existing tests cover the local callback control-flow case and extern callback boundary.
- Commits: 4b27cc6bed4c44a7416385a45a1eb3bfe5bb92d4, b83088b8a5224b043810796128ee4df78bdf2e74, c927e06f76a12a064df5b84441e8580aeb92a57b, 6f3f1358a6a7715fb6aa957722e08e0f384b382d.
- This correction is awaiting exact-head CI; Semantic and SEM-001 remain open.


### Callback ABI boundary recursion — 2026-11-19

- ABI boundary detection now recursively inspects NewType aliases and aggregate/array members for either safe-reference storage or callback signatures containing safe references. Storage classification remains separate, so a local callback type is not rejected merely because its signature contains &.
- any arguments retain AST expression traversal (including tuple/aggregate contents) and additionally reject reference-bearing callback contracts.
- Added aggregate extern regression: a struct containing a callback NewType with a safe-reference parameter cannot cross an extern boundary.
- Commits: ab83d6a97eadc69e8dd838662855c8835c1c128c; 83fa8fdda04200a24f674e0c42a1b17b43b88158.
- Exact-head CI remains pending; SEM-001 and Semantic are open.


### SEM-001 progress — qualified imported function calls — 2026-11-19

- [x] Semantic resolver path for `alias.function(...)` and `namespace.function(...)` attached to the verified import environment.
- [x] PUBLIC/EXPORTED flag enforcement and explicit diagnostics for missing/ambiguous/non-function exports.
- [x] Imported return/parameter type metadata read from interface type/relation records; parameter ordinals checked for uniqueness and contiguous ordering.
- [x] Reuse of normal local function argument validator through temporary borrowed signature views; no imported symbol is inserted into local Slot storage.
- [x] Direct Semantic test cases added for alias, namespace, named args, wrong type, missing symbol, wrong count and non-public/exported symbol.
- [x] Execute direct Semantic tests and all platform/sanitizer CI on exact branch head; run `44652106466` passed all five jobs and 74/74 CTests.
- [ ] Add real Semantic Stage DLL end-to-end tests with actual OIR import/interface artifacts.
- [ ] Import default-argument/variadic metadata; current interface relation schema does not preserve these declaration properties, so imported calls currently require all fixed parameters.
- [ ] Resolve imported values and nominal types; implement unqualified-import collision policy and imported type closure checks.

**Current status:** qualified imported function-call resolver and direct fixtures are CI-verified. SEM-001 remains open; do not advance to OIR.


### Import selector collision guard — 2026-11-19

- [x] Reject a qualified import alias/namespace that collides with a local declaration in the active scope chain; added a regression for local `m` versus `use math as m`.
- [ ] Broader unqualified import injection and imported type/value collision policy remain pending.
- Latest resolver/test commits: `78c92db949baf68a9040e1e59150d03d9fa07082`, `1fe4d59be79650064861c778116fe4fc9feeff64`.
- CI was later recovered through the public Actions API: run `44448590891` exists for the current checkpoint and failed at CTest (test 68). See the CI correction section below; code/test additions are not verified.


### Imported reference-return safety — 2026-11-19

- [x] Reject imported functions whose return type is a safe reference or callback contract containing safe references when cross-module return-origin metadata is absent.
- [x] Recursively inspect imported type base chains and aggregate-field relation metadata; fail closed for missing/unpublished nominal return-type metadata and malformed symbol tables.
- [x] Added direct regression for an imported `&i32` return.
- [ ] Run the direct Semantic tests, full platform/sanitizer CI and real Semantic Stage DLL import integration tests. No CI run/status is available for the current branch head; these checkboxes record implementation/test additions only.


### CI verification correction and current failure — 2026-11-19

- The prior claim that no CI run existed was incorrect: the available workflow-run connector only surfaced PR-triggered runs, while this commit was validated through a push-triggered run.
- Run **44448590891** for head `abe7fc6a5a8924109304be0bec7a4bde751edb11` (push) completed with failure.
- Build/configure steps succeeded on Ubuntu, macOS, and Windows; the CTest step failed on all three platforms.
- ASan/UBSan build succeeded, but its CTest step failed with the same failing test.
- Valgrind build succeeded; CTest under Valgrind also failed because the same semantic test fails.
- Failing test: **68 — semantic_checks_valid_and_undefined_symbols**. Summary: **72/73 passed (99%)**, 1 failed.
- Root diagnostic in the failure: `check_safe_reference_type_erasure_semantics()` expected one error for `f:main(owner!i32) { v:dynamic!any = &owner; }` but received two. Expected diagnostic at 1:37: safe reference cannot be stored in `any`; extra diagnostic at 1:21 is `Unknown Message`. This needs investigation; do not mark CI green or Semantic complete.
- Valgrind summaries showed no memory errors in sampled individual test logs, but the CTest job itself failed; do not treat the Valgrind job as passing.
- The imported-call resolver fixtures are included in test 68, so they cannot be considered verified while this aggregate Semantic test fails.
- **Action-query issue:** use the public Actions API run listing by branch (push event included) rather than the PR-filtered workflow-runs connector for CI status checks. The workflow is triggering normally.
- Next: isolate the second diagnostic at line 1:21, fix only after source inspection, then rerun CI and review the complete platform/sanitizer results.


### CI diagnostic refinement — 2026-11-20

- Extra error located at function parameter `owner` (1:21), not the safe-reference assignment. Expected type-erasure diagnostic remains at 1:37; both use semantic error code `3002`.
- Root cause still unconfirmed: parameter validation or diagnostic message lookup/catalog needs source inspection. Repeated `Unknown Message` output is noisy but only the two-vs-one mismatch currently blocks test 68.
- No code change; SEM-001 remains pending and OIR is still gated.


### Exact-head verification — imported selector collision regressions (2026-11-20)

- Added direct Semantic negative regressions for duplicate import aliases, duplicate namespaces, and alias/namespace cross-collisions. Each malformed selector configuration must produce one actionable Semantic error rather than selecting an arbitrary dependency.
- Commit: `c58592567af8b40e99cb6d56f1be32d43886684e`.
- CI run [44652106466](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44652106466) completed successfully: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind all green; 74/74 CTests passed.
- This verifies direct resolver behavior only. Real Stage DLL imported-call artifact integration and the remaining SEM-001 items stay open.


### Semantic declaration binding — SEM-002 in progress (2026-11-20)

- Fixed initializer name lookup for `v:` declarations: the declaration under construction is hidden while its initializer is resolved and type-checked, so an inner shadow can read the outer binding and a declaration cannot resolve itself accidentally.
- Added positive/negative regressions for valid shadow initialization, self-reference without an outer binding, and an initializer whose type must be resolved from the outer binding.
- `SemanticContext.initializing_slot` is initialized and its lifetime is restored after the complete initializer validation path.
- Exact-head code/test commit `580a0b461a333c938981847972a8b8fedc495b40`; CI [44655165110](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44655165110) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; 74/74 platform CTests passed; Valgrind error summary is zero.
- SEM-002 remains **IN_PROGRESS** while inferred/global/local declaration cases and immutable/compile-time binding edge cases are audited. General path-sensitive definite initialization remains in SEM-010.


### SEM-002 declaration initializer regression update (2026-11-20)

- Additional negative cases now cover explicit and inferred `v:` self-reference, immutable `m:` self-reference and compile-time `c:` self-reference.
- Invalid initializers retain the specific underlying diagnostic without an additional redundant “type cannot be determined” message.
- Valid nested shadowing resolves the outer binding during initializer type checking; the new declaration becomes visible only after initializer validation.
- Exact-head commit `f707fb87b044a5a7ecf2607f359ffc04f5bec236`; regression matrix `771c2d5080c0a2b7902a0057a8b4d4eb86a9b976`. CI [44656105229](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656105229) passed all five jobs and 74/74 CTests on Windows, Ubuntu and macOS; ASan/UBSan and Valgrind were clean.
- SEM-002 remains **IN_PROGRESS** pending the remaining declaration/binding audit; no OIR progression is authorized.


### SEM-002 diagnostic cascade correction (2026-11-20)

- A regression for an unknown declared type exposed a second, redundant initializer mismatch after the primary unknown-type error. Semantic now records errors from type-expression validation and suppresses the generic initializer mismatch when the declared type is already invalid.
- The final declaration matrix covers inferred and explicit variables, same-scope redeclaration, unknown types, compile-time constant redeclaration, and invalid self-initializers for `v:`, `m:`, and `c:`.
- Exact-head CI [44656105229](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656105229) passed all five jobs; 74/74 CTests passed and Valgrind reported zero errors.


### SEM-002 malformed declaration and initialization gate update (2026-11-20)

- Added malformed-AST coverage for an `m:` declaration whose initializer is missing; the Semantic checker must report the required-initializer error.
- Final declaration matrix includes inferred/explicit `v:`, nested shadowing, self-reference, same-scope redeclaration, unknown types, immutable `m:`, compile-time `c:` and malformed AST.
- Read-before-initialization is separated by responsibility: safe-reference/raw-pointer state belongs to SEM-005; path-sensitive ordinary-variable flow belongs to SEM-010. SEM-002 remains focused on declaration legality and binding.
- Exact test commit `32177ebfe069c3dc6dfd3aff2be05d2ddf3434eb`; CI [44656453773](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656453773) passed all five jobs, 74/74 CTests and Valgrind with zero errors.
- SEM-002 is now **VERIFIED** after the normative syntax cross-check and malformed-AST coverage. SEM-003 — primitive, named and composite type system — is the next active package.


### Semantic phase gate — SEM-002 verified (2026-11-20)

- Declaration forms `v:`, `m:` and `c:` are cross-checked against the normative syntax reference, including global/local visibility, nested shadowing, initializer binding, required initializers, immutability and compile-time-only constraints.
- Added malformed-AST coverage for missing `m:` initializer and unnamed declarations; source-level coverage includes global/local constants, inference, duplicate bindings, unknown type, invalid self-reference and initializer mismatch.
- Exact test commit `4aa4401fad8a23e77c5b0980d8b959a3eee803e1`; CI [44656744444](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44656744444) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; 74/74 CTests passed, Valgrind zero errors.
- **SEM-002 VERIFIED. SEM-003 IN_PROGRESS.** OIR remains gated by the remaining Semantic work packages.


### SEM-003 recursive type validation — in progress (2026-11-20)

- Semantic now rejects by-value recursive struct/union fields and fixed-array recursive fields, preventing infinite inline type layouts.
- Raw pointer indirection and dynamic-array storage break the inline cycle and are accepted.
- Added tests for self-referential NewType, direct recursive struct/union, fixed-array recursion, and valid pointer/dynamic-array recursion.
- Exact-head code commit `def6d50612a78af44918f3295625ec38166fd06e`; CI [44658186976](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44658186976) passed all five jobs and 74/74 CTests; Valgrind reported zero errors.
- SEM-003 remains **IN_PROGRESS** pending primitive spelling/result mapping, nested type expressions, NewType chain metadata and malformed type-expression audit.


### SEM-003 primitive type matrix cross-check (2026-11-20)

- Normative type list now matches C Semantic support: signed/unsigned integers through 128-bit, `f32/f64/f128`, `d32/d64/d128`, `bit`, `byte`, `Nbit/Nbyte`, `char`, `bool` and `str`.
- Corrected stale documentation: 128-bit types are implemented; hexadecimal values use `0x` literals and `hex` is not a storage type.
- Added tests for valid `char` and rejected `hex` storage type. Existing tests cover 128-bit and decimal arithmetic plus fixed bit/byte representations.
- CI [44658543349](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44658543349) passed all five jobs and 74/74 CTests; Valgrind reported zero errors.
- SEM-003 remains **IN_PROGRESS** for nested type expressions, NewType identity/base metadata and malformed type-expression validation.


### SEM-003 NewType identity and nested generic types (2026-11-20)

- Added chained NewType identity regressions: same-chain assignment succeeds; base/derived assignment in either direction fails.
- Nested `*t`, `&t`, repeated `t` unification and nested callback parameter/return type-variable cases are covered and reflected in the normative reference.
- Exact test commit `7484b6323f0c74843874c2d492c1a05774165a42`; CI [44658892345](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44658892345) passed all five jobs and 74/74 CTests; Valgrind zero errors/zero lost bytes.
- SEM-003 remains **IN_PROGRESS** for persistent NewType `base_type_id` metadata assertions and malformed nested type-expression coverage.


### SEM-003 malformed type-expression validation — verified checkpoint (2026-11-20)

- Direct malformed-AST tests now cover missing pointer/reference targets, non-type child nodes, missing function return type, invalid qualifier combinations and per-kind flag validation.
- Mutable-reference flag is accepted only on reference type expressions; hard-typed flag is accepted only on qualified type expressions. All other nonzero type-expression flags are rejected.
- Exact final code/test head: `bd588a5fb673a2981713d3005927133ddcd38ece`.
- CI [44674844504](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44674844504): Windows, Ubuntu, macOS, ASan/UBSan and Valgrind passed; 74/74 CTests on all three platforms; Valgrind zero errors and zero lost bytes.
- SEM-003 remains **IN_PROGRESS** pending final type spelling/result mapping and NewType target/metadata cross-check. OIR remains gated.


### SEM-003 NewType base-type graph verification (2026-11-20)

- Persistent SemanticResult tests now verify NewType base links for primitive aliases, chained nominal aliases, pointer targets, safe-reference targets and callback signatures.
- Each NewType retains a unique referenced symbol ID; chained aliases preserve immediate nominal identity.
- Exact code/test head: `803c22f8a92ce01259515fe7942ff7baaefecedc`.
- CI [44675153773](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44675153773) passed all five jobs and 74/74 CTests on Windows, Ubuntu and macOS; ASan/UBSan and Valgrind clean.
- Primitive type lookup and SemanticResult primitive registry use matching exact-name sets; structured prefix checks are limited to explicit array/function type encodings.
- SEM-003 remains **IN_PROGRESS** pending formal acceptance checklist closure and normative-reference sign-off.


### SEM-003 encoded array type-result mapping (2026-11-20)

- Fixed SemanticResult classification for internal `array|Element[dimensions]` type spellings; they now produce aggregate type records instead of unknown records.
- Added direct AST regression for encoded array type result classification.
- Exact final code/test head: `1220aa71934aa1ead091b5e141e43f0ad4e16c13`.
- CI [44675632586](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44675632586): all five jobs passed; 74/74 CTests on Windows, Ubuntu and macOS; ASan/UBSan and Valgrind clean with zero lost bytes.
- SEM-003 remains **IN_PROGRESS** pending formal checklist closure and normative-reference sign-off.


### SEM-003 closure — VERIFIED; SEM-004 started (2026-11-20)

- Full supported primitive spelling matrix is covered by Semantic source tests, including signed/unsigned widths, float/decimal widths, bit/byte representations, char, bool, str, vectors, maps and any.
- Nested pointer/reference/function type expressions, arrays, tuples, callback signatures, NewType identity/target validation, recursive aggregate layout checks and malformed type-expression AST payloads have regression coverage.
- Persistent SemanticResult tests verify NewType symbol/base-type links and encoded array aggregate classification.
- Exact code/test head: `977a1d42e07c7674b2e4d318cb412e7efadc1d6a`; CI [44675909159](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44675909159) passed all five jobs. Windows, Ubuntu and macOS each passed 74/74 CTests; ASan/UBSan and Valgrind passed with zero errors and zero lost bytes.
- **SEM-003: VERIFIED.** Next active package: **SEM-004 — inference, conversions, numeric promotion and forced types**. SEM-005 and later remain gated by the ordered plan; OIR remains blocked until all Semantic packages close.


### SEM-003 NewType SemanticResult metadata — additional verified evidence (2026-11-20)

- Direct test verifies base-type metadata links for primitive, chained, raw-pointer, safe-reference and callback NewTypes; nominal symbol IDs are nonzero and distinct.
- Exact test commit `69ecb4a4a96b73f64925cff0e16dd922e7c6a557`; CI [44659320679](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/44659320679) passed all five jobs and 74/74 CTests on Windows/Ubuntu/macOS; ASan/UBSan and Valgrind green (zero errors, zero lost bytes).
- SEM-003 stays **VERIFIED**. No stage advancement beyond the approved Semantic work-package sequence.


## SEM-005 — Reference declaration parser and CI verification checkpoint (2026-11-22)

- Canonical local safe-reference declaration spelling is `&name!T`; mutable references use `&mut name!T`. The older local declaration form `v:name!&T` is rejected, while parameter type spelling and aggregate/array reference element types remain separately parsed for Semantic validation.
- Parser statement dispatch was corrected so a `loop` expression does not consume the leading `&` of the following reference declaration as a bitwise-AND continuation. The bitwise parser now uses declaration lookahead.
- Regression coverage verifies shared/mutable reference declarations, rejection of the legacy local form, post-loop mutable declaration parsing, and array-of-safe-reference storage reaching Semantic rejection rather than being rejected prematurely by Parser.
- Exact-head commit `3a3ac16ce7cd3e119fe1dbfed508a8b2875f1407`; workflow run [45054907884](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45054907884) passed Ubuntu, Windows, macOS, ASan/UBSan and Valgrind. All five jobs are green.
- This checkpoint stabilizes the declaration grammar slice only. **SEM-005 remains IN_PROGRESS**: mutable-parent reborrow suspension/resumption, broader lifetime/escape and flow-merge auditing remain unfinished. No downstream stage advancement is authorized.


### SEM-005 — Mutable reborrow state-model checkpoint (2026-11-23)

- New design contract: `docs/semantic/mutable-reborrow-design.md`. It defines explicit relationship-token state, parent-child suspension/resume, owner reservation, atomic lifecycle, scope cleanup, and flow snapshot/merge invariants.
- Implementation and behavioral tests remain pending; current mutable-parent reborrow is still rejected. No Semantic completion tick or downstream OIR progression is recorded.
- Design commit: `e519e545968466cf81a4c6aeb1b5aa9c194508bf`.


### SEM-005 — Mutable projection reborrow regression guard (2026-11-23)

- Added a fail-closed regression in `src/c/tests/test_semantic.c` for mutable member projection reborrow (`&mut child!i32 = &mut parent.x`).
- This asserts current rejection and does not claim parent suspension/resumption support.
- Commit: `7f81d4b786e8cb856bd9d3c8fbbe3e7626bad2dc`; CI/test result pending.
- SEM-005 remains in progress; no OIR work is unlocked.


### SEM-005 — Mutable dereference reborrow diagnostic and regression (2026-11-23)

- Added a dedicated Semantic diagnostic for `&mut *parent` from a mutable reference binding; it no longer falls through to ordinary lvalue handling.
- Tests cover both dereference and member-projection mutable reborrow rejection.
- Implementation: `06fb96f`; tests: `c631025`. CI pending; SEM-005 remains in progress.

### SEM-005 — mutable reborrow lifecycle audit (2026-11-23)

- [x] Audited current C borrow-origin install/release and scope cleanup.
- [x] Audited branch snapshot clone/restore/merge behavior.
- [x] Confirmed immediate mutable-parent identity/resumption is not represented.
- [ ] Stable relationship identity and lifecycle integration.
- [ ] Snapshot/branch-merge relationship preservation and regression tests.
- [ ] Enable mutable dereference/projection reborrow syntax only after the above pass.

Status: **IN_PROGRESS**. No feature-completion checkbox or OIR gate is advanced. Details: `docs/semantic/mutable-reborrow-design.md`.

### SEM-005 — stable borrow identity foundation (2026-11-23)

- [x] Add monotonic SemanticContext-local identity to tracked reference-binding Slots.
- [x] Record borrower and reserved immediate-parent identity in BorrowOrigin.
- [x] Preserve identity through snapshot clone and branch-origin union.
- [x] Initialize destination identity for shared-copy and projection-origin construction.
- [ ] Add parent-child registration, suspension/resumption, and lifecycle-safe release.
- [ ] Extend snapshot restore/merge semantics and regression tests for relationship graphs.

Status: **IN_PROGRESS**. This foundation does not enable mutable reborrows; both mutable dereference and projection reborrows remain rejected.


### SEM-005 — borrow identity initialization audit correction (2026-11-23)

- [x] Reset the monotonic identity counter in semantic_init().
- [x] Preserve borrower identity in legacy scalar snapshot capture.
- [x] Assign projection borrower identity before constructing origin records.
- [x] Add a C regression for counter initialization from a poisoned nonzero value.
- [ ] Confirm the new regression on the full CI matrix.
- [ ] Implement parent-child registration, suspension/resumption and lifecycle-safe release.
- [ ] Preserve relationship graphs through snapshot restore and branch joins.

Implementation: 7619c4f; tests: 67d55e7, 356035e. Status remains IN_PROGRESS; mutable reborrow is still rejected and OIR remains gated.

- Additional regression: two tracked shared-reference bindings receive distinct nonzero identities and their BorrowOrigin records identify the correct borrower. Test commit: 4d32fd6. CI remains pending.


### SEM-005 CI regression correction — 2026-11-23

- [x] Restore explicit rejection of `&mut parent.x` when the projection root is a mutable safe-reference binding.
- [x] Keep `&mut *parent` rejection covered by the same negative test group.
- [x] Verify all five CI jobs (Ubuntu, macOS, Windows, ASan/UBSan, Valgrind) on fix commit `4d00ef2` — workflow run `45085185651` succeeded.

Root cause: mutable member/index borrows were falling through the generic lvalue path because only shared `TOKEN_BIT_AND` projections were specially handled. Fix commit: `4d00ef2`. First new run: `45085185651`; Ubuntu passed, remaining jobs were pending at documentation time. SEM-005 remains **IN_PROGRESS**; mutable reborrow remains unsupported and OIR remains gated.


CI confirmation: run `45085185651` for fix commit `4d00ef2` completed successfully across all five jobs: Ubuntu, macOS, Windows, ASan/UBSan and Valgrind. Earlier red runs are historical failed attempts before this fix; they remain red in GitHub history and are not retroactively rewritten. New pushes should be evaluated independently.


### SEM-005 — scoped mutable reborrow parent/child slice (2026-11-23)

- [x] Register a mutable child origin with immediate parent identity and ultimate owner/path provenance.
- [x] Suspend the parent by child identity while the child is active.
- [x] Reject direct identifier and member/index access through a suspended parent, including rebinding.
- [x] Resume the immediate parent when its child ends without releasing the ultimate owner reservation.
- [x] Recursively release descendants before parent/root cleanup; support nested reverse-order resumption.
- [x] Enable direct dereference and member/index mutable reborrow paths only through tracked parent-child registration.
- [x] Add positive/negative tests for child writes, parent suspension/resumption, nested reborrows and parent rebinding.
- [x] Verify workflow run 45090068185: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind all passed; Ubuntu CTest 74/74, ASan/UBSan 74/74, Valgrind zero errors.
- [ ] Add branch snapshot/restore/join tests for full relationship graphs and incompatible control-flow paths.
- [ ] Add child-registration allocation-failure atomicity, early-exit/loop cleanup and dangling-origin tests.
- [ ] Complete call argument, move/relocate, nested projection and overlapping/disjoint path regression matrix.

Commits: implementation `f68585c`, `ee81654`, `4f44554`, `b3e1612`, `abd51da`; tests `0541025`, `f1a616f`; design `6dc3fa7`; plan `9eb151a`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — mutable borrow graph branch joins (2026-11-23)

- [x] Preserve immediate parent identity and parent suspension identity through branch snapshot clone/restore.
- [x] Require mutable origin sets to match exactly at if/els joins (owner, borrower, parent, kind and path); do not union divergent mutable graphs.
- [x] Diagnose divergent mutable child projection paths at the control-flow join.
- [x] Test equal parent/child relationships on both branches and rejection of differing field projections.
- [x] Verify workflow run 45090600776: all five jobs passed; Ubuntu and ASan/UBSan 74/74; Valgrind zero errors.
- [x] Extend graph-join tests to nested parent/child chains and verify post-join child writes plus reverse-order scope resumption.
- [x] Test equal mutable parent/child graphs across select/default and scan/else joins.
- [x] Test per-iteration child release, break cleanup, and rejection of a persistent mutable graph change at the loop back-edge.
- [ ] Add allocation-failure atomicity tests for child registration and snapshot restoration.

Implementation: `ceb70cc`; final tests: `6ae2372`; design: `26b4fcb`; plan: `63240df`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — nested graph-safe snapshot restoration (2026-11-23)

- [x] Restore borrow graphs in two passes: release all current bindings, then install all snapshot clones.
- [x] Validate restored parent → child and child → parent links, including the shared exclusive storage owner.
- [x] Test root → child → grandchild across identical if/els paths, post-join grandchild mutation and reverse-order scope resumption.
- [x] Verify workflow run 45090990756: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind all passed; Ubuntu/ASan 74/74.
- [ ] Add select/scan graph-join regressions.
- [ ] Add loop back-edge and early-termination cleanup regressions.
- [x] Sweep child-registration OOM sites and verify failed reborrow preserves the prior child origin and parent/owner reservations.
- [x] Inject OOM across mutable borrow branch snapshot/restore allocations and require OOM status propagation.
- [x] Check parent/child graph integrity after every injected snapshot OOM failure.
- [ ] Assert failed snapshot clone/restore leaves the exact pre-restore relationship graph unchanged.

Implementation: `e2cc0ae`; regression: `462f528`; design: `89d69ec`; plan: `c1e328d`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — select/scan and loop lifecycle (2026-11-23)

- [x] Verify equal parent/child relations survive select/default joins and child writes remain valid afterward.
- [x] Verify equal parent/child relations survive scan/else joins and child writes remain valid afterward.
- [x] Verify nested loop-body child borrows are released on each iteration and parent access resumes after the loop.
- [x] Verify break exits release child borrows before parent use.
- [x] Reject outer mutable child relationship changes across loop back-edges.
- [x] Verify workflow run 45091574297: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Add allocation-failure atomicity tests for child registration and snapshot restore.
- [x] Test nested member path composition, disjoint sibling access, and rejection of an overlapping mutable alias.
- [x] Cover early cleanup via ret, break and continue while a mutable child is active.
- [ ] Expand index/member combinations, dynamic indices, deeper projection overlap/disjointness, and dangling-origin lifecycle tests.

Tests: `1ea2581`; design: `9fd8b4c`; plan: `d0b0570`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — mutable reborrow OOM atomicity (2026-11-23)

- [x] Add a fixture that rebinds an existing mutable child from a spare owner to a parent reborrow.
- [x] Inject failure at each Semantic allocation site in the fixture.
- [x] Verify child metadata allocation failure preserves the previous child origin, leaves parent unsuspended, and retains both exclusive owner reservations.
- [x] Propagate OOM status from mutable child metadata and direct borrow-origin allocation paths.
- [x] Verify workflow run 45092219887: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Add snapshot clone/restore OOM atomicity tests.
- [ ] Expand early-return, projection overlap/disjointness, and dangling-origin lifecycle tests.

Implementation: `731d773`, `a1a39ef`; fixture/CMake: `11bdcaf`, `0a3c6ca`, `8e56a75`; atomicity test: `acd599e`, `b9504e2`; design: `1f2959e`; plan: `a50e4e8`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — snapshot OOM propagation (2026-11-23)

- [x] Add a mutable parent/child if/els snapshot fixture to the Semantic OOM fault-injection sweep.
- [x] Require every injected Semantic allocation failure in that fixture to report `SEMANTIC_RESULT_OUT_OF_MEMORY`.
- [x] Verify workflow run 45092521356: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Verify exact graph-state atomicity when snapshot cloning/restoration fails partway through.

Fixture: `875e910`; CMake: `a2d799f`; design: `17ac609`; plan: `0f44883`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — snapshot OOM graph integrity (2026-11-23)

- [x] Keep reference Slots inspectable while injecting OOM through branch snapshot operations.
- [x] Verify parent suspension ↔ child identity and child parent identity ↔ suspended parent after every failure.
- [x] Verify child and parent retain the same exclusive storage owner; direct child origins do not leave a suspended parent.
- [x] Verify workflow run 45092909275: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Compare the full graph with the exact pre-restore snapshot after each failed clone/restore (rollback equivalence).

Test: `fed89d5`; design: `53cee06`; plan: `5c581af`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — nested projection overlap/disjointness (2026-11-23)

- [x] Compose parent path `outer.inner` with child path `.left`.
- [x] Allow disjoint sibling access to `outer.other` while the child is active.
- [x] Reject a second mutable borrow of overlapping `outer.inner.left`.
- [x] Verify workflow run 45093228358: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Extend to index/member mixtures, dynamic indices and deeper projection trees.

Test: `922fade`; design: `55916fd`; plan: `d991d42`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — early termination cleanup (2026-11-23)

- [x] Verify `ret` while child is active unwinds the child borrow.
- [x] Verify `break` inside child scope releases the child before parent access.
- [x] Verify `continue` inside child scope releases the child before the next iteration.
- [x] Verify workflow run 45093659006: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Extend to panic/defer and all supported nonlocal exit paths; add dangling-origin stress.

Tests: `755ec7f`; design: `558a27e`; plan: `e0ff3fc`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — suspended parent transfer rejection (2026-11-23)

- [x] Reject passing a suspended parent reference as an `&mut T` call argument.
- [x] Reject relocating a suspended parent with `_>`.
- [x] Verify workflow run 45093904144: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Expand to callback/closure/thread capture and all call/transfer forms.

Tests: `11c8302`; design: `503da37`; plan: `029eb6d`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — indexed parent-origin reborrow paths (2026-11-23)

- [x] Reborrow a fixed-index parent origin through `&mut *parent`.
- [x] Allow a disjoint fixed sibling index while the child is active.
- [x] Reject an overlapping alias to the same fixed index.
- [x] Treat a dynamic parent index as potentially overlapping a fixed index.
- [x] Verify workflow run 45094328449: all five jobs passed; Ubuntu/ASan 74/74; Valgrind zero errors.
- [ ] Extend to mixed member/index chains, array fields inside aggregates, deeper projection trees and dynamic-index combinations.

Test: `689707c`; design: `9a9d427`; plan: `301efaf`. Status: **IN_PROGRESS**. OIR remains gated.


### SEM-005 — mixed aggregate/index projection gap (2026-11-23)

- [ ] Support and test mutable reborrow through an array member inside an aggregate (`container.items[0]`); current Semantic rejects array indexing on aggregate fields.
- [x] Remove the unsupported fixture after CI exposed the current boundary; keep existing standalone array index tests intact.
- [ ] Implement aggregate-member array indexing and mixed member/index path composition with positive, overlap, disjoint, and dynamic-index cases.

Status: **IN_PROGRESS**. This is an implementation gap; syntax is not being changed. OIR remains gated.


### SEM-005 — relocation destination consumption warning (2026-11-25)

- [x] Track the original relocation AST node on the destination Slot and preserve it through relocation chains.
- [x] Mark a relocated value as consumed only on a successful value read; assignment-target writes do not count as consumption.
- [x] Warn when the destination leaves scope without being read.
- [x] Warn when an unused relocated destination is overwritten before consumption.
- [x] Keep warnings separate from Semantic errors: warning diagnostics do not increment `error_count`.
- [x] Add regressions for unused destination warning, consumed destination without warning, and warning/error severity separation.
- [x] Verify exact-head commit `9280def87b1ba463cd4317446982e0a1a4a108a4`, workflow run [45539357697](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45539357697): all five jobs passed — Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- [x] Handler destination is introduced by Semantic at the `_>` site; later reads are tracked against the new owner. A destination never consumed before scope exit produces a warning (not an error). No pending-forward activation records or Parser/AST parenthesis metadata are required by the current contract.

Status: **VERIFIED — narrow warning slice only**. SEM-005 and OIR remain gated.


### Handler relocation — address ownership handoff (2026-11-25)

Normative model clarified:
- `(h) <- expression` creates a Handler and stores the content's address.
- `(h) _> (hand)` creates the destination Handler at the relocation site and transfers ownership of the same address to it.
- The data and physical address never move. `_>` is not a memory copy and does not create a second content instance.
- After the handoff, the source Handler is invalid and cannot access the allocation through its old identity.
- `(hand) -> process(hand)` uses the already-created Handler's content as the input to a function or block. `->` is not a second ownership transfer and does not create a Handler.
- An actual duplicate is explicit: `copy` must be requested; neither `_>` nor `->` performs implicit copying.
- Pending forward-activation records and branch/loop snapshot integration are not part of this model.

Implementation slice committed and exact-head CI verified:
- [x] Semantic creates a destination Slot when the relocation target identifier does not yet exist, using the source type.
- [x] Existing allocation identity/base ownership metadata is handed to the destination Slot; the allocation storage itself is not copied.
- [x] Existing source invalidation, alias/lifetime checks and unused-destination tracking remain in the relocation path.
- [x] Added regressions for a newly-created destination and a relocation chain to another newly-created destination.
- [x] Updated the normative Handler lifecycle text to remove deferred forward activation semantics.
- [x] Keep Parser/AST unchanged for this slice; Semantic resolves the destination identifier and tracks its subsequent use.
- [x] Existing relocation tests cover source invalidation, destination type compatibility, active allocation identity transfer, base-handle restrictions, lifetime depth and alias escape checks.
- [x] Add new-destination and chained-destination regressions; both are included in the verified exact-head run.
- [x] Exact-head workflow run [45547753194](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45547753194) passed all five jobs: Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.

Commits:
- Semantic implementation: `bf839ad5418d3da3a1aee5255c44bd5f9d7404ae`
- Semantic regressions: `7cc1fc997c087bbb9d0a24a993ac8e86b1019cf7`
- Initial syntax clarification: `623b09f1fdc1b08741d286805168c67769cc0088`
- Removal of obsolete forward-activation text: `3548c717677faa135a5f8e763ff58f90a9071b3d`

Status: **VERIFIED — Handler relocation slice**. This does not close the remaining SEM-005 pointer/reference/lifetime audit; OIR remains gated.


### SEM-005 — Borrow snapshot and returned-reference OOM safety (2026-11-25)

- Borrow-origin snapshot capture/restore and branch merge prepare cloned state before publishing it. Allocation failures set `SEMANTIC_RESULT_OUT_OF_MEMORY`; partial borrow-graph replacement is avoided.
- Returned-reference origin analysis now uses the SemanticContext allocator for alias records and copied borrow paths. Lvalue projection-path construction and temporary call-borrow tracking also use the controlled allocator and report OOM explicitly.
- Added deterministic allocation-failure injection regressions for branch borrow snapshots (including member projections and call temporaries) and returned-reference alias-origin analysis.
- Exact-head commit `e6982ba55706beef08d0c3231b28efb357f94951`, workflow run [45556265200](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45556265200): all five jobs passed — Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- This closes the snapshot/borrow-metadata OOM verification slice only. SEM-005 remains open for the remaining pointer provenance and interprocedural escape/effect audit; OIR remains gated.


### SEM-005 — Allocation-handle storage, thread capture and free-through-reference audit (2026-11-25)

- Allocation-derived `area`/`zone` identities are now detected recursively through array/tuple/struct initializer expressions and pointer casts. Where per-field/per-element provenance is not represented, Semantic rejects storing those handles in aggregate/container fields, arrays, tuples, Maps, Vecs and `any`, rather than assigning the containing allocation's identity to the nested value.
- Direct assignments into aggregate/container bindings and member/index/pointer storage targets are checked after RHS semantic analysis, so the provenance is available before the storage decision.
- Thread-block `copy(...)` capture rejects safe references and allocation-backed handles: copying the handle value alone does not extend or transfer the backing allocation lifetime. Ordinary value captures remain supported and deduplicated.
- Corrected the `free(*p)` regression narrowly: release is allowed through the sole shared reference to the allocation-handle variable itself; another live alias/reborrow still blocks release. Added a paired negative test for the extra alias case.
- Earlier CI failure: run [45560964429](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45560964429), test `semantic_checks_valid_and_undefined_symbols`, showed the valid `free(*p)` case was rejected because the handle-variable borrow was counted as a borrow of the allocated region. Fixed without weakening the general active-borrow gate.
- Exact-head commit `2abeaedd551d33ed82c9b4ac218cf8bd8e2e4a6b`, run [45574152654](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/45574152654): all five jobs passed — Ubuntu, Windows, macOS, ASan/UBSan and Valgrind.
- Status: this pointer/handle storage and thread-capture slice is VERIFIED. SEM-005 remains IN_PROGRESS pending the remaining pointer expression/projection audit, interprocedural handle escape/effect contracts, control-flow lifetime joins and diagnostic coverage. OIR remains gated.

### SEM-005 — Explicit allocation release and scope-exit leak diagnostics (2026-11-26)

- Added the ownership-oriented intrinsic spelling `release(addr(value))`; it shares the existing `AST_FREE` semantic path. Legacy `free(value)` remains supported.
- Release requires a tracked allocation base address. Interior/offset and untracked addresses are rejected; releasing an allocation invalidates all aliases carrying its identity.
- A normal lexical scope close now diagnoses active allocations owned by that scope instead of silently treating scope exit as an implicit release.
- `?;` releases allocations owned by the current scope. The block-closing `}?;` form explicitly closes the immediately preceding block's allocations without releasing outer-scope owners.
- Added regressions for normal/nested local-scope leaks, both halt forms, pointer-cast release, interior/untracked addresses and alias invalidation. Global allocation completion is intentionally deferred to the interprocedural function-effect/call-graph audit; a declaration-only pass cannot safely infer that a function body executes.
- Existing fixtures were adjusted to explicitly close allocations where the test was not intended to exercise a leak.
- Implementation commits: `8ad9d720` (release token), `8eafc62b` (local-scope lifetime diagnostics). Regression/documentation commits include `96bbb01f`, `9558ab63`, `8930bd8f`, `79e966d0`.
- Draft CI validation PR: [#4](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/pull/4). No workflow run/status has been reported for the current head yet.
- Global allocations are not yet diagnosed at program end: the function body is analyzed as a declaration, so applying its effects requires the existing interprocedural summary/call-flow model rather than assuming that `main` executes. This remains open.
- Status: **IN_PROGRESS — NOT VERIFIED**. Do not mark SEM-005 complete; return-path and control-flow join audits, interprocedural effects and exact-head CI remain open. OIR remains gated.

### SEM-005 — Path-sensitive allocation liveness and return edges (2026-11-26)

- Extended allocation snapshots with a maybe-released state. Branch joins now retain the union of allocation identities instead of dropping an identity released on only one path.
- A maybe-released allocation is not considered definitely live: reads/dereferences and a second release are rejected, while scope exit still diagnoses the path on which ownership remains live.
- `ret` now checks all allocations owned by the current function before discarding that return path's state. A later statement cannot retroactively close the return edge.
- Added regressions for release on one versus all branches, release after a path-dependent release, and cleanup after `ret`.
- Commits: `6537b5c4` (allocation state), `5ef44ddf` (branch merge), `247a88bb` (terminal branch state), `86649154` (return edge), `ac1ab0c1` (reject maybe-live release), `e1898237` (break/continue path merge); tests `158b5402`, `46364374`, `45e8a134`, `678ab7ab`, `0a009f09` (expanded OOM sweep), `71b44c9c` (conditional break).
- Exact-head CI is still unavailable: draft validation PR [#4](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/pull/4) currently reports no workflow run/status for its head.
- Status: **IN_PROGRESS — NOT VERIFIED**. Full loop back-edge/break/continue state validation, global interprocedural effect closure, remaining return/branch joins and exact-head CI remain open. OIR remains gated.


### SEM-005 — Allocation control-flow model correction (2026-11-26)

- Design correction: the current `may_be_released` flag is not the intended final semantic model. A runtime condition selects one concrete branch; a `free()` executed on that path is a definite release on that path, never a probabilistic or ambiguous release.
- The Semantic analyzer must preserve distinct feasible allocation states across control-flow alternatives. At a branch join, it must retain the alternative states (including path-specific released/live states) rather than collapsing them into a single maybe-live allocation record.
- A later operation is valid only if it is valid in every feasible incoming state. If every branch releases an allocation, all joined states are released. If one branch releases and another does not, the states remain distinct; subsequent use/release must be checked against each path, and scope-exit diagnostics must identify the still-live path.
- Different statements and side effects inside the branches do not alter this rule. Both branches may release the same allocation after performing different work; each branch's own state is authoritative.
- This supersedes the preceding checkpoint's `may_be_released` representation as a design decision. Existing tests that merely expect a blanket rejection after a one-sided release must be revisited and rewritten to assert path-by-path behavior and correct diagnostics.
- Implementation is not yet changed by this design note. SEM-005 remains **IN_PROGRESS — NOT VERIFIED**; OIR remains gated. Next implementation unit: introduce explicit allocation-state alternatives in Semantic snapshots and propagate them through if/elsif, loop back-edge, break/continue, return and interprocedural function-effect summaries.


#### Implementation checkpoint — feasible allocation path states (2026-11-26)

- Replaced the single merged allocation list and its `may_be_released` flag with `AllocationPathState`: each list node owns an independent set of live allocation identities.
- Snapshot capture/restore now clones the complete set of feasible allocation paths. Branch merge appends distinct path states instead of combining allocation records; identical allocation states are deduplicated.
- Allocation release validates every feasible incoming path before mutating any path. A handle is considered definitely live only when its identity exists on every feasible path.
- Scope and function exit checks inspect each path and report an allocation that remains live on any feasible path.
- Corrected the implicit false arm of an `if` without `els`: it now restores the pre-branch allocation state before joining, rather than accidentally inheriting the true arm's release.
- Added regression fixtures for both branches releasing the same allocation despite different surrounding work, one-sided release followed by access, and one-sided release leaving a scope leak.
- **Not yet verified:** no successful build or CI result is available for these commits. Loop fixed-point/iteration behavior and interprocedural function allocation-effect alternatives still require dedicated path-sensitive treatment. SEM-005 remains IN_PROGRESS; OIR remains gated.


## SEM-009 — Success-flow ownership transfer checkpoint (2026-11-30)

- `AST_NEXUS_PIPE` with `TOKEN_PIPE` (`->`) validates the complete source expression, target call and attached processing block before changing ownership.
- A single identifier source transfers only after the whole flow is valid. Flat tuple sources such as `(left, right) -> consume(left, right)` are validated as a complete set: every item must be a distinct, available identifier-backed variable. A second pass marks all sources moved together.
- Empty tuples, duplicate names, non-identifier members, already-moved/unavailable sources and target/signature failures reject the flow without partially consuming earlier tuple members.
- Regression cases cover valid two-source transfer, use-after-transfer, duplicate and non-identifier sources, and a failed target followed by reads of both original sources.
- Ordinary local values and `<-` captures are both valid sources; this preserves the normative `(value) -> consume(value)` form. No special Handler-only type restriction was added.
- Branch-join regressions: a source moved in one branch remains readable in the alternative branch, but post-join use is rejected conservatively.
- **Not verified yet:** exact-head CI/build is pending for the atomic tuple increment. Nested tuples/computed sources, forward target binding across lexical scopes, `<<`/`>>` effects, Halt cleanup integration and interprocedural ownership contracts remain open.

- SEM-009 Halt cleanup checkpoint: `?;` and `}?;` now release allocations across the complete current function frame; named thread payload cleanup is isolated from the declaring function. Regression tests cover nested scopes and caller-resource preservation. Exact-head cross-platform CI is pending.


### SEM-009 — Zone/Area read-write operators (2026-11-30)

- Added Semantic checks for `source << zone_or_area` (read into a writable target) and `source >> zone_or_area` (write the source value into the handle).
- The right operand must be an `area` or `zone` handle. The left operand of `<<` must be an identifier, member access, or index access.
- These operations do not transfer handle ownership. Runtime-level atomic copy/rollback is not yet guaranteed; data layout, transfer size/capacity and synchronization remain runtime/backend contract work.
- Regression tests added; exact-head CI pending.


### Dil sözleşmesi düzeltmesi — `m:` MUST (2026-12-01)

- `m:` kullanıcı kararıyla "must" / zorunluluk bildirimi anlamındadır; immutable değer değildir.
- Hedef kullanım: bağlılıkla gelen dosya/kaynak varlığı ve değişkenin gösterdiği zorunlu verinin mevcutluğunu doğrulamak.
- `use` modül import/dependency graph sorumluluğunu korur; `m:` genel required resource/data kontrolüdür.
- Mevcut AST/Semantic/OIR kodu `m:` önekini immutable value olarak yorumluyor. LANG-MUST-001 kapsamında kontrollü AST/OIR migration gereklidir; bu özellik henüz uygulanmış değildir.


### SEM-009-F05 — owning allocation handoff checkpoint (2026-12-01)

- Added callee-frame symbolic allocation identities for typed area/zone parameters. These identities are separate from the caller snapshot and are checked on both explicit return and normal fallthrough.
- -> may pass an allocation-backed source only as the exact, single direct argument to a body-bearing function's typed area/zone parameter. Ordinary calls, any, extern, variadic and nested-call paths remain rejected.
- A successful handoff removes the allocation from all caller feasible paths without recording a free; the old source binding becomes moved. Failed validation preserves caller ownership.
- Added tests for area/zone, nested function forwarding, missing cleanup, caller use-after-transfer, normal-call rejection, any/extern, and nested-call rejection.
- Latest code checkpoint bdb3d7681e6719f8e0f8ca42d7442f95034f0151; exact-head CI run [46585738217](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46585738217) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind. This verifies the F05 implementation slice only; SEM-009 remains IN_PROGRESS.


### SEM-009-F05 — Area/Zone memory-domain correction (2026-12-01)

- `area` and `zone` are allocation memory-domain requests, not general source data types. `value!area` / `value!zone` are owning-parameter annotations only.
- `area(size)` requests dynamic allocation with a local/processor-near placement preference; actual placement remains subject to CPU, OS, allocator and runtime policy. No cache/NUMA/physical locality guarantee is made.
- `zone(size)` explicitly requests shared memory. Its real backend/runtime ABI, target support matrix, synchronization, view, lock, process-sharing and memory-order behavior are deferred. Unsupported targets must fail explicitly rather than silently use private area memory.
- Active allocation records now carry a separate memory-domain field. Snapshots, loop path construction and path equality preserve it. Owning `->` handoff rejects area/zone mismatches before moving caller ownership.
- Tests cover both mismatch directions and reject area/zone in ordinary type positions. Same-domain owning parameter release/forwarding regressions remain passing.
- Exact code head: `c12bef25ab9b873f14820a6c061f2732fbc064ce`; CI [46601177253](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46601177253) passed 5/5 (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind).
- F05 is not closed until independent adversarial review is recorded. SEM-009 remains IN_PROGRESS.


### F05 coordinator review findings — 2026-12-01

- value!area / value!zone için explicit ! zorunluluğu eklendi; soft :area / :zone negatif testleri var.
- SemanticResult artık area / zone primitive type kayıtları üretmiyor; dedicated result regression eklendi.
- ActiveAllocation memory-domain alanı mevcut alan offset'lerini korumak için next sonuna eklendi.
- Parameter AST eşlemesi ownership gate öncesine taşındı; aynı-domain handoff pozitif testleri geçiyor.
- Domain metadata path clone/equality boyunca korunuyor; cross-domain handoff reddediliyor.
- Bu, koordinatörün adversarial kontrol kaydıdır; bağımsız reviewer onayı değildir. Bağımsız inceleme hâlâ açık.
- Kod head 488eb6e1cf512c94f39f49e203cd165bd464b9ee; CI [46602382785](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46602382785) 5/5 başarılı.


### SemanticResult / OIR memory-domain handoff

- SemanticResult annotation bits 2/3 now identify AREA/ZONE requests; mutually exclusive, not source data types. `resolved_type_id` may remain zero.
- OIR SEMANTIC_AST schema 1.5 carries the flags; codecs validate them, and artifact readers reject them in schemas 1.0–1.4.
- Writer transports flags unchanged. This is a narrow interface compatibility extension, not completion of the OIR stage.
- Actual AREA placement and ZONE shared-memory runtime support remain deferred to target/backend contracts.


- SemanticResult → OIR SEMANTIC_AST schema 1.5 memory-domain annotation handoff exact code head e42c4dabb24788a6aab1e8d33b0335227f3df670; CI [46604593142](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46604593142) 5/5 passed.


### F05 domain path follow-up — exact-head verification

- Unknown domain metadata on any feasible allocation path is treated as ambiguous; loop/path intersections compare the domain as part of allocation identity state.
- Added positive coverage for zone-to-zone forwarding, area handoff after relocation, and area handoff after a control-flow branch merge.
- Added negative coverage for area/zone in general return and Struct field type positions.
- Code head `0d852e4bcf755282aa1189bc617eb7360074454b`; CI [46621277693](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/46621277693) passed 5/5.
- This is coordinator verification only; independent adversarial review remains open. SEM-009 remains IN_PROGRESS.


## Güncel Semantic checkpoint — 2026-12-15 (SEM-012)

- **SEM-012: VERIFIED** for diagnostic input integrity and Semantic collector-rejection propagation. Exact source/test head `8a25dcfaaae6738c5ce785fb3a4a86584fee4f31`; CI [49405546330](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49405546330) passed all five jobs: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind.
- Invalid collector input is sticky and blocks output; Semantic surfaces rejected appends as `INVALID_DATA`, `LIMIT_EXCEEDED` or `OUT_OF_MEMORY`.
- **SEM-013 — Semantic AST/result artifact integrity** is next. SEM-013–SEM-014 and the overall Semantic release gate remain open; OIR and Codegen remain gated.


## Güncel Semantic checkpoint — 2026-12-15 (SEM-013)

- **SEM-013: IN_PROGRESS.** Existing SemanticResult finalization and OIR SEMANTIC_AST reader already validate most model and artifact cross-references. A focused guard now rejects inconsistent in-memory table pointers/count/capacity before dereference.
- Regression tests cover null scope/type table storage and count-over-capacity. Exact code/test head `e9f6ca6e9c83d4bb1b05f2386fb103b8fa259e34`; CI [49408632289](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49408632289) is pending. SEM-013 is not yet VERIFIED; SEM-014 and the Semantic release gate remain open.


## Güncel Semantic checkpoint — 2026-12-15 (SEMANTIC RELEASE GATE VERIFIED)

- **SEM-013: VERIFIED.** `semantic_result_finalize()` rejects inconsistent table pointers/count/capacity before dereference. Existing OIR SEMANTIC_AST reader validates schema, AST graph/field schema and semantic cross-table references. Regression coverage includes null scope/type storage and count-over-capacity. Exact source/test head `e9f6ca6e9c83d4bb1b05f2386fb103b8fa259e34`; CI [49408632289](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49408632289) passed all five jobs.
- **SEM-014: VERIFIED.** Final exact branch head `dba17bdc0eb58f9f3e035f38d85970701fa9d0aa`; CI [49411395928](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49411395928) passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- **Semantic release gate: CLOSED.** Jump CFG predecessor-edge validation, lexical-scope entry/exit legality and jump lifetime cleanup remain assigned to OIR/MR-OIR-016.
- **Next task:** reorganize `main` using `PROPOSED_LAYOUT.md`; leave `NFS Docs/` unchanged; archive only confirmed obsolete/duplicate/build material under `temp/`; then synchronize development work into the reorganized main branch. OIR implementation is intentionally deferred until this is complete.
