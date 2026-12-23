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

Each stage has a separate responsibility and explicit C interface. The implementation order is AST → Semantic → OIR → independent Verifier → Optimizer → Codegen. `--o1`, cumulative `--o2` and `--o3` are enabled. The O4 code path runs Pass 1–13 and accepts the automatically resolved native host family or an explicit `--target <family>`; it accepts the native host family by default (or an explicit `--target <family>`), requires an explicit `--cpu <cpu_implementation_profile>` for cross-target O4; native O4 detects CPU identity automatically. Exact brand-bound i7-7700/i5-7300HQ mappings point to populated schema 2.2 candidate profiles, but scheduling_profile_available remains disabled until consolidated validation passes; other Kaby Lake SKUs remain generic. O2 executes Pass 1–9 in numeric order and the host independently verifies every pass output before continuing. O3 Passes 10–12 have conservative C implementations and O3-gated DLL dispatch with direct/stage fixtures. The host now contains a cumulative Pass 1–12 sequence using the same per-pass independent-Verifier loop. The public `--o3` option now executes cumulative Pass 1–12 with independent verification after every pass. A CMake fixture covers the host path and keeps Codegen suppressed during verifier-only validation. O3 fixtures are authored but await consolidated validation. O4 scheduling code and the resolved family/CPU handoff are integrated. Evidence-backed schema 2.2 candidate profiles now exist for Intel Core i7-7700 and i5-7300HQ: backend single-µop issue ceiling 8, shared p0/p1/p5/p6 ALU resources, eight opcode costs and 29 provenance records per profile. ADD/IMUL use direct i7-7700 Kaby Lake measurements; six simple ALU forms use explicitly caveated Skylake-family proxy evidence. Same-value SUB/XOR zero idioms are excluded from ordinary ALU scheduling. Candidate profiles are populated but not runtime-validated; consolidated parser/Optimizer/Verifier validation remains the O4 release gate. Target Profile selection uses one fixed `targets/` registry. If `--target` is omitted, OCC automatically selects the running host OS/architecture profile (`--native` or `-native` makes this choice explicit); `--target <profile_name>` selects a cross-target profile, `--target list` lists profiles, and `--target new` creates one editable unified `.target` profile scaffold. Native selection and explicit `--target` are mutually exclusive. Native mode automatically creates or reuses `targets/native.target` from the matching host-family template. CPU identity and topology are filled when available; until process-wide per-core feature intersection is implemented, the generated profile enables only the safe architecture baseline (x86-64 SSE2 or AArch64 NEON). `occ --native-profile` creates/validates the profile without compiling; stale profiles require interactive replacement confirmation, while non-interactive use fails closed. Native profile creation does not invent O4 scheduling evidence. O4 additionally uses `--cpu <cpu_profile>` to select a separate CPU implementation profile from that same registry. The host validates the bounded descriptor and forwards it as job-bound OIR artifact kind 13; the Optimizer DLL independently parses and validates the profile. CPU implementation schema 2.2 carries per-fact evidence for issue width, every shared execution-resource capacity, each opcode latency/initiation interval and every opcode eligibility alternative. Pass 13 deterministically schedules eight single-instruction 64-bit integer arithmetic/bitwise operations with SSA register operands under issue width and shared execution-resource limits; comparisons remain unchanged because their boolean lowering is a multi-instruction bundle not representable by schema 2.2. Floating-point and narrower integer operations also remain unchanged. The old schema 2.1 single-functional-unit CPU representation is rejected. Source-backed candidate CPU profiles are populated; consolidated end-to-end tests remain the O4 release gate. The same `.target` file is now the sole profile source for host validation, Optimizer handoff and the current Codegen target adapter. Target Profile parser, Optimizer DLL and CLI regression fixtures are registered but have not been run; they remain for the consolidated validation window. See [O4_TARGET_PROFILE_HANDOFF_DESIGN.md](docs/compiler/optimizer/O4_TARGET_PROFILE_HANDOFF_DESIGN.md). Optimizer is optional at compile time and is not required by native target selection. `--native` selects the host OS/architecture target independently of optimization; with no `--o1`…`--o4` option, the Optimizer is skipped. The current Codegen backend supports only BareMetal64 raw output, so native Windows/Linux/macOS machine-code generation is not yet end-to-end; use `--native --stop-after-verify` to validate the native frontend/Verifier path without entering the unsupported Codegen backend. `--native` does not imply `--o4`. Native O4 is a separate target-aware optimization request; the C CPU detection API and exact-SKU brand-bound identity database are integrated, and native O4 invokes detection/identity lookup automatically. The two Kaby Lake candidate profiles are populated, but automatic native O4 remains disabled until the consolidated parser/Optimizer/Verifier validation gate passes.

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
| `omnicore-sdk/src/cpu/` | Runtime CPU detection and identity database |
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

## OCC Console (CLI) komutları ve kullanım

OCC, komut satırından çalışan derleyici sürücüsüdür. Kaynak NEXUS Flow dosyası, seçeneklerden bağımsız olarak komuta konumsal argüman şeklinde verilir. Seçenekler kaynak dosya adından önce veya sonra yazılabilir.

### Genel kullanım

```sh
occ [seçenekler] <kaynak-dosya.nxf>
```

Windows'ta çalıştırılabilir dosyanın adı genellikle `occ.exe`, Linux ve macOS'ta ise `occ` olur. Aşağıdaki örneklerde `occ` kullanılmıştır; kendi paketinizdeki dosya adını kullanın.

### Komut ve seçenek listesi

| Komut / seçenek | Açıklama |
|---|---|
| `--help`, `-h` | Yardım metnini ve kayıtlı hedef profillerini gösterir. |
| `-nexus`, `--nexus` | Çalışma dizinindeki `occ.nxrun` proje manifestini okuyup listedeki kaynakları sırayla, ayrı derleme işleri olarak işler. |
| `--target <profil>` | `targets/<profil>.target` dosyasındaki hedef profili seçer. |
| `--native` | Çalışan sistemin native OS/mimari ailesini açıkça seçer. Optimizasyonu etkinleştirmez. Native OS Codegen henüz desteklenmediğinden tam derleme için backend tamamlanmalıdır; `--stop-after-verify` ile native frontend/Verifier yolu kullanılabilir. `--target` ile birlikte kullanılamaz. |
| `--target list` | `targets/` dizinindeki kayıtlı `.target` profillerini listeler. |
| `--target new` | Yeni profil adı sorarak `targets/` altında tek bir `.target` taslağı oluşturur. Taslaktaki TODO alanları tamamlanmadan kullanılamaz. |
| `--o1` | O1 optimizasyon seviyesini etkinleştirir. |
| `--o2` | O1 ve O2 kapsamındaki kümülatif optimizasyonları (Pass 1–9) etkinleştirir. |
| `--o3` | O1, O2 ve O3 kapsamındaki kümülatif optimizasyonları (Pass 1–12) etkinleştirir. Her pass çıktısı sonraki pass'e geçmeden önce bağımsız Verifier'dan geçirilir. |
| `--o4` | Pass 1–13 kümülatif O4 akışını çalıştırır. Native hedefte CPU kimliğini algılar; i7-7700/i5-7300HQ aday eşlemeleri schema 2.2 kanıtlarını taşır ancak doğrulama kapısı geçilene kadar otomatik O4 devre dışıdır. Cross-target O4 için açık `--cpu <cpu_profile>` zorunludur; native `--cpu` manuel override'dır. |
| `--cpu <cpu_profile>` | O1–O3 için isteğe bağlı CPU profili; cross-target O4 için zorunludur. Native O4, tam doğrulanmış bir veritabanı eşlemesi varsa otomatik çözer; i7-7700/i5-7300HQ aday eşlemeleri test kapısı geçilene kadar devre dışıdır. Açıkça verilen profil manuel override'dır ve gerçek host CPU ile eşleşmesi kullanıcı sorumluluğundadır. |
| `--stop-after-verify` | OIR doğrulaması ve seçilmiş optimizasyon seviyesi tamamlandıktan sonra durur; Codegen çalıştırılmaz. |
| `<kaynak-dosya.nxf>` | Derlenecek tek NEXUS Flow kaynak dosyasıdır. |

`--native` hedef seçeneğidir; optimizasyon seviyesi değildir. `--native` tek başına optimizasyonsuz native derleme yapar. Bir tekil derleme çağrısında yalnızca **bir** optimizasyon seviyesi seçilebilir. Örneğin `--o1 --o3` birlikte kullanılamaz. Tekil CLI çağrısı bir kaynak dosyası alır; çoklu kaynak derlemesi için proje manifestindeki `-nexus` komutunu kullanın.

### Örnekler

Yardımı görüntüleme:

```sh
occ --help
```

Kayıtlı hedef profillerini listeleme:

```sh
occ --target list
```

Yeni hedef profili taslağı oluşturma:

```sh
occ --target new
```

O4 hedefe bağlı optimizasyon (açık native seçim):

```sh
occ --native --o4 --cpu <cpu_profile> program.nxf
```

Açık cross-target O4:

```sh
occ --o4 --target Linux64 --cpu <cpu_profile> program.nxf
```

Native hedefte optimizasyonsuz frontend/Verifier çalıştırma:

```sh
occ --native --stop-after-verify program.nxf
```

`--native` yalnızca hedefi seçer. `--o4` verilmediği için Optimizer çalıştırılmaz. Mevcut Codegen backend'i yalnızca BareMetal64 raw çıktısını desteklediğinden native Windows/Linux/macOS makine kodu üretimi henüz tamamlanmamıştır.

Not: i7-7700 ve i5-7300HQ için kaynak kanıtlı schema 2.2 aday profilleri depoda bulunur. O4, aday profillerin host/Optimizer/Verifier doğrulaması tamamlanana kadar release kullanımında fail-closed kalır.

Linux x86-64 hedefiyle temel derleme:

```sh
occ --target Linux64 examples/hello.nxf
```

Windows x86-64 veya macOS ARM64 profili seçerek derleme:

```sh
occ --target Win64 examples/hello.nxf
occ --target macOS_AArch64 examples/hello.nxf
```

Host işletim sistemi ve mimarisi için tanımlı varsayılan profil varsa hedef seçeneği atlanabilir. Mevcut varsayılan eşlemesi Windows x86-64 için `Win64`, Linux x86-64 için `Linux64`, macOS ARM64 için `macOS_AArch64` profilidir. Bu eşlemelerin dışındaki host kombinasyonlarında `--target` açıkça verilmelidir.

O1, O2 veya O3 optimizasyonuyla derleme:

```sh
occ --o1 examples/hello.nxf
occ --o2 --target Linux64 examples/hello.nxf
occ examples/hello.nxf --target Linux64 --o3
```

Verifier aşamasından sonra durup Codegen'i çalıştırmama:

```sh
occ --stop-after-verify --target Linux64 examples/hello.nxf
```

### Proje manifesti ve toplu derleme (`occ.nxrun`)

Bir proje klasörüne `occ.nxrun` dosyası koyarak birden fazla kaynak dosyasını tek komutla derleyebilirsiniz. Komut, manifesti **mevcut çalışma dizininde** arar; bu nedenle önce proje klasörüne geçin:

```sh
cd myprojem
occ -nexus
```

Manifest şema 1 biçimi:

```ini
[project]
schema = 1
name = "myprojem"
target = "Linux64"
optimization = "o3"
stop_after_verify = true

[sources]
source = "src/module_a.nx"
source = "src/module_b.nx"
source = "src/main.nx"
```

- `project.schema` şu an yalnızca `1` değerini kabul eder; `name` zorunludur.
- `target` isteğe bağlıdır. Verilirse mevcut `--target <profil>` doğrulaması uygulanır; verilmezse host varsayılan hedefi kullanılır.
- `optimization`: `none`, `o1`, `o2` veya `o3`. O4 reddedilmeye devam eder.
- `stop_after_verify`: `true` ise her kaynak için doğrulama/optimizasyon sonrasında Codegen atlanır.
- Her `source` tekrarlanabilir; listedeki sırayla ve ayrı OCC compilation job olarak derlenir. Kaynak yolları manifestin bulunduğu proje çalışma dizinine göreli olmalıdır. Mutlak yollar ve `..` üst dizin geçişleri reddedilir.
- Aynı kaynak iki kez listelenemez; en fazla 128 kaynak ve satır başına 2047 karakter desteklenir.
- Bir kaynak başarısız olsa bile sonraki kaynaklar işlenir; toplu komut en az bir hata varsa sıfır dışı kodla biter.

**Mevcut sınır:** Bu sürüm kaynakları bağımsız derler ve her kaynak için OIR/assembly ara çıktılarını üretir. Henüz modüller arası bağımlılık çözümleme, ortak kütüphane/DLL üretimi, nesne dosyası üretimi veya nihai EXE/link aşaması sağlamaz. Eski taslaktaki `-olib`, `-dll`, `-lsource` ve `--release` seçenekleri bu nedenle manifest şemasına taşınmadı. Linker/backend tamamlandığında manifest şeması geriye uyumlu biçimde genişletilecektir.

Örnek proje manifesti: [omnicore-sdk/myprojem/occ.nxrun](omnicore-sdk/myprojem/occ.nxrun). Normatif söz dizimi ve sınırlar: [OCC_NXRUN_PROJECT_MANIFEST.md](docs/compiler/OCC_NXRUN_PROJECT_MANIFEST.md).

### Derleme çıktıları

Kaynak dosyanın uzantısı kaldırılarak aynı çalışma dizininde temel ara çıktılar oluşturulur:

- `<kaynak>.oir`: metin biçimindeki ara gösterim çıktısı.
- `<kaynak>.module.oir`: doğrulanmış OIR_MODULE artifact'i.
- `<kaynak>.assembly.oir`: Codegen stage tarafından üretilen assembly artifact'i.
- `<kaynak>.stage.s`: Codegen stage assembly metni.

Optimizasyon etkin değilken mevcut legacy Codegen köprüsü de `<kaynak>.s` çıktısını üretir. `--stop-after-verify` kullanıldığında Codegen çıktıları oluşturulmaz. Bu sürümde `--o4` ve tüm hedefler için genel amaçlı nihai makine kodu/link çıktısı destekleniyor kabul edilmemelidir; kullanılabilir Codegen kapsamı hedef profili ve backend uygulamasıyla sınırlıdır.

### Target Profile dizini

Tüm hedef profilleri tek kayıt dizininde tutulur: `omnicore-sdk/targets/`. Profil adı uzantısız verilir; örneğin `--target Linux64`, `targets/Linux64.target` dosyasını seçer. Profil dosyası host doğrulaması, Optimizer'a iş-bağlı Target Profile aktarımı ve mevcut Codegen hedef adaptörü tarafından ortak kaynak olarak kullanılır. Yeni profil taslağındaki donanım ve ABI alanları gerçek hedef belgelerine göre doldurulmalıdır; tahmini scheduling değerleri O4 için geçerli veri sayılmaz.

## Protected scope

`NFS Docs/` is maintained separately and is not part of the OCC documentation reorganization.
