# OmniCore SDK — Güncel Görevler

**Ana uygulama dili:** C  
**Çalışma alanı:** C-only compiler implementation  
**Güncel plan:** ROADMAP.md  
**Durum raporu:** PROJECT_STATUS.md

> Görevler yalnızca kod yazıldığı için tamamlandı sayılmaz. Build ve test kanıtı gereklidir. Eski yüzde tamamlanma iddiaları bu listede kullanılmamaktadır.

## Güncel yürütme durumu — 23 Aralık 2026

### O3 host pipeline hazırlık kaydı — 2026-12-22

- `omnicore-sdk/src/driver/main.c`: host pipeline için Pass 1→12 numeric O3 dizisi eklendi; her pass sonrasında bağımsız Verifier çağrısı O1/O2 ile aynı akışta kalır.
- `--o3` public CLI profili etkinleştirildi; `--o4` artık Pass 1→13 kümülatif dizisini seçer; native host ailesi veya açık --target ve açık --cpu ile kanıtı tam CPU profili gerektirir.
- `--o3` doğrudan public CLI profili oldu; gizli test seçeneği kaldırıldı. `verify_occ_optimizer_o3_pipeline.cmake` public `--o3` ile Pass 1→12 sırasını, her pass sonrası bağımsız Verifier kabulünü, doğrulanmış OIR_MODULE çıktısını ve Codegen'in durdurulmasını denetler. O4 pass sırası ve resolved-profile koşulları için test kayıtları eklendi; build/test/CI çalıştırılmadı. Build/test/CI çalıştırılmadı.

### Native host target selection

- [x] Hedef belirtilmediğinde çalışan sistemin OS/mimari ailesini otomatik seç; `--native` ve `-native` ile aynı seçimi açıkça iste; açık `--target` ile native seçiminin çakışmasını reddet. CLI regresyon fixture'ı eklendi (implicit/explicit native, alias çakışması ve O4 CPU profili yokken fail-closed; çalıştırılmadı).
- [x] Native O4 CPU kimliğini otomatik algılayıp identity database üzerinden çözer; schema 2.2 scheduling profili bulunmadığında fail-closed kalır. Açık `--cpu` manuel profil seçimi olarak desteklenir.
- [x] Runtime CPU bilgileriyle host-family şablonundan `targets/native.target` otomatik oluşturulur; profile ID, CPU kimliği, core count ve güvenli mimari baseline ISA alanları doldurulur. Schema doğrulaması ve atomik kayıt yapılır; mevcut host/template fingerprint eşleşiyorsa profil tekrar kullanılır.
- [x] `occ --native-profile` komutu eklendi; implicit-native ve `--native` aynı profili otomatik oluşturup kullanır. Eski/bozuk profil etkileşimli onay olmadan değiştirilmez; non-interactive kullanım fail-closed kalır.
- [x] Native profile API ve CLI generation/reuse/schema/x86-AArch64 baseline/unknown-identity fallback/stale-host/manual-edit-integrity/user-assertion CTest kayıtları eklendi; henüz çalıştırılmadı.
- [x] Schema-valid manuel native profile değişiklikleri için keep/recreate/cancel akışı eklendi; keep seçeneği optional ISA uzantılarının tüm execution core'larda bulunduğuna dair açık kullanıcı beyanı ister.
- [x] Native profile parser/compatibility, fingerprint/content-hash, atomik yazma, CLI routing ve CMake/API/CLI test kayıtları statik olarak incelendi; test/build/CI çalıştırılmadı.
- [ ] Per-core CPU feature enumeration/intersection ve field-level provenance tamamlanana kadar runtime tarafından optional ISA uzantılarını otomatik etkinleştirme. Native O4 schema 2.2 scheduling evidence kapısı bağımsız ve fail-closed kalır. Normatif tasarım: [NATIVE_HOST_PROFILE_CREATION.md](docs/compiler/targets/NATIVE_HOST_PROFILE_CREATION.md).

### OCC proje yapılandırması — occ.ocf

- [x] `occ.ocf` için proje kimliği, include/search paths, OCM bağımlılıkları, build target/optimization ve target-selected executable output kapsamını tanımla: [OCC_OCF_PROJECT_CONFIG.md](docs/compiler/OCC_OCF_PROJECT_CONFIG.md).
- [x] Mevcut `occ_project_config` C parser/API'sini schema 1 proje, include, dependency bildirimi, build, output alanlarıyla genişlet; OCM bağımlılık çözümlemesini parser'dan ayrı tut. Dosya sistemi path containment işlemi kullanım öncesi resolver katmanına bırakıldı.
- [x] Schema 1 parser fixture'ını pozitif/negatif temel kayıtlarla güncelle ve CTest'e bağla; testler çalıştırılmadı. Ek negatif matris ve toplu doğrulama bekliyor.
- [x] `present_fields` maskesini public alan-bit sözleşmesiyle dışarı aç; parser'ın gerçek `seen` maskesini API çıktısına aktar ve target/optimization/stop-after-verify varlık bitleri için fixture assertion'ları ekle (kayıtlı, çalıştırılmadı).
- [x] `--project-config <path>` ile explicit OCF yüklemesini sürücüye bağla; config target/optimization değerlerini CLI override kurallarıyla uygula. Target profile adlarını 1–63 ASCII harf/rakam/`_`/`-` ile sınırla; path traversal değerlerini parser ve fixture'da reddet. Henüz bağlı olmayan include/dependency alanlarını ve linker gerektiren application output isteğini sessizce yok saymak yerine fail-closed reddet. Bu yol yalnızca `stop_after_verify` için kullanılabilir; test/build çalıştırılmadı.
- [x] OCC OCF parser/driver statik çapraz kontrolü: NX64/NXABI başlık alanları kaldırıldı; `format=auto` dışındaki Nexus OS NX64 değeri reddediliyor; target profil kimliği path separator/traversal karakterlerine kapatıldı. Negatif fixture'lar eklendi, test/build/CI çalıştırılmadı.
- [ ] Parser kabul ettikten sonra `myprojem/occ.ocf` dosyasını ekle ve proje README bağlantılarını güncelle.
- [x] OCC executable bütünlüğü, üretici provenance ve publisher imzası için bağımsız tasarım sözleşmesini tanımla: [OCC_EXECUTABLE_INTEGRITY_PROVENANCE.md](docs/compiler/OCC_EXECUTABLE_INTEGRITY_PROVENANCE.md). SHA-256 final executable üzerinde; Ed25519 imza adayı digest + compiler/build/timestamp/target/publisher iddialarını kapsar; algoritma wire formatı dondurulurken kesinleştirilecek. Bu yalnızca tasarım kapanışıdır; linker finalization, signing ve verifier uygulanmadı.
- [ ] Linker/artifact formatına göre provenance record encoding, digest/signature alanları ve native metadata yerleşimini dondur; Nexus OS NX64 kapsam dışıdır.
- [ ] Final linker/post-link adımında SHA-256 ve korumalı anahtar sağlayıcısıyla Ed25519 imza üretimini ekle; bağımsız `occ-verify` ve pozitif/negatif test matrisini oluştur.
- [ ] Publisher trust store, key rotation/revocation ve release signing politikasını tasarla; yerel geliştirme buildleri unsigned/development-key olarak açıkça işaretlenmeli.

### OCC proje manifesti — occ.nxrun

- [x] Eski `occ.nxrun` taslağını incele; mevcut sürücüde bulunmayan `-olib`, `-dll`, `-lsource` ve `--release` komutlarını yürütülebilir özellik gibi taşımadan kapsamını ayır.
- [x] Schema 1 manifest sözleşmesini ve sınırlarını `docs/compiler/OCC_NXRUN_PROJECT_MANIFEST.md` içinde tanımla.
- [x] OCC sürücüsüne `-nexus` / `--nexus` ekle; proje dizinindeki `occ.nxrun` dosyasını doğrula ve kaynakları sırayla ayrı compilation job olarak çalıştır.
- [x] `myprojem/occ.nxrun` dosyasını yeni şemaya geçir; README CLI kullanımını güncelle.
- [ ] Manifest parser/batch runner için pozitif-negatif CTest matrisi ekle ve toplu doğrulama penceresinde çalıştır. Şu an build/test/CI çalıştırılmadı.
- [ ] Modül bağımlılık grafiği, object/DLL üretimi ve linker tamamlandıktan sonra manifestte declarative library/link bölümlerini tasarla.

### Aktif görev sırası

Bu sıra tamamlanma kanıtı geldikçe yukarıdan aşağıya ilerletilir. Sonraki aşamaya ait işler, önceki aşamanın çıkış ölçütleri kapanmadan başlatılmaz.

1. [x] **Semantic → OIR runtime-check aktarımı ve OIR 1.4 sözleşmesi:** SemanticResult kayıtları, SEMANTIC_AST 1.6 aktarımı, OIR 1.4 obligation envelope, CHECK/COND_BRANCH/TRAP kayıtları ve fail-closed codec kapısı tamamlandı.
2. [x] **Bağımsız OIR Verifier temel doğrulaması:** CFG, SSA, dominance, opcode/type, CALL 1.3 ve runtime-check guard proof tamamlandı. CI run `49886507904` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind üzerinde 5/5 başarılı.
3. [x] **OIR schema 1.5 block-parameter / edge-argument SSA ve bağımsız Verifier:** Canonical giriş parametresi, CFG merge ve loop backedge modeli codec, Verifier ve testlerle tamamlandı. CI run `49933804777`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. Parametreli lowering ayrı lowering kapsamı olarak hâlâ kapalıdır.
4. [x] **OIR 1.6 Memory/Effect:** [OIR_MEMORY_EFFECTS.md](docs/oir/OIR_MEMORY_EFFECTS.md) içindeki pointer kind=9, global address-space registry (PRIVATE=1/SHARED=2), 24-byte LOAD/STORE metadata, atomic order/scope, 12-byte function-effect summary ve 84-byte header uygulandı. Public C records/getters, bounded codec, malformed/round-trip testleri ve bağımsız Verifier pointer/pointee/access, address-space capability, atomic metadata ve direct/transitive effect worklist tamamlandı. CALL zinciri ve recursive component positive/negative fixture'ları dahil. CI run `50045286247`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. Memory lowering ve memory-sensitive Optimizer pass'leri Semantic ownership/lifetime kanıtları eklenene kadar kapalıdır.
5. [ ] **Dönüşüm/promotion ve source-map doğrulaması:**
   - [x] SOURCE_MAP v1 ve CONVERSION_MAP v1 wire sözleşmeleri tanımlandı: [OIR_SOURCE_MAP_CONVERSION_MAP.md](docs/oir/OIR_SOURCE_MAP_CONVERSION_MAP.md). OIR_MODULE 1.6 payload değişmeden kalır; bağımsız Verifier, OIR_MODULE ile kaynak SEMANTIC_AST artifact'ini birlikte doğrular.
   - [x] Lowering workspace içinde Semantic type ID → OIR type ID eşlemesi eklendi; yalnızca kullanılan primitive türler tabloya alınır, `f*`/`d*` ayrımı schema 1.7 type flags ile korunur. `char`/`rune` ve henüz desteklenmeyen dönüşümler fail-closed kalır.
   - [x] OIR lowering, Semantic CONVERSIONS kayıtlarını CAST/SSA bağlantılarıyla CONVERSION_MAP sidecar'ına aktarır; her Semantic conversion kaydının eşlendiğini ve kullanılmayan conversion kalmadığını kontrol eder.
   - [x] OIR schema 1.7 type identity: `FLOAT_BINARY`/`FLOAT_DECIMAL`, `CHAR`/`RUNE` flags ve 12-byte type-record uyumluluğu eklendi; schema 1.6 payload/semantics değiştirilmedi. Unsupported primitive widths remain unmapped and fail-closed.
   - [x] Frontend SOURCE_MAP üretimi: source-unit byte length ve AST-node span tablosu AST artifact'ine yazılıyor; Semantic stage bölümü doğrulayarak byte-for-byte koruyor.
   - [x] Lowering SOURCE_MAP aktarımı: her OIR instruction için AST origin kaydı ve OIR_MODULE sidecar çıktısı eklendi; CI run `50085620439` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı.
   - [x] SOURCE_MAP v1 bounded C codec (source registry, AST span ve instruction mapping kayıtları), canonical ordering/reference/bounds validation ve pozitif/negatif testleri eklendi.
   - [x] CONVERSION_MAP v1 bounded C codec (Semantic↔OIR type/value/instruction provenance kayıtları), identity/CAST kuralları, implicit narrowing reddi, canonical ordering ve pozitif/negatif testleri eklendi; CI run `50061801658` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı.
   - [x] AST frontend payload full-span taşıma temeli: optional TLV `0xFFF0`–`0xFFF4`; `source_id` round-trip düzeltmesi CI run `50053812766` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 doğrulandı. Legacy `0xFFF0`–`0xFFF3` span'ları `source_id=0` ile okunmaya devam eder.
   - [x] Container section registry: SEMANTIC_RUNTIME_CHECKS=13 ve CONVERSION_MAP=14 tanımlandı; OIR container reader/writer bu section'ları required section olarak tanıyor. Round-trip fixture ve CI run `50061801658` 5/5 başarılı.
   - [x] Bağımsız Verifier iki-artifact girişini zorunlu kılar; SOURCE_MAP source registry/span eşitliğini ve her instruction origin kaydını doğrular. CONVERSION_MAP için Semantic kayıt birebirliği, module type eşleşmesi, SSA değerleri, CAST operand/result/origin bağlantısı, dönüşüm kind/flag kuralları ve her CAST'ın tekil eşlenmesi uygulanmıştır. Runtime-check içeren dönüşümler henüz fail-closed.
   - [x] Lowering/Verifier entegrasyonunda Semantic conversion kayıtları ve CAST/SSA bağlantıları pozitif fixture'larla doğrulandı; dangling source SSA value içeren fakat codec açısından geçerli CONVERSION_MAP sidecar'ının bağımsız Verifier tarafından reddedildiği negatif fixture eklendi (CI run 50135348112 bekleniyor).
   - [ ] Kalan çapraz-artifact fixture matrisi: eksik/fazla/duplicate mapping, dangling type, yanlış CAST destination/result/source origin, binary/decimal family mismatch, implicit narrowing ve runtime-check obligations.
   - [x] Lowering fonksiyon effect summary artık üretilen opcode descriptor flag'lerinden doğrudan türetiliyor; MAY_TRAP taşıyan shift/div gibi işlemler summary altında eksik bildirilmiyor.
6. [x] **Verifier çıkış kapısı:** Senkronize çalışma dalı commit'i `21a857089abff1945f1502617aaab98450f0f542` için CI run `50364503677` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. Desteklenen OIR sözleşmeleri doğrulandı; `STRING_BYTE_INDEX_BOUNDS` fail-closed kalır.
7. [x] **Optimizer pass envanteri:** [OPTIMIZER_PASS_INVENTORY.md](docs/compiler/optimizer/OPTIMIZER_PASS_INVENTORY.md) O1–O4 seviyelerini, pass sırasını, analiz invalidation, determinism, metadata koruma, trap/effect/memory bariyerlerini ve pass sonrası Verifier zorunluluğunu tanımlar.
8. [x] **ZONE hizalama tasarım adayı:** 64-byte hizalama requested/guaranteed ve base/object/stride ayrımıyla kaydedildi. Target allocator/ABI kanıtı olmadan OIR garantisine dönüştürülmez; L2/L3 residency anlamına gelmez.
9. [x] **O1 Optimizer kapanışı:** Beş ayrı pass ID ve fonksiyonu tamamlandı: 1 unsigned constant folding, 2 local algebraic simplification, 3 local SSA value forwarding, 4 conservative local CFG cleanup, 5 dead pure value elimination. Host `--o1` bu numeric sırayı izler ve her pass çıktısını bağımsız Verifier'a verir. Pass 4 aynı hedefli koşullu dalları ve aynı blokta sabit bool koşullarını dar önkoşullarla sadeleştirir; Pass 5 güvenli pure/non-trapping alt kümesini ID remap ederek temizler. Doğrudan pass, DLL, CFG-Verifier ve CLI pipeline testleri eklendi. Kod CI run `50490032972` ve son durum kaydı CI run `50491662578`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. `--o2` ve artık `--o3` etkindir; `--o4` ayrı profil tamamlanana kadar kapalıdır.
10. [x] **O2 standard scalar data-flow optimizasyonu:** Pass 6–9, cumulative host Pass 1→9 sırası ve her değişen pass sonrası bağımsız Verifier entegrasyonu tamamlandı. O2 profili exact CI run `50515013428` ile 89 CTest ve Windows, Ubuntu, macOS, ASan/UBSan, Valgrind 5/5 doğrulandı. `--o2` etkindir; `--o3` de artık etkinleştirildi. `--o4` sonraki profildir. Memory/alias dönüşümleri Semantic ownership/lifetime provenance tamamlanana kadar kapsam dışıdır.
11. [x] **O3 Pass 10 — conservative LICM (kod kapanışı):** [O3_LICM_DESIGN.md](docs/compiler/optimizer/O3_LICM_DESIGN.md) kapsamında natural-loop/preheader analizi, descriptor tabanlı effect gate, SSA operand dominance ve scalar type gate tamamlandı. `oir_optimizer_licm` güvenli unsigned integer arithmetic, integer comparison, bitwise ve constant alt kümesinde uygun bağımsız adayları preheader'a taşıyor; OIR_MODULE instruction/value/runtime-check/edge/memory referansları yeniden numaralandırılıyor. SOURCE_MAP ve CONVERSION_MAP remap'leri Optimizer DLL dispatch'e bağlandı; bilinmeyen/tekrarlı sidecar dönüşümü no-change yapıyor. Statik denetimde lookup-heavy scan sınırı instruction/obligation/block-parameter tablolarını kapsayacak şekilde sıkılaştırıldı, signed/FP arithmetic dışlandı ve SOURCE_MAP hata yolundaki sidecar bellek sızıntısı kapatıldı. Doğrudan dönüşüm, invalid permutation, metadata remap ve stage dispatch fixture'ları mevcut; signed arithmetic reddi regresyonu eklendi. **Kod tamamlandı; test ve CI çalıştırılmadı, birleştirilmiş test haftasına ertelendi.** Pass 11–12'nin C/stage implementasyonları da eklendi; host Pass 1→12 dizisi hazırlandı ve her pass için Verifier döngüsü kullanılıyor. `--o3` etkinleştirildi; host fixture'ları toplu doğrulama oturumunda çalıştırılacak.

12. [x] **O3 Pass 11 — Loop Strength Reduction (kod/entegrasyon):** [O3_PASS11_LOOP_STRENGTH_REDUCTION_DESIGN.md](docs/compiler/optimizer/O3_PASS11_LOOP_STRENGTH_REDUCTION_DESIGN.md). C dönüşümü ve O3-gated DLL dispatch bir canonical loop alt kümesi için uygulanmıştır: preheader sabitleri, latch recurrence ADD, header block parameter, SSA/edge-use rewrite, dense instruction-ID remap ve SOURCE_MAP/CONVERSION_MAP provenance işlemleri. Doğrudan ve stage fixture'ları kayıtlıdır. **Build/test/Verifier çalıştırılmadı; toplu test haftasını bekliyor.**
13. [x] **O3 Pass 12 — Conservative Loop Unrolling (kod/entegrasyon):** [O3_PASS12_LOOP_UNROLLING_DESIGN.md](docs/compiler/optimizer/O3_PASS12_LOOP_UNROLLING_DESIGN.md). C dönüşümü ve O3-gated DLL dispatch, 1–8 iterasyonlu canonical single-block post-tested loop alt kümesi için uygulanmıştır. SSA cloning, dense ID remap, final branch normalization, self-edge removal ve SOURCE_MAP/CONVERSION_MAP işlemleri mevcut. Doğrudan sınır/CFG ve stage fixture'ları kayıtlıdır. **Build/test/Verifier çalıştırılmadı; toplu test haftasını bekliyor.**
14. [x] **O3 host pipeline kod entegrasyonu:** Public `--o3` Pass 1→12 kümülatif dizisini çalıştırır; her pass sonucu bağımsız Verifier'dan geçirilir. Host CMake fixture'ı public CLI yolunu, pass sırasını ve Codegen sınırını kapsar. Test/CI henüz çalıştırılmadı; doğrulama kaydı toplu test oturumunda kapatılacak.
15. [ ] **O4 prerequisite — Target Profile handoff:** [O4_TARGET_PROFILE_HANDOFF_DESIGN.md](docs/compiler/optimizer/O4_TARGET_PROFILE_HANDOFF_DESIGN.md). [x] Append-only artifact kind 13 and bounded job-bound codec; [x] host parser/validator and immutable-byte loader; [x] single fixed `targets/` registry and `--target <profile_name>`, `--target list`, `--target new`; [x] legacy `spec_version=1.0` parser retirement and five family-profile migrations; [x] Codegen compatibility adapter; [x] optional third Optimizer input; [x] Optimizer DLL independent profile parsing/validation; [x] schema 2.2 resource-eligibility fields and structural checks; [x] parser and Optimizer/CLI fixtures registered (not run). [x] Define the binding contract: separate family and cpu_implementation profile roles, per-job --target/--cpu selection, compatibility gates, resolved job-profile identity/hash, family-only Codegen handoff and embedded per-fact evidence model (design §4.2). [x] Implement host profile-kind parsing and structural CPU implementation profile validation; add regression coverage for accepted identity-only schema 2.0 CPU profiles and missing vendor identity (registered, not run). [x] Add fail-closed family/CPU compatibility validation for role, architecture, word/address width, endian, allowlisted ABI, ISA base and required extension subset (positive/negative fixtures registered, not run). [x] Bind CLI-selected family/CPU profile names to the embedded descriptor IDs; reject mismatched registry filename/descriptor identity (negative fixture registered, not run). [x] Define normative `[scheduling_evidence]` grammar and bounded profile-level offset/string-pool representation. [x] Implement host C evidence parsing and structural validation: exact cardinality, unique fact keys, source class, bounded provenance fields and required references; schema 2.2 scheduling is CPU-implementation-only; identity-only CPU and family profiles may remain schema 2.0. [x] Add positive and negative parser/validator fixtures (registered, not run). [x] Implement deterministic resolved-profile artifact schema 2.1 with exact family/CPU bytes, length bounds and recomputed composition fingerprint; host pair loader validates both profiles and compatibility. [x] Add --cpu and enable --o4 with native host-family or explicit family selection plus explicit CPU profile; O4 runs cumulative Pass 1→13 and the Optimizer independently reparses/revalidates the resolved profile. [x] Implement Pass 13 bounded deterministic basic-block scheduler: SSA dependency DAG, critical-path priority, issue width, shared execution-resource capacity, per-opcode latency/II, shared per-resource lane reservations across different opcodes, deterministic tie-breaks, overflow-safe cycle arithmetic, transactional instruction-order rewrite and sidecar remapping. Require complete cost/evidence coverage for the eight-opcode single-instruction i64 subset before accepting an O4 CPU profile; comparisons remain unchanged until a boolean-lowering bundle model exists. [x] Register direct scheduler, resolved-artifact codec, host family/CPU pair-loader and Optimizer DLL Pass 13 fixtures (not run), including a cross-opcode shared-resource initiation-interval ordering case.
[x] Add Optimizer-side negative test: invalid evidence source is rejected even when the resolved artifact fingerprint is recomputed; verify exact CPU descriptor/evidence bytes survive resolved OIR handoff (registered, not run).
[x] Add end-to-end O4 CLI host→Optimizer DLL→independent Verifier fixture for Pass 1–13 using a clearly labeled synthetic CPU profile; Codegen intentionally stopped (registered, not run). [x] Add schema 2.2 CPU implementation candidate descriptors for `Intel_Core_i7_7700` and `Intel_Core_i5_7300HQ` under `omnicore-sdk/targets/`; both use the shared x86-64/AVX2 Kaby Lake baseline while retaining distinct SKU identity, eight opcode costs and 29 provenance records. Runtime validation remains pending. [x] Record shared Kaby Lake evidence and per-fact direct/proxy provenance for both profile evidence sets: [O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md](docs/compiler/optimizer/O4_KABY_LAKE_SHARED_CORE_EVIDENCE.md), [O4_I7_7700_PROFILE_EVIDENCE.md](docs/compiler/optimizer/O4_I7_7700_PROFILE_EVIDENCE.md), [O4_I5_7300HQ_PROFILE_EVIDENCE.md](docs/compiler/optimizer/O4_I5_7300HQ_PROFILE_EVIDENCE.md). ADD and IMUL are direct i7-7700 Kaby Lake measurements. [x] Complete exact-form evidence for SUB, NEG, BIT_AND, BIT_OR, BIT_XOR and BIT_NOT using explicit Skylake-family proxy provenance and LLVM Skylake Client cross-check; preserve zero-idiom distinctions and exact lowering scope. Pass13 single-µop issue_width=4 from the four integer ALUs; p0/p1/p5/p6 capacity=1 confirms the four-issue ceiling. Eight physical ports p0-p7 are not issue_width. [x] Populate candidate schema 2.2 descriptors for both CPUs with 29 evidence records each. [ ] Run host/Optimizer parser, scheduler, CLI and independent-Verifier tests before treating either profile as runtime-validated. [ ] Run all registered O4 parser/artifact/scheduler/CLI/Optimizer-DLL/independent-Verifier tests in the consolidated validation window. The five existing family profiles remain schema 2.0.

**Sınır:** Host runtime fault-event ABI/dispatch, runtime-check OIR proof'unun parçası değildir; OIR/Verifier sözleşmesi kararlı kaldıktan sonra ayrı runtime entegrasyon görevi olarak ele alınır.



- [x] Son string/char/rune regresyon kapanışı: CI run `49615054511`, Windows/Ubuntu/macOS + ASan/UBSan + Valgrind, 5/5 başarılı. Son commit `87574ef5` safe reference üzerinden string byte mutation girişimini de reddeden regresyonu içeriyor.
- [x] Semantic runtime-check üretimi: değişken integer→char/rune, rune→char ve unsigned runtime str[index] için ayrı kayıt; char→rune güvenli dönüşümünde ve sabit değerlerde gereksiz kayıt yok. CI run `49737828443` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind üzerinde 5/5 başarılı.
- [x] `SemanticResult` runtime-check tablosu ve Semantic üretimi: ayrı kayıt türleri, deterministik sıralama, duplicate/type/node validation, bounded allocation, cleanup, allocation-failure ve producer testleri. CI run `49737828443` 5/5 başarılı.
- [x] SEMANTIC_AST 1.6 `RUNTIME_CHECKS` sabit boyutlu codec, section ID 13, artifact writer/reader entegrasyonu ve AST/type referans doğrulaması eklendi. SemanticResult → SEMANTIC_AST writer round-trip CI run `49760963215`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı.
- [x] Runtime-check genişletilebilirlik mimarisi belgelendi: bağımsız check-kind registry, sabit ortak obligation envelope + kind-specific versioned payload, fail-closed unknown required checks ve obligation/guard ayrımı. Mimari karar, OIR_MODULE 1.4 obligation envelope, CHECK/TRAP opcode registry 1.3 ve bağımsız registry revision 1.0 ile somutlaştırıldı; host runtime fault-event ABI/dispatch ayrı ve henüz açık iştir.
- [x] Runtime-check yürütme modeli kararı: CHECK(kind, operands...) → COND_BRANCH(true=success, false=failure) → TRAP(fault_id, kind_id, payload...). İlk check/fault eşleştirmeleri ve operand/payload sözleşmeleri docs/oir ve docs/semantic altında tanımlandı.
- [x] OIR_MODULE 1.4 wire layout: 60-byte header extension, 52-byte fixed obligation records, bounded kind-specific payload area, independent check/fault registry revisions, 1.1–1.3 backward compatibility contract documented and implemented.
- [x] Independent C check-kind/fault registries (revision 1.0), descriptor-driven operand/fault payload validation, CMake target and CTest fixture implemented. Latest verifier CI run `49886507904`: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all successful (5/5).
- [x] OIR opcode registry 1.3: stable CHECK=100 / TRAP=101 IDs, generic bounded operand/result/terminator shape, and focused positive/negative shape assertions added.
- [x] OIR_MODULE 1.1–1.3 reader/writer fail-closed gate: reject CHECK/TRAP until schema 1.4 carries the required runtime-check obligations; add a legacy-schema negative fixture.
- [x] Implement OIR_MODULE 1.4 60-byte header, 52-byte fixed obligation table, bounded payload area, registry revisions, canonical-order/reference validation and obligation accessor; preserve 1.1–1.3 layouts. Positive round-trip and malformed payload-span fixtures added; CI run 49886507904 passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- [x] Add normative `docs/oir/OIR_RUNTIME_CHECKS.md`: Semantic acceptance/rejection, CHECK/COND_BRANCH/TRAP execution, operand and payload contracts, schema 1.4 layout, validation-layer rejection cases, extension procedure and implementation status; link from OIR_MODULE and Semantic runtime-check docs.
- [x] Schema 1.4 exact-capacity writer regression fixed: full 60-byte header is accounted for; tests cover exact capacity and one-byte-short rejection. Latest verifier CI run `49886507904` passes Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- [x] Independent OIR Verifier runtime-check proof implemented after CFG/dominance/SSA prerequisites. Tests cover obligation references, detached/duplicate/missing guards, branch polarity, bypass paths, CHECK-to-CAST target-type mismatch, failure-block alternate predecessor and TRAP/fault/payload mapping. Latest CI run `49886507904`: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind successful (5/5).
- [ ] Specify host runtime fault-event ABI and integrate runtime dispatch as a separate runtime/host integration task after the OIR contract and independent Verifier are complete.
- [x] Public AST C API `ASTStringView` borrowed-lifetime/copy-out ve bağımsız C consumer ownership regresyonları: CI run `49652580511`, Windows/Ubuntu/macOS + ASan/UBSan + Valgrind, 5/5 başarılı. Ayrı C translation unit public `ast.h`/`parser.h` API'sini kullanır; parser yok edildikten sonra consumer-owned kopyanın geçerliliğini doğrular. Bu, harici DLL yükleme testi değildir.

- [x] OIR 1.3 CALL signature codec ve bağımsız Verifier kontrolleri: callee/signature, calling convention, argument arity/type ve result presence/type doğrulamaları mevcut.
- [x] CALL regresyonları: geçerli direct CALL, argüman sayısı/türü, sonuç türü, void fonksiyonda beklenmeyen sonuç ve non-void fonksiyonda eksik sonuç testleri eklendi.
- [x] CI run 49544495165: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind başarılı.
- [x] CALL 1.3 test kapanışı ve OIR signature doküman eşitlemesi tamamlandı. Parametre SSA origin ve CALL lowering hâlâ kapsam dışıdır.
- [x] Dil kararı: `str` UTF-8 byte sequence; `char` tek byte (0–255); `rune` Unicode scalar value (surrogate aralığı hariç).
- [x] Parser girişinde kaynak genelinde UTF-8 doğrulaması: yorumlar dahil bütün kaynak byte'ları kontrol edilir; malformed lead/continuation byte ve byte tabanlı konum testleri eklendi.
- [x] Source-wide UTF-8 CI run `49590637988`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind başarılı.
- [x] Lexer/Parser rune literal (`r'…'`) ve string/rune `\\u{...}` scalar escape desteği eklendi; AST v9 mevcut `rune_value` alanını kullanır, Semantic scalar/payload invariant'ını doğrular.
- [x] Rune literal, Unicode escape sınırları, bozuk escape ve AST round-trip regresyonları: CI run `49615054511` Windows/Ubuntu/macOS + ASan/UBSan + Valgrind başarılı (5/5).
- [x] `cast(value, type)` için açık char/rune ↔ integer dönüşümleri ve compile-time aralık kontrolleri eklendi; örtük dönüşüm ve arithmetic promotion kapalı.
- [x] Scalar cast testleri CI run `49615054511` ile tüm beş işte başarılı; runtime-known range check'in OIR fault contract'ı açık.
- [x] `str[index]` byte offset ile `byte` döndürür; `loop(item in str)` byte iterasyonu yapar; Semantic index/foreach tür çıkarımı, bilinen literal byte sınırları ve regresyon testleri eklendi; in-place byte mutation UTF-8 bütünlüğü için reddediliyor.
- [x] String byte index/foreach, read-only byte erişimi ve safe-reference üzerinden mutation reddi CI run `49615054511` ile tüm beş işte başarılı. Runtime index bounds check'inin OIR sözleşmesi açık. Rune/code-point iteration, grapheme segmentation ve slicing gelecekteki String API kapsamıdır. C API pointer+explicit-length / embedded-NUL sınırı belgelendi; NUL terminatorsız/trailing-byte source pointer+length regresyonu aynı CI run'da geçti. External C consumer string-view ownership/lifetime testi CI run `49652580511` ile tüm beş işte başarılıdır; bu test ayrı C translation unit ABI tüketimini doğrular, dinamik harici DLL yüklemesini kapsamaz.
- [x] Semantic AST tüketiminde parser üretimli `char` literal invariants kontrolü: explicit length=1, unsigned value 0–255 ve payload byte eşitliği.
- [x] ASTLiteral'a `string_length` ve `rune_value` alanları eklendi; AST stream v9 bu alanları serialize/deserialize ediyor, v1–v8 eski akışlar okunmaya devam ediyor.
- [x] Parser string/char escape decoding yapıyor; AST decoded byte payload ve explicit `string_length` saklıyor. Empty string, `
`, `\\x00`, embedded NUL ve AST v9 round-trip testleri eklendi.
- [x] `char` literal'ı `lit_type=3` ve unsigned `int_value` ile 0–255 byte değerini taşıyor; `\\xFF` → 255 sınır testi eklendi.
- [x] AST v9 CI run `49555256688`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind başarılı.
- [x] Decoded string/char CI run `49562275661`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind başarılı.
- [x] Lexer ilk adımı: `char` literal'ı için tek byte sınırı, bilinmeyen escape reddi ve `\\xHH` iki haneli byte escape biçimi eklendi; ASCII dışı UTF-8 literal doğrudan `char` olarak reddediliyor.
- [x] Char Lexer değişikliği Windows/Ubuntu/macOS, ASan/UBSan ve Valgrind CI doğrulamasından geçti (run `49547076698`).
- [x] Semantic tür çözümleyicisine `rune` primitive kaydı eklendi; rune function-parameter type kabulü için regresyon testi eklendi.
- [x] Semantic rune literal kontrolü: scalar aralığı ve AST UTF-8 payload eşleşmesi doğrulanıyor; CI run `49615054511` başarılı.
- [x] Rune Semantic testinin Windows/Ubuntu/macOS, ASan/UBSan ve Valgrind CI doğrulaması başarılı (run `49547724618`).
- [ ] Ownership/move/copy ve area/zone ertelenmiş Semantic kontrolleri.
- [ ] Primitive representation, array/dynamic array/Map ve Semantic rule order kapanışları.
- [x] OIR 1.4 runtime-check obligation schema and scalar guard proof were completed as recorded above.
- [x] OIR schema 1.5 block-parameter / edge-argument SSA: codec, entry signature/type, incoming edge arity/type, SSA availability/dominance, diamond and loop backedge tests; CI run `49933804777` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). Parameterized lowering and general CALL lowering remain separate follow-up scope.
- [x] OIR 1.5 completion gate closed after final CI job inspection: all five jobs completed successfully; schema 1.5 is no longer pending.

> Aşağıdaki eski görev bölümleri tarihsel iş kayıtlarıdır. Güncel öncelik ve durum için önce bu bölüm ve `ROADMAP.md` esas alınır.

## P0 — Temel güvenilirlik

> Tarihsel başlangıç CI kaydıdır; güncel CALL doğrulaması 15 Aralık 2026 tarihli run `49544495165` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind üzerinde başarılıdır.

- [x] C kaynaklarının temiz checkout üzerinde derlenmesini sağla (GitHub Actions: Windows, Ubuntu, macOS).
- [x] C OCC için Windows build hedefi ve Linux/macOS build hedefleri oluştur.
- [x] Parser, semantic ve codegen için ayrı build hedefleri oluştur.
- [x] Config okuyucuyu bölüm/satır sırasından bağımsız hale getir (bölüm başlıklarından sonra gelen `language = "tr"` ayarıyla tanı testi).
- [x] CLI argüman ayrıştırmasını kaynak dosyası ve seçenek sırasına dayanıklı yap (hedef öncesi/sonrası, eksik hedef, bilinmeyen seçenek ve birden fazla kaynak testleri).
- [x] Path işlemlerindeki NULL pointer karşılaştırmasını kaldır; runtime config/lang/target/codegen yollarını executable konumundan çöz ve farklı CWD'den test et.
- [x] Parser/semantic/codegen hata durumlarını OCC çıkış koduna aktar (kod yolu mevcut; codegen yükleme hatası için ayrı failure-injection testi bekliyor).
- [x] Lexer, parser ve semantic için ayrı CTest programları ekle; token/konum, geçerli-geçersiz syntax, partial AST cleanup, geçerli program ve undefined symbol testlerini üç platformda doğrula (13/13).
- [ ] AST ve semantic bellek sahipliği/free kurallarını doğrula.

> Not: Bu bölümdeki eski geniş kapsamlı maddeler tarihsel başlangıç kontrol listesidir; güncel aktif sıra yukarıdaki "Aktif görev sırası" ve ilgili normatif spec/test kanıtları esas alınarak tek tek yeniden sınıflandırılır. Eski checkbox'lar tek başına güncel açık iş kanıtı değildir.

## P0 — Codegen öncesi AST / Semantic / OIR tamamlanması

- [ ] [docs/compiler/frontend/AST_OIR_COMPLETION_PLAN.md](docs/compiler/frontend/AST_OIR_COMPLETION_PLAN.md) içindeki AST node/field/ownership envanterini tamamla.
- [ ] Semantic scope/type/conversion/function/ownership/control-flow kurallarını test matrisiyle kapat.
- [ ] AST → semantic artifact → OIR lowering destek kapsamını node/opcode bazında belgeleyip test et.
- [ ] OIR opcode effects/type/terminator/memory/call sözleşmelerini tamamla.
- [ ] Verifier invariant/test matrisini tamamla ve pipeline invalid-artifact gate testlerini ekle.
- [ ] Bu çıkış ölçütleri tamamlanmadan Codegen/backend kapsamını genişletme.

## P0 — AST ve kaynak girdisi güvenliği

- [x] AST deserializer tüm alan okumalarında tam okuma kontrolü yapsın ve hatayı üst seviyeye taşısın.
- [x] Geçersiz node türlerini, negatif/aşırı string uzunluklarını, aşırı node sayısını ve aşırı iç içe derinliği reddet.
- [x] Sibling node listelerini iteratif oku; normal uzun statement listeleri derinlik sınırına takılmasın.
- [x] AST_UNPACK ve AST_NEXUS_HALT serialization/deserialization bellek düzenlerini düzelt.
- [x] AST_EXTERN_DECL için AST_FUNC_DECL ile ortak serialization/deserialization ve destroy dallarını ekle; alanların kaybolmasını önleyen round-trip regresyon testi ekle (üç platform CI: 10/10).
- [x] AST enum'undaki tüm düğüm etiketleri için allocation/type/line/col/next smoke round-trip testi ekle.
- [x] AST_LITERAL içindeki token type alanının serialization/deserialization dışında kaldığını düzelt; type, lit_type, int, float ve string payload alanlarını test et.
- [x] Truncated header, geçersiz node, bozuk string, özel node round-trip ve 700 sibling testlerini ekle.
- [x] Kaynak dosyası okuyucusunda fseek/ftell/fread sonuçlarını doğrula.
- [x] AST türlerinin tüm serialized alanları için field-level round-trip fixture matrisi ekle; her türün serialize → deserialize çıktısı byte-equality ile karşılaştırılıyor (Windows/Ubuntu/macOS CI 10/10).
- [x] GCC ASan/UBSan seçeneği ve Ubuntu CI işi ekle; semantic scope içindeki type_name sızıntısı bulundu ve giderildi, sanitizer altında 10/10 test geçti.
- [x] Valgrind Linux CI işi ekle; 10/10 test definite/indirect leak kontrolüyle geçti.
- [x] AST serializer yazma hatalarını API dönüş değeriyle raporla; parser_save_ir serialization ve fclose hatalarını kontrol etsin, OCC kayıt başarısızsa codegen'e geçmesin.

  > AST field-level round-trip matrisi Windows/Ubuntu/macOS'ta; ASan/UBSan ve Valgrind Ubuntu'da doğrulandı. Daha geniş semantic allocation-failure ve ownership testleri açık.

## P0 — Nexus Flow DLL / EXTERN / Macro dil katmanları

- [x] **DLL giriş sözleşmesini dil referansında sabitle:** EXE için `f:main()`, kendi DLL'imizde export bildirimi için `dllexp:`; `main` DLL giriş noktası değildir. `dllexp:` parser/AST ve gerçek export metadata uygulaması hâlâ açık.
- [ ] **DLL export/import sözleşmesini tamamla:** `dllexp:` fonksiyon bildiriminin AST/Parser temsili, export visibility metadata'sı, EXE `main` zorunluluğu ile DLL giriş kuralının target/build doğrulaması, Module Interface üretimi, ABI ve sembol isim eşlemesi, `import(path)` runtime yükleme/handle/release yaşam döngüsü. Mevcut syntax referansı §11 esas alınır; `dllexp:` sözdizimi korunur.
- [ ] **EXTERN directive katmanını tamamla:** mevcut `exf:` ve `!!=linkname` desteğini koru; `!!=[target ...]` koşullu bloklarının Lexer/Parser/AST/Preprocessor veya Directive katmanındaki gerçek sahibi belirlenip uygulanmalı; target'a göre link girdisi seçimi, `!!=link` metadata'sı, ABI/pointer doğrulaması ve platformlar arası negatif/pozitif testler tamamlanmalı. Syntax referansı §12 ve §15 birlikte güncellenecek.
- [ ] **Macro/Preprocessor katmanını tamamla:** `:macro!` tanımı ve `!!=Name!` çağrısı için ayrı, sınırlandırılmış expansion aşaması; token-tree/typed parameter kuralları, recursion/expansion limitleri, hygiene ve name collision politikası, source-map/diagnostic provenance, AST öncesi/sonrası pipeline konumu ve C test matrisi. Syntax referansı §13'teki örnekler uygulanıp doğrulanana kadar tasarım örneği olarak kalacak.
- [ ] DLL, EXTERN directive ve Macro özellikleri için birbirinden bağımsız feature gates ve tamamlanma ölçütleri tanımla; birinin tamamlanması diğerini otomatik tamamlanmış saydırmasın.
## P0 — Dil ve semantik

- [ ] Token envanterini dil spesifikasyonuyla karşılaştır.
- [x] Enum'da tanımlı fakat lexer'da eşlemesi olmayan 13 token/primitive type'ı tanı (asm, fastexec, break, echo/send/receive, f32/f64, bool/bit/byte/hex/void/any); is_err yanlış uzunluk karşılaştırmasını düzelt.
- [x] Token başlangıç byte offset/line/column ve source span length alanlarını ekle; multiline string line sayımını düzelt ve test et.
- [x] Kapanmayan block comment'i TOKEN_ERROR olarak source span ile bildir; lexer'ın ardından EOF'a ulaşmasını test et.
- [ ] The 15 Keys operatörlerinin token öncelik ve çakışma testlerini ekle.
- [ ] AST düğüm sözleşmesini ve source location bilgisini sabitle.
- [x] Multi-rule (`rules`), `apply rules`, `on` blokları, expression/block lambda, `_>` relocate ve `unroll(count)->loop` syntax'larını C parser + AST'ye ekle; AST lifecycle/codec ve OIR bridge node IDs 87–96'yı tamamla. Parser AST şekil testi ve tüm node-kind OIR writer/reader testleri eklendi; CI run `41459659779` Windows/Ubuntu/macOS + ASan/UBSan + Valgrind başarılı.
- [x] Semantic frontend baseline for new AST forms: arm-local select/scan pattern bindings and duplicate checks; ruleset symbols/signatures; apply argument count/type checks; trigger event registration and `on` event validation; lambda parameter scopes; relocate source/destination type compatibility; non-negative integer-literal unroll bounds. Added semantic behavior tests and semantic-result scope/visibility integration coverage; CI run `41462178481` Windows/Ubuntu/macOS + ASan/UBSan + Valgrind passed.
- [ ] Remaining semantics: closed-enum pattern resolution/exhaustiveness; active-apply-context validation and rule execution effects; lambda function types/captures/return inference; relocate source invalidation/destination ownership; constant-expression unroll evaluation/expansion; rolling retry runtime semantics; complete semantic artifact and lowering coverage.
- [x] `if/elsif/els` ve conditional action parser yollarını kaynakta doğrula; conditional action'ın AST_IF canonical biçimini matrix'e kaydet (semantic/round-trip testleri hâlâ açık).
- [ ] Unified loop'un canonical metadata'sı ve rolling retry'nin runtime/semantic davranışını tamamla. Foreach `in` syntax'ı ve `unroll(count)->loop` parser/AST/OIR desteği eklendi; `?(count, delay ms)->target` parser'ı bounded integer validation ile retry_count/retry_delay alanlarına aktarır. Semantic sabit sınır doğrulaması ve lowering açık.
- [x] Statement-level conditional action shorthand: `(condition) -> break;` / `continue;` ve diğer açık statement başlangıçları koşullu kontrol akışı olarak ayrıştırılır; `source -> target/process()` ve `-> { ... }` Nexus Flow pipe olarak kalır. Parser AST ve semantic loop-context testleri eklendi; CI run `41364158463` Windows/Ubuntu/macOS + ASan/UBSan + Valgrind başarılı.
- [ ] Scope, type promotion, ownership ve control-flow kurallarını testlerle doğrula.
- [ ] Hata ve warning API'sini ortaklaştır.

## Intent sistemi — ertelendi

- [x] Yalnızca kavramsal ayrımı kaydet: `!!=` açık derleyici talimatı, `@` gelecekteki AI katmanına niyet bildirimi.
- [ ] AI katmanı tasarlanmaya başlandığında Intent sistemini uçtan uca yeniden ele al: gramer, veri modeli, bağlam, AST/OIR, AI etkileşimi ve doğrulama.
- [ ] AI katmanı bulunmadan `@` için varsayımsal parser davranışı veya sabit intent kategorileri geliştirme.

> Bu başlık şimdilik aktif geliştirme sırasına alınmamıştır. Ayrıntılı tasarım, AI bileşeninin gerçek gereksinimleri ortaya çıktığında yapılacaktır.

## P0 — Ara temsil

- [x] AST serialization ile OIR container/payload kavramlarını ve API'lerini ayır.
- [x] Kanonik OIR v1 container sözleşmesini ve ilk payload schema'larını tanımla.
- [x] C OIR writer/reader geliştir ve CTest'e bağla.
- [x] Bozuk/truncated/uyumsuz OIR dosyaları için temel güvenlik testlerini ekle.
- [ ] C AST stream ile hedeflenen kanonik OIR v1 formatı arasındaki farkları ve migration gereksinimlerini belgeleyin.

## P1 — Backend ve optimizasyon

- [ ] Mevcut .target dosyalarını envanterle ve docs/compiler/targets/TARGET_MODEL.md sözleşmesiyle karşılaştır.
- [x] Runtime OS/architecture tespiti ve host-default target çözümleyicisi tasarlandı ve sürücüye eklendi; desteklenmeyen kombinasyonlar fail-closed.
- [ ] Windows/Linux/macOS target profillerini mevcut dosya formatına geriye uyumlu biçimde eşle.
- [ ] Target descriptor şemasını OS/arch/ABI/format/CPU feature alanlarına ayır.
- [x] Host OS + gerçek çalışma zamanı makine mimarisine göre varsayılan hedef çözümlemesini ekle (`uname` / Windows native system API); CPU mikro-mimari tespiti bu kapsamda değildir.
- [ ] Windows, Linux ve macOS hedef matrisi ve ABI farklarını belgeleyip test et.
- [ ] x86-64 ve AArch64 için gerçek backend kapsamını ayrı ayrı belirle.
- [ ] CPU model/feature seçimini backend capability kontrolüne bağla.
- [ ] Target dosyası ile gerçek backend desteğini ayır.
- [x] Target parser'da bounded string parsing ve alan uzunluğu doğrulaması uygula.
- [x] Eksik target dosyası, bilinmeyen alan ve bilinmeyen feature için açık hata üret.
- [x] Target parser testlerini Windows/Ubuntu/macOS CI üzerinde doğrula (geçerli beş descriptor, eksik dosya, uzun satır/alan, eksik alan, duplicate key, unknown key/section, invalid arch/feature; 10/10 CTest).
- [x] Windows DLL, Linux .so ve macOS .dylib codegen yükleme/bağlama yollarını uygula (üç platform CI build/test).
- [x] Codegen modülü yüklenemediğinde veya IR kaydı başarısız olduğunda derlemeyi başarılı göstermeyen hata davranışını uygula.
- [ ] Target listeleme ve target dosyası çözümlemesini platformdan bağımsız hale getir.
- [ ] Optimizer pass altyapısını kur.
- [ ] Her optimizer pass için davranış eşdeğerliği testleri ekle.

## P2 — SDK ve araçlar

- [ ] occ.ocf yapılandırma gramerini tanımla.
- [ ] .nxr build akışını tasarla ve uygula.
- [ ] stdlib/dpslib bağımlılık çözümlemesini doğrula.
- [ ] Tekrarlanabilir paketleme ve kurulum akışı oluştur.
- [x] CI build/test hattı ekle (Windows, Ubuntu, macOS matrisi).

## P2/P3 — IDE ve isteğe bağlı özel işlemci

- [ ] OCE IDE'yi kararlı compiler API'sine bağla.
- [ ] Debugger ve OIR/source-map inceleyicisi geliştir.
- [ ] Runtime/threading özelliklerini test et.
- [ ] Gerekirse ileride özel işlemci target/backend eklentisi ekle; genel derleyici yolunu buna bağımlı yapma.

## Klasör yapısı

Hedef yapı docs/project/PROPOSED_LAYOUT.md içinde tanımlıdır. Fiziksel taşıma, build betikleri ve testler yeni yollarda doğrulanmadan yapılmayacaktır.

## Sonraki tek iş

OCC CLI'de OIR Lowering → OIR Verifier → Codegen DLL hattı entegre edildi. Açık işler: OIR/Codegen kapsamını genişletmek, yeni assembly çıktısını legacy Codegen ile karşılaştırmak ve parity tamamlanınca legacy köprüyü kaldırmak.


## P0 — Modüler derleyici pipeline (uygulama devam ediyor)

- [ ] Her derleme aşaması için bağımsız shared library hedefi oluştur (Windows DLL / Linux SO / macOS dylib).
- [x] Draft sürümlenmiş C module ABI'sini tanımla: descriptor, stage ID, ABI version, artifact tür/sürüm, process/result ve ownership; host-side descriptor/invocation validation testlerini ekle. **ABI henüz freeze edilmedi; stage-specific parser adapter ve dynamic loader testleri açık.**
- [x] İlk job-owned diagnostic collector ve strict output gate C API'sini oluştur; severity count, source span ve owned text storage testlerini ekle.
- [x] Collector'ı ParserContext/SemanticContext'e bağla; OIR DIAGNOSTICS schema 1.0 codec'ini ekle ve round-trip/malformed-input testlerini CI'da doğrula.
- [x] Parser token diagnostics için half-open byte span + başlangıç/bitiş satır ve byte sütunlarını kaydet; tekrarlanan kod parçasının ikinci satırdaki konumunu doğrulayan regresyon testi ekle (Windows/Ubuntu/macOS CI başarılı).
- [x] Hata checkpoint'i için `OIR_VALIDITY_INVALID` SOURCE_UNIT + DIAGNOSTICS birleşik artifact writer'ı ve round-trip testi ekle (36/36 CTest; Ubuntu/macOS/Windows build-test hattı başarılı).
- [x] OCC host failure store: `occ-errors/job-<job_id>.oir` yoluna temp-file + rename ile atomik checkpoint; parser/semantic tanılarını kaynak baytlarıyla birlikte sakla, DLL'lere filesystem yetkisi verme (Windows/Ubuntu/macOS 36/36 CTest; ASan/UBSan ve Valgrind başarılı).
- [x] OCC host kaynaklı OIR yazma ve Codegen yükleme/sembol/çalıştırma hatalarını ayrı stage ID ve structured diagnostics olarak kaydet; hata artifact'ına dahil et.
- [x] İlk per-job CompilationContext: job ID, copied options, stop-after stage, lifecycle state ve job-owned diagnostics; strict output gate testleri.
- [ ] Hata/uyarı biriktirme ve mümkün olan aşamalarda devam etme davranışını uygula.
- [ ] Artifact geçerlilik durumlarını tanımla: valid / partial / invalid / none.
- [ ] Varsayılan strict output gate: error veya warning varsa final artifact yayımlama.
- [ ] `--stop-after <stage>` ve checkpoint artifact yazımını ekle.
- [x] OIR_MODULE tüketen ilk target-specific Codegen DLL'ini ortak `OccStageModuleV1` ABI'siyle ekle (OIR_ASSEMBLY 1.0 üretir; eski `codegen_run` henüz korunur).
- [ ] Legacy `codegen_run` ve host AST materialization köprüsünü parity testleri tamamlanmadan kaldırma; parity tamamlandığında kaldır.
- [x] Lexer, parser ve semantic analyzer'ı ayrı DLL/SO/dylib modüllerine ayır.
- [ ] Bağımsız derleme işlerini paralel çalıştır; modül thread-safety/reentrancy sözleşmesini test et.
- [ ] Kuyruk/back-pressure, job cancellation ve final output atomic publish testlerini ekle.
- [ ] IR, optimizer pass, target validation, backend, assembler ve linker aşamalarını ayrı modüllere böl.

> Mimari karar ve tasarım belgesi eklendi. Bu görevler henüz kodlandı veya CI ile doğrulandı olarak işaretlenmemiştir.

## Sonraki tek iş

OCC CLI'de Semantic → OIR Lowering → OIR Verifier → Codegen stage zinciri çalışıyor. Legacy AST materialization köprüsü yalnızca eski `codegen_run` parity yolu için korunuyor.


## P0 — OIR ortak artifact standardı (tasarım taslağı eklendi)

- [x] OIR v1.0 container binary layout'unu (magic, header byte offsets, numeric IDs, flags, section header) tanımla.
- [x] Container in-memory reader/writer C API'sini tanımla (opaque module ABI/ownership entegrasyonu sonraki iş).
- [x] Header/section bounds, truncation, bad magic, total-length mismatch, unknown required section, missing payload ve small-buffer testlerini ekle. [ ] Checksum algoritması ve fuzz/property testleri açık.
- [x] SOURCE_UNIT ve TOKEN_STREAM payload şemalarının ilk 1.0 taslağını tanımla (docs/oir/OIR_PAYLOAD_SCHEMAS.md).
- [x] SOURCE_UNIT schema 1.0 C codec ve round-trip/UTF-8/length güvenlik testlerini ekle.
- [x] TOKEN_STREAM schema 1.0 C codec, stable token ID doğrulaması, source-span/EOF kontrolleri ve diagnostic-reference testlerini ekle.
- [x] Lexer Token → OIR record ve OIR TOKEN_STREAM → parser Token handoff adapter'larını ekle; parser'ın pre-tokenized token array tüketimini uçtan uca test et.
- [x] AST payload schema 1.0 taslağını ve 80 node kind / field ID registry'sini tanımla.
- [x] Frontend AST tag'leri ile sabit OIR node-kind ID'leri arasında bağımsız mapping API'si ve 80/80 bijection testi ekle (Windows/Ubuntu/macOS, ASan/UBSan ve Valgrind CI başarılı).
- [x] Bounded AST payload codec, graph/reference validation ve frontend round-trip testlerini tamamla (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı); parser checkpoint OIR handoff sonraki aşama. Tasarım: OIR_AST_CODEC_IMPLEMENTATION.md.
- [x] Frontend AST pointer index: canonical preorder, caller-owned open-addressing table, 1-based stable IDs, repeated pointer/depth/root/span checks (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] Frontend AST → OIR bounded writer: exact size preflight, all 80 node kinds, TLV/scalar/token/string emission, caller-owned buffers, schema + graph verification (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] OIR AST → frontend reader/materializer: full validate-before-allocate, disconnected node/string allocation, no-fail pointer-link pass, direct cleanup on failure (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] Real parser fixture AST → OIR → AST → OIR canonical byte-for-byte round-trip + her payload byte'ında deterministik tek-bit mutation sweep (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] AST payload'ını standart OIR_KIND_AST container içine saran writer/reader adapter'ı; header, job ID, parser stage, required payload section ve malformed envelope testleri (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] Gerçek parser fixture'ını OIR AST artifact üzerinden geçirip tekrar serialize etme; iç payload byte-eşitliği ve tüm container baytlarında deterministik tek-bit mutation sweep (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] AST payload header/node record bounded writer-reader katmanını ve node/TLV/string reference sınır testlerini ekle (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] AST graph validator: NODE_REF + sibling edge sahiplik sayımı, root reachability, orphan/cycle ve 512 derinlik denetimleri (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] Node-kind field schema validator: 80 node kind için required field/type kontrolü ve unknown optional field uyumluluk testleri (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] AST TLV primitive writer/reader: bounded buffer, canonical field ordering, value-width ve malformed-input testleri (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] DIAGNOSTICS section schema 1.0 payload codec'ini uygula ve malformed-input testlerini ekle.
- [ ] SOURCE_MAP section payload codec'ini uygula.
- [ ] SEMANTIC_AST payload şemasını tanımla.
- [ ] Canonical OIR_MODULE için type system, opcode registry, control-flow, memory/ownership ve SSA kararlarını ayrı spec'te ver.
- [ ] Eski C AST stream dosyaları için gerekirse açık migration aracı tasarla; eski dosyaları OIR v1 gibi okumaya çalışma.

 > OIR_FORMAT.md'de container v1.0 byte layout ve başlangıç numeric ID'leri sabitlendi. SOURCE_UNIT, DIAGNOSTICS ve TOKEN_STREAM payload codec'leri eklendi; lexer Token → OIR record dönüşümü ve diagnostic ID referansı test edildi.

## Güncel uygulama sırası

1. OIR container binary layout ve C reader/writer API.
2. Job-owned diagnostic collector ve CompilationContext.
3. [x] SOURCE_UNIT / TOKEN_STREAM payload codec'leri ve lexer Token → OIR record adapter'ı.
4. [x] OIR TOKEN_STREAM → parser token adapter'ı ve gerçek parser handoff.
5. [x] Ortak module ABI, gerçek Parser DLL/SO/dylib ve host-owned dynamic loader.
6. OCC ana derleme akışını SOURCE_UNIT → TOKEN_STREAM → Parser DLL → AST OIR handoff'una bağla; semantic/checkpoint entegrasyonunu uçtan uca doğrula.


## OIR v1 container — ilk C uygulaması eklendi

- [x] İlk v1.0 container byte layout'u belirlendi: 44-byte header, 16-byte section header, little-endian, length-delimited.
- [x] Artifact kind, validity ve section type başlangıç numeric ID'leri sabitlendi.
- [x] `omnicore-sdk/src/c/oir/oir.h` ve `oir.c`: bounded in-memory writer, validating reader ve section view API.
- [x] `test_oir.c`: round-trip, little-endian alan, truncated input, bad magic, total-length mismatch, oversized section, unknown required section, missing payload ve küçük output buffer testleri.
- [x] CMake'e `occ_oir` static utility target'ı ve OIR CTest kaydı eklendi.
- [x] Ubuntu/macOS CMake+CTest 14/14 ve Ubuntu ASan/UBSan doğrulandı. [ ] Windows build/test ve Valgrind sonuçları bekleniyor.
- [ ] Fuzz/property testleri ve header-extension uyumluluk testlerini ekle.
- [x] 160 frontend token türü için sembolik OIR ID mapping ve round-trip testi ekle (Windows/Ubuntu/macOS 16/16; Ubuntu ASan/UBSan ve Valgrind başarılı).
- [x] SOURCE_UNIT payload codec CTest: Windows/Ubuntu/macOS 15/15; Ubuntu ASan/UBSan ve Valgrind 15/15.
- [x] SOURCE_UNIT ve TOKEN_STREAM payload schema 1.0 taslağı; 160 token türü için OIR_TOKEN_REGISTRY.md stable ID listesi.

> Not: `occ_oir` şu an container yardımcı kütüphanesidir; compiler stage DLL'leri henüz OIR artifact tüketip üretmiyor. Stage ABI ve payload schema entegrasyonu sonraki adımlardır.


## Stage Module ABI / DLL boundary — Draft (not frozen)

- [x] Fixed-width versioned C ABI header: descriptor, OIR input spans, caller-owned output buffer, status/result, capabilities and export symbol.
- [x] Host-side descriptor/invocation validation: ABI versions, struct sizes, artifact kind masks, required inputs, OIR validity, job ID and partial-input capability.
- [x] Test-only pass-through shared library and dynamic load/process/unload test; output-buffer retry and artifact validation (Windows/Ubuntu/macOS + ASan/UBSan/Valgrind CI başarılı).
- [x] Build the real parser-stage DLL/SO/dylib: consume SOURCE_UNIT + TOKEN_STREAM OIR artifacts, reconstruct tokens against source bytes, run parser in memory, and emit OIR_KIND_AST artifact.
- [x] Add stage-module diagnostic callback to the draft ABI; verify code, message, hint, source ID, line/column and byte spans reach the OCC-owned collector. ABI freeze still waits for the real parser-stage adapter.



## Gerçek Parser stage modülü — tamamlandı

- [x] Parser DLL/SO/dylib: SOURCE_UNIT + TOKEN_STREAM OIR girdilerini doğrula, tokenları kaynak baytlarıyla eşleştir, in-memory parser çalıştır, AST OIR üret.
- [x] Parser modülünün tanılarını invocation diagnostic sink üzerinden raporla; hata halinde geçerli AST artifact üretme.
- [x] Gerçek dinamik modül testinde diagnostic callback ve exact source span doğrulandı. OCC failure checkpoint bağlantısı host pipeline entegrasyon testinde ayrıca doğrulanacak.


- [x] Real parser stage DLL end-to-end test: valid SOURCE_UNIT + TOKEN_STREAM -> AST artifact; NEED_OUTPUT_BUFFER retry; invalid syntax -> diagnostic sink and zero published AST output (Windows/Ubuntu/macOS, ASan/UBSan and Valgrind CI).
- [x] Validated OIR AST payload → frontend AST reader/materializer: validate-before-allocate, disconnected node/string allocation, no-fail pointer-link pass and independent failure cleanup (not `ast_destroy()` on a partial graph); real reader tests are included in the cross-platform CTest matrix.


## OCC Dynamic Stage Loader — 31 Ekim 2026

- [x] Host-owned occ_module_loader bileşeni: Windows LoadLibrary/GetProcAddress veya POSIX dlopen/dlsym ile tam modül yolunu yükle.
- [x] Export sembolünü çöz, ABI v1 descriptor'ını doğrula; yükleme hatası, eksik sembol ve geçersiz descriptor durumlarını ayrı status kodlarıyla döndür.
- [x] Ortak invocation köprüsü: host diagnostic sink kur, OIR girdilerini ABI validator'dan geçir, NEED_OUTPUT_BUFFER yanıtında modülün istediği kesin kapasiteyle retry et.
- [x] Başarılı çıktıyı host tarafında tekrar OIR olarak aç; artifact kind, producer stage, job ID ve validity alanlarını descriptor/result ile karşılaştır. Başarısız modül çağrısında çıktı pointer'ı yayımlama.
- [x] Pass-through fixture testi: load/invoke/retry/callback/unload; eksik export ve bulunamayan dosya testleri.
- [x] Gerçek Parser DLL testi artık doğrudan process() çağırmak yerine OCC host loader üzerinden geçerli ve hatalı kaynakları çalıştırıyor; exact diagnostic span ve başarısızlıkta sıfır çıktı doğrulanıyor.
- [x] CI'da loader ve gerçek Semantic DLL testlerini Windows/Ubuntu/macOS + ASan/UBSan/Valgrind matrisinde doğrula (CI run `41325592201` ve sonraki `41364158463` başarılı).
- [x] `main.c` ana akışını host loader + OIR handoff'a taşı; Lexer → Parser → Semantic DLL zincirini gerçek CLI'da çalıştır ve hata checkpoint'ini kaynak girdisine bağla. AST materialization yalnızca henüz ortak stage ABI'ye taşınmamış legacy Codegen köprüsü için tutuluyor.
- [ ] Modül başına çağrı serileştirmesini ve aynı job collector'a diagnostic callback kilidini OCC dispatcher seviyesinde uygula. Loader şu anda host çağrısı başına callback kurar; collector'ın kendisi thread-safe değildir.


## OCC CLI → Parser DLL OIR pipeline — 31 Ekim 2026

- [x] OCC host lexer çıktısını SOURCE_UNIT + TOKEN_STREAM OIR artifact'larına dönüştürür; lexer tanıları TOKEN_STREAM içindeki DIAGNOSTICS section'ında stable diagnostic ID'leriyle taşınır.
- [x] OCC parser stage DLL'sini executable yanındaki runtime modül dizininden yükler ve host-owned dynamic loader üzerinden çağırır.
- [x] Parser DLL'nin AST OIR çıktısını host tarafında yeniden doğrula ve AST materializer ile semantic frontend nesnelerine dönüştür.
- [x] Semantic analiz artık parser DLL'den gelen AST üzerinde çalışır; eski statik parser_run(ctx) ana akıştan kaldırıldı.
- [x] Parser DLL hatasında job diagnostic collector + orijinal kaynak baytları failure checkpoint'e yazılır. CLI CTest, checkpoint dosyasında kaynak baytlarının birebir bulunduğunu doğrular.
- [x] Lokalize OCC kopyasının yanında parser DLL'nin de deploy edilmesini sağla.
- [x] **CI run 41174447616:** Windows, Ubuntu ve macOS build/test başarılı; CTest 39/39; Ubuntu ASan/UBSan ve Valgrind başarılı.
- [x] Lexer'ı bağımsız DLL stage'e ayır; OCC'nin statik lexer çağrısını kaldır ve SOURCE_UNIT → lexer DLL → TOKEN_STREAM → parser DLL zincirini gerçek CLI'da çalıştır.
- [x] SEMANTIC_AST schema/codec, artifact validator/writer ve `occ_semantic_stage` DLL/SO/dylib oluştur; OCC CLI'da AST OIR → Semantic DLL → SEMANTIC_AST OIR zincirini çalıştır. Host AST materialization yalnızca legacy Codegen köprüsüdür; Codegen'in SEMANTIC_AST tüketmesi ayrı açık görevdir.
- [x] OIR_MODULE→OIR_ASSEMBLY üreten yeni Codegen stage'i ortak ABI'ye taşı; legacy `codegen_run` ayrı entry-point olarak parity süresince korunuyor.
- [ ] Eski `codegen_run` el sıkışmasını kaldır ve final assembly çıktısını yeni stage'e geçir; önce parity testleri tamamlanmalı.
- [ ] Aynı job diagnostic collector'a erişen çağrılar için synchronized dispatcher/serialization policy ekle.


## Independent Lexer stage DLL — 31 Ekim 2026

- [x] `occ_lexer_stage` DLL/SO/dylib: tek SOURCE_UNIT girdisini doğrula, stable token ID + source span içeren TOKEN_STREAM üret.
- [x] Lexer hatalarını origin stage `OCC_STAGE_LEXER` ile job collector'a ekle; TOKEN_ERROR kaydına 1-based diagnostic ID yaz ve aynı diagnostics tablosunu TOKEN_STREAM artifact'ına ekle.
- [x] Diagnostic callback yalnızca yeterli output buffer bulunduğunda çağrılır; NEED_OUTPUT_BUFFER retry aynı hataları collector'a iki kez eklemez.
- [x] Gerçek lexer DLL testinde unterminated string, token span, diagnostic payload, callback ve output-buffer retry doğrulandı.
- [x] OCC ana CLI statik lexer döngüsünü kaldırdı; lexer DLL TOKEN_STREAM çıktısı doğrudan parser DLL girdisi oldu.
- [x] **CI run 41174917131:** Windows, Ubuntu ve macOS başarılı; CTest 40/40; Ubuntu ASan/UBSan ve Valgrind başarılı.


## P0 — SEMANTIC_AST OIR and Semantic stage — 31 Ekim 2026

- [x] Inspect current semantic checker and document the boundary between transient `SemanticContext/Slot` state and a durable semantic result model.
- [x] Draft `OIR_SEMANTIC_AST.md`: preserve AST node IDs/payload; define scope, type, symbol, relation and node-annotation tables; reserve explicit conversion records without claiming numeric promotion is implemented.
- [x] Register semantic OIR section IDs and freeze the bounded wire record layout after codec/validator tests.
- [x] Implement SEMANTIC_AST section codecs and round-trip/malformed-input tests.
- [x] Refactor the initial semantic result model to emit scope/symbol/type/annotation/relation records; broader language rules and conversion records remain separate work.
- [x] Implement `occ_semantic_stage` DLL/SO/dylib using `OccStageModuleV1`, AST input and SEMANTIC_AST output.
- [x] Integrate Semantic DLL in OCC and validate its SEMANTIC_AST output; retain host AST materialization only as a temporary legacy Codegen bridge.
- [x] Pass SEMANTIC_AST through the new IR Lowering DLL in the OCC CLI; host validates and checkpoints the OIR_MODULE output (CI run 41366127592).
- [x] Add a target-specific Codegen DLL using the common `OccStageModuleV1` ABI; consume OIR_MODULE 1.1 and emit OIR_ASSEMBLY 1.0.
- [ ] Compare new and legacy assembly behavior on the supported fixture set; remove the legacy `codegen_run` handoff only after parity tests.



## Independent OIR Lowering stage DLL — 2 Kasım 2026

- [x] `occ_oir_lowering_stage` DLL/SO/dylib: accepts one validated SEMANTIC_AST artifact and emits a complete OIR container carrying OIR_MODULE 1.1.
- [x] Stage-specific input validation: artifact kind/schema, producer stage, validity and job ID; semantic AST graph and cross-table validation before lowering.
- [x] Per-invocation workspace ownership; no AST or semantic pointers cross the module ABI. Current stage resource cap: 65,536 AST nodes.
- [x] Deterministic/reentrant/stateless descriptor and stable stage/module IDs (`OCC_STAGE_OIR_LOWERING=7`, module ID `0x00010004`).
- [x] Dynamic module-loader test covers all supported scalar fixtures, exact output-buffer retry from a 64-byte initial buffer, OIR_MODULE envelope/payload validation and malformed-input rejection.
- [x] **CI run 41365084763:** Windows, Ubuntu and macOS build/test successful; Ubuntu ASan/UBSan and Valgrind successful.
- [x] Add the lowering DLL to the OCC CLI stage graph after Semantic DLL; validate the descriptor, artifact header, job/stage identity and OIR_MODULE payload, then persist `.module.oir` via a same-directory temporary file and rename. **CI run 41366127592:** Windows/Ubuntu/macOS build and test successful; Ubuntu ASan/UBSan and Valgrind successful; Ubuntu CTest 57/57.
- [x] Migrate the new Codegen path to the common stage ABI and verified OIR_MODULE input; keep the temporary host AST materialization bridge until output parity is established.

## P3 — Native NEXSUS linker and OCL — future architecture requirement

- [ ] Define OCL as a first-class NEXSUS Flow tool/language component when the toolchain design reaches the linker phase.
- [ ] Implement a project-owned native linker; the platform C linker may be used only as a temporary development/test bridge and must not be a final runtime/build dependency.
- [ ] Specify the linker input/object format, symbol resolution, relocation model, section/layout rules and target ABI independently of the host C linker.
- [ ] Define a linker security specification before implementation: validate all object/module inputs; enforce bounds and overflow checks; constrain symbol visibility and resolution; validate relocation targets and memory-region permissions; verify module/object identity and integrity; reject malformed or policy-violating inputs; produce deterministic, auditable link results.
- [ ] Add adversarial malformed-object, relocation-boundary, duplicate/ambiguous-symbol, permission-escalation and tampered-input tests.
- [ ] Remove the temporary C-linker bridge only after the native linker passes the full target and security test matrix.

This is a planned end-state requirement, not part of the current Semantic DLL milestone.


## OCC CLI integration of OIR Lowering — 2 Kasım 2026

- [x] OCC resolves the platform-specific `occ_oir_lowering_stage` DLL/SO/dylib beside the executable.
- [x] The host checks the loaded descriptor's stage ID and output artifact kind before invocation.
- [x] The validated `SEMANTIC_AST` artifact is passed with the current job ID and the job-owned diagnostic collector.
- [x] The host validates OIR container kind, OIR_MODULE schema 1.1, producer stage, validity, job ID, unique payload section and the OIR_MODULE payload codec before accepting output.
- [x] The validated artifact is persisted as `<source-basename>.module.oir` using a same-directory temporary file and platform-appropriate replacement.
- [x] CMake makes the lowering shared library a build dependency of OCC and links the OIR_MODULE reader into the host.
- [x] A CLI integration fixture exercises the supported scalar lowering subset and checks the persisted OIR signature and artifact size.
- [x] The legacy AST materialization and `codegen_run` path remain active as a compatibility/parity bridge; the new Codegen DLL is invoked after the OIR Verifier stage.
- [x] **CI run 41366127592:** Windows, Ubuntu and macOS build/test passed; Ubuntu ASan/UBSan and Valgrind passed; Ubuntu CTest **57/57**.

**Current lowering scope:** the first lowering implementation supports a bounded scalar subset (integer/float/bool returns, straight-line arithmetic and initialized local values/assignments). Unsupported AST constructs still fail closed in this stage. The CLI integration fixture is intentionally inside this implemented subset; broader parser/semantic fixtures remain covered by their own tests.

**Next compiler task:** expand the scalar OIR lowerer and verifier fixtures; then compare new and legacy assembly outputs. Keep the legacy AST bridge until parity tests cover the existing supported source set.


## Independent OIR Codegen stage DLL — 2 Kasım 2026

- [x] Add `occ_codegen_stage` DLL/SO/dylib with stable module ID `0x00010005` and `OCC_STAGE_CODEGEN`.
- [x] Consume one validated OIR_MODULE 1.1 artifact; validate producer stage, validity, job identity, unique payload, module structure and the first backend's SSA/use-def subset.
- [x] Emit OIR_ASSEMBLY schema 1.0 with a bounded two-pass NASM text writer; NEED_OUTPUT_BUFFER retry does not publish partial output or diagnostics.
- [x] Initial x86-64 BareMetal backend supports one function, multi-block CFG, i32/i64/f32/f64/bool constants, integer arithmetic, SSE scalar float arithmetic, BRANCH, boolean COND_BRANCH, UNREACHABLE and scalar returns; unsupported opcodes fail closed.
- [x] OCC validates the selected legacy target profile, loads the Codegen stage DLL, validates OIR_ASSEMBLY and persists `.assembly.oir` plus `.stage.s`.
- [x] Preserve the legacy `codegen_run` path and its `.s` output; parity is **not** yet claimed.
- [x] Add direct dynamic-stage tests and end-to-end CLI artifact tests.
- [x] Direct stage tests cover f64 `MULSD/ADDSD` and f32 `CVTSD2SS/MULSS/ADDSS`, including scalar return-bit transfer through RAX.
- [x] **CI run 41367164418:** Windows, Ubuntu and macOS build/test passed; Ubuntu CTest **58/58**; Ubuntu ASan/UBSan and Valgrind passed.
- [x] **CI run 41367815321:** f32/f64 Codegen tests passed; Windows, Ubuntu and macOS build/test passed; Ubuntu CTest **58/58**; Ubuntu ASan/UBSan and Valgrind passed.

**Completed Codegen work:** signed/unsigned integer comparisons, IEEE f32/f64 comparisons with NaN/unordered handling, boolean EQ/NE and multi-block CFG emission are implemented and covered by direct DLL tests.

**Next Codegen gate:** [Codegen Backend Architecture](docs/compiler/codegen/CODEGEN_BACKEND_ARCHITECTURE.md) version 1.0.00 defines the current x86-64 BareMetal subset and the target/backend split. Before widening backend semantics, close the upstream source OIR lowerer's structured loop CFG and SSA merge/phi work as specified in [OIR Structured Control-Flow Lowering](docs/compiler/oir/STRUCTURED_CONTROL_FLOW_LOWERING.md). Then implement a versioned backend capability descriptor, target/backend matching, internal MIR, function parameters/calls/multi-function modules, block-parameter lowering, deterministic register allocation and spill/reload, ABI-specific backends, assembler/object/link integration and legacy parity. Keep the AST bridge until parity is demonstrated.


## Independent OIR Verifier stage — 2 Kasım 2026

- [x] Add `occ_oir_verify_stage` as an independent shared module using `OccStageModuleV1` (module ID `0x00010006`, stage ID `OCC_STAGE_OIR_VERIFY`).
- [x] Validate OIR_MODULE 1.1 envelope, producer stage, validity, job identity and exactly one payload.
- [x] Validate function/block ownership, entry blocks, complete non-overlapping instruction ranges and instruction ownership.
- [x] Validate terminators, same-function CFG edges, opcode shape and implemented scalar type constraints.
- [x] Validate one definition per SSA value, same-block use order and cross-block dominance.
- [x] Preserve unreachable blocks without treating them as reachable dominators; disallow cross-block SSA uses that cannot be proven to dominate.
- [x] Republish the original OIR sections with producer stage `OCC_STAGE_OIR_VERIFY`; no silent repair or mutation.
- [x] Insert the verifier into the OCC host pipeline between OIR Lowering and Codegen; persist the verified module artifact and require verifier-produced input at Codegen.
- [x] Add direct DLL tests for a valid module, same-block use-before-definition rejection, a valid cross-block dominating definition and a diamond-CFG non-dominating SSA rejection; keep assertions active in Release CI.
- [x] Add CFG dominator coverage: predecessor definition accepted only when its block dominates the use block.
- [ ] Extend verifier checks when function signatures, block parameters/phi nodes, memory metadata and source maps enter the OIR schema.
- [x] Add negative fixtures for cross-function CFG edges, mismatched function-entry ownership, missing block terminators and duplicate SSA definitions.
- [x] **CI run 41375777590:** Windows, Ubuntu and macOS build/test passed; Ubuntu CTest **59/59**; ASan/UBSan and Valgrind passed.

- [x] **CI run 41382501057:** Windows, Ubuntu and macOS build/test passed; Ubuntu CTest **59/59**; ASan/UBSan and Valgrind passed.
**Current verifier resource bounds:** 8,192 blocks/module; 1,000,000 function, instruction and value records; OIR string table remains capped at 16 MiB. These are implementation/resource limits, not NEXSUS Flow language limits.

**Next compiler gate:** [OIR Structured Control-Flow Lowering](docs/compiler/oir/STRUCTURED_CONTROL_FLOW_LOWERING.md) v1.0.00. [x] Initial SSA joins for fallthrough if/elsif/else branches: typed block parameters and complete edge arguments; the independent Verifier accepts the generated module. Exact CI run `50937716274` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5). A schema contract bug was corrected: workspace block-parameter type scratch data is not the function-signature parameter type table; block parameter types are derived from their SSA values. Next implement while/for/infinite loop CFG with loop-carried block parameters, edge arguments, break and continue. Locals statically proven unassigned in every branch now retain their original SSA IDs without a join parameter; broader equivalence analysis for independently assigned values remains a join canonicalization follow-up. CI run `50939449737` passed 4/5; macOS remains queued. Foreach remains gated until array/map/range/string iteration has a complete OIR/runtime-check contract. Keep Codegen backend expansion behind this OIR gate.


## Multi-block CFG Codegen — 2 Kasım 2026

- [x] Extend the x86-64 NASM backend from one basic block to multiple blocks in one function.
- [x] Emit deterministic `.Lbb_<id>` labels and an explicit jump to the function entry block.
- [x] Emit `BRANCH`, boolean `COND_BRANCH` and `UNREACHABLE` (`UD2`) terminators.
- [x] Allow scalar `RETURN` terminators in any block; each return emits the shared function epilogue.
- [x] Keep SSA dominance validation in the independent OIR Verifier; Codegen retains backend type/shape checks and requires verifier-produced input.
- [x] Add a three-block conditional CFG fixture and assert both branch labels and the conditional jump sequence.
- [x] **CI run 41376095890:** Windows, Ubuntu and macOS build/test passed; Ubuntu CTest **59/59**; ASan/UBSan and Valgrind passed.

**Next Codegen increment:** after source OIR loop/SSA-merge coverage closes, add target/backend capability matching, calls and multi-function module support, block-parameter lowering and ABI-aware MIR. Integer/float comparisons and multi-block branch emission are already implemented. Preserve legacy Codegen until parity is demonstrated.


## Comparison Codegen — 2 Kasım 2026

- [x] Add signed and unsigned integer CMP_EQ/NE/LT/LE/GT/GE lowering.
- [x] Add f32/f64 comparisons using UCOMISS/UCOMISD.
- [x] Preserve IEEE unordered behavior: NaN is false for ordered relations/equality and true for inequality.
- [x] Add boolean EQ/NE support; ordered boolean comparisons fail closed.
- [x] Feed a signed integer CMP_LT result into a three-block conditional CFG test.
- [x] Feed an f64 CMP_LT result into a three-block conditional CFG test; assert unordered-flag filtering instructions.
- [x] **CI run 41376451054:** Windows, Ubuntu and macOS build/test passed; Ubuntu CTest **59/59**; ASan/UBSan and Valgrind passed.


## OCC optimizer profile policy — 2 Kasım 2026

- [x] Decide that optimization is skipped when no optimization option is supplied; no explicit `--o0` is required.
- [x] Define `--o1` as basic, `--o2` as standard, `--o3` as advanced and `--o4` as aggressive optimization profiles.
- [x] Decide that only one optimization level may be selected per compilation; repeated/conflicting levels are rejected.
- [x] Require independent OIR verification after every optimizer-produced artifact and before Codegen.
- [ ] Implement OCC parsing and validation for `--o1` through `--o4`.
- [ ] Define the exact pass set and ordering for each profile; keep transformations behavior-preserving.
- [ ] Add tests proving the default skips Optimizer, each profile selects the intended passes, conflicting flags fail, and invalid optimized OIR cannot reach Codegen.

## OIR Verifier specification synchronization — 2 Kasım 2026

- [x] Add the dedicated `docs/oir/OIR_VERIFIER_SPEC.md` and link it from OIR_MODULE and compiler pipeline documentation.
- [x] Record that the verifier uses the common `OccStageModuleV1` ABI, not a separate verifier-specific ABI.
- [x] Record current implementation coverage, resource bounds, immutable artifact behavior and deferred schema-dependent checks.
- [x] Correct the pipeline's current-state description: OCC already runs OIR Lowering → OIR Verifier → Codegen; legacy AST Codegen remains only as a parity bridge.
- [ ] Extend verifier validation when function signatures, block parameters, memory/effect metadata and source maps are added to OIR_MODULE.


## OIR Verifier structural pass decomposition — next increment

- [x] Split the former monolithic `validate_module()` into dependency-ordered internal validation passes without changing accepted OIR semantics; `validate_module()` now coordinates the passes and owns their shared workspace.
- [x] Extract the first structural pass as `validate_structure()`: validate primitive type records, block ownership, exact instruction coverage and function-entry ownership before dependent validation.
- [x] Extract `validate_ssa_definitions()` as the second pass; validate value/definition cross-references and build definition lookup tables.
- [x] Extract `validate_instructions()` as the third pass; reuse opcode-shape validation, enforce implemented opcode/type constraints and collect CFG predecessor edges.
- [x] Extract `validate_terminators()` as the fourth pass; require one final terminator per block and reject instructions after it.
- [x] Extract `validate_dominance()` as the fifth pass; compute per-function reachability and iterative dominator sets.
- [x] Extract `validate_ssa_uses()` as the sixth pass; enforce same-block definition order and cross-block dominance for every SSA value use.
- [x] **CI run 41387462122:** Windows, Ubuntu and macOS build/test passed; Ubuntu ASan/UBSan and Valgrind passed after the six-pass decomposition.
- [x] Add stable, specific verifier diagnostic codes for module limits/workspace/payload decode, type records, block/function ownership, instruction coverage, value definitions, opcode shape/type, CFG edges, terminators, dominance and SSA uses.
- [x] Include function/block/instruction/value/type identifiers in diagnostic message context where available; keep the shared OCC ABI unchanged.
- [x] Keep prerequisite failures from triggering unsafe dependent passes; diagnostics now include a hint identifying downstream passes skipped after the failed prerequisite.
- [x] Add code-specific, advisory `Suggested fix:` guidance to the existing diagnostic hint field without changing the common OCC ABI; retain skipped-pass information in the same hint.
- [x] Emit warning 8621 for defined-but-unused SSA values after all validity passes succeed; include the value ID and a removal/dead-computation suggestion.
- [x] Bound individual unused-value warnings to 32 per module and emit note 8622 with the omitted count to prevent diagnostic floods.
- [x] Preserve the existing strict compilation warning gate: Verifier warnings retain warning severity and do not fail the Verifier stage, but may suppress final compilation output publication under the current strict policy.
- [ ] Extend fail-fast reporting to collect multiple independent safe-to-check validation failures without running passes whose prerequisites failed.
- [x] Add regression assertions for exact diagnostic codes and available ID context: SSA use, cross-function CFG edge, function entry ownership, SSA definition, terminator, malformed opcode payload, type record, overlapping instruction coverage and opcode/result type mismatch.
- [x] **CI run 41389527526:** Windows, Ubuntu and macOS build/test passed; Ubuntu ASan/UBSan and Valgrind passed.
- [x] **CI run 41390062454:** expanded diagnostic assertions for type records, overlapping instruction coverage and opcode/result type mismatch passed on Windows, Ubuntu and macOS; Ubuntu ASan/UBSan and Valgrind passed.
- [x] **CI run 41390126322:** clean test-source revision passed Windows, Ubuntu and macOS build/test, Ubuntu ASan/UBSan and Valgrind.
- [x] Add a valid-artifact test with payload and metadata sections; prove every section payload is preserved byte-for-byte and the input buffer is not mutated.
- [x] **CI run 41389854136:** Windows, Ubuntu and macOS build/test passed; Ubuntu ASan/UBSan and Valgrind passed.
- [ ] When Optimizer is integrated, allow only registered OIR-producing stage IDs (Lowering and Optimizer) as verifier input producers; reject arbitrary producer IDs.


## Codebase index and duplicate-prevention workflow — 2 Kasım 2026

- [x] Add `docs/compiler/reports/CODEBASE_INDEX.md` with the complete snapshot list of all 126 C/header files under `omnicore-sdk/src/c/`.
- [x] Add a first-pass verified function catalogue for core compiler, OIR, stage-module, verifier, semantic and target files.
- [x] Record module reuse hints and Verifier-specific existing implementations/tests to prevent duplicate implementations.
- [x] Complete first-pass function-level indexing for all non-test production C implementation files.
- [ ] Add function-level indexing for test source files and public header/API declaration indexing.
- [ ] Update `docs/compiler/reports/CODEBASE_INDEX.md` and its snapshot commit after every source-file/function addition, removal or rename.
- [ ] Before every implementation task, inspect this index and the actual source/callers; prefer extending existing functions over creating duplicates.


## OIR Verifier opcode-shape reuse — 2 Kasım 2026

- [x] Reuse existing `oir_opcode_validate_shape()` from the shared opcode registry instead of duplicating operand count/kind and result-presence checks in the verifier.
- [x] Add a verifier regression fixture with an otherwise-unused third operand on a two-operand ADD instruction; the shared registry shape contract must reject it.
- [x] **CI run 41386670733:** Windows, Ubuntu and macOS build/test passed; Ubuntu ASan/UBSan and Valgrind passed for the opcode-shape regression.


## OIR Verifier — bounded independent type diagnostics

- [x] Extract type-record validation into an independent prerequisite pass before block/function and instruction-dependent validation.
- [x] Aggregate up to 32 independent invalid type records in one verifier invocation, preserving each diagnostic's stable code 8610 and exact type ID.
- [x] Report omitted invalid type-record count with diagnostic code 8623 when the bounded list is exceeded; do not let diagnostic floods consume unbounded memory.
- [x] Skip all dependent structural/SSA/opcode/CFG/terminator/dominance passes when the type table contains invalid records.
- [x] Preserve first-failure code semantics in the stage result while counting each successfully submitted diagnostic.
- [x] Add a regression fixture with two independently invalid type records; assert both IDs are reported and no output artifact is emitted.
- [ ] Extend aggregation to additional validation passes only where their prerequisites and independence can be proven; retain fail-fast behavior elsewhere.


## OIR Verifier — bounded independent SSA definition diagnostics

- [x] Add a prerequisite scan of SSA value records after type-record validation and before structural/SSA-dependent passes.
- [x] Aggregate up to 32 independent malformed SSA value records with stable diagnostic code 8614 and exact value IDs.
- [x] Report any omitted SSA definition errors with diagnostic code 8624 and a bounded count.
- [x] Skip dependent structural, instruction, CFG, terminator, dominance and SSA-use validation when SSA value records are invalid.
- [x] After SSA value records pass, aggregate independent instruction-to-value reverse-link failures (diagnostic 8614) with instruction/value context; cap at 32 and report overflow with 8624.
- [x] Add a regression fixture with two independently malformed SSA value records; assert both IDs are reported and no output artifact is emitted.
- [x] Add an instruction-level reverse-link preflight after the SSA value table succeeds; aggregate independent mismatches and skip dependent passes.
- [ ] Extend aggregation to opcode semantic/type checks only after their per-instruction prerequisites and side effects can be isolated safely.

## OIR Verifier — bounded local opcode type diagnostics

- [x] Extract one shared per-instruction type-contract helper for constant and arithmetic opcodes; both preflight and the main instruction pass use the same implementation.
- [x] Aggregate up to 32 independent constant/arithmetic type-contract failures with diagnostic 8616 and instruction context.
- [x] Report omitted local type-contract failures with diagnostic 8625; skip dependent structural/opcode/CFG/terminator/dominance/use passes when the preflight fails.
- [x] Add a regression fixture containing two independently invalid instruction type contracts while keeping the type and SSA tables valid.
- [x] Extend the shared local type-contract helper and bounded preflight to NEG, CMP_EQ/NE/LT/LE/GT/GE and CAST; main instruction validation reuses the same rules.
- [x] Add focused NEG/CMP/CAST malformed-contract regression fixtures and assert stable 8616 instruction context.
- [ ] Extend safe aggregation to LOAD/STORE and CALL only after memory/pointer and function-signature prerequisites are explicitly modeled.


## AST / OIR pre-Codegen completion — aggregate syntax
- [x] Add append-only `AST_ARRAY_LITERAL` frontend node kind and lifecycle/codec integration.
- [x] Parse empty, nested and comma-separated array literals; preserve element order.
- [x] Append OIR AST node ID 97 and register field schema, frontend index, writer and reader.
- [x] Add parser binary-codec and OIR reader ordered-element round-trip regressions.
- [x] Add baseline semantic checks: homogeneous literal elements accepted; mixed immediate element types rejected.
- [ ] Preserve exact nested element type and array dimensions in semantic result instead of generic `array`.
- [ ] Add structured array type syntax for dynamic `T[]`, fixed `T[n]` and multidimensional `T[m][n]` declarations and parameters.
- [ ] Define map key/value type and ownership semantics; implement indexing and relocation/move effects consistently.
- [ ] Validate `Vec2`, `Vec3`, `Vec4` dimensionality and SIMD operation rules in semantic analysis.

## AST / OIR pre-Codegen completion — select/scan implementation gate

- [x] Append six dedicated AST node kinds for select, scan, arms, binding patterns and constructor patterns without changing existing AST enum IDs.
- [x] Extend all five AST lifecycle/codec switches: allocation size, printer, destructor, binary serializer and binary deserializer.
- [x] Extend the stable OIR AST registry from 80 to 86 node kinds; append OIR IDs 81–86 and preserve IDs 1–80 exactly.
- [x] Extend OIR frontend child-field index, writer and reader with matching ordered child references and explicit scalar/string fields.
- [x] Implement contextual statement parsing for `select(...)` and `scan(...)`, including literal, binding and constructor patterns, default uniqueness and body parsing.
- [x] Add parser and AST binary round-trip tests, malformed duplicate-default/empty-constructor tests, and OIR AST payload round-trip coverage.
- [x] Update the published OIR AST registry/schema and registry boundary/field-schema fixtures.
- [x] **CI run 41451812569:** Windows, Ubuntu and macOS build/test passed; Ubuntu ASan/UBSan and Valgrind passed.


## 2026-11-05 — Parser range/precedence closeout + pause

- [x] **CI passed:** comparison RHS precedence correction (`4ea2e00589da`) verified by run `42055978416` on Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; Ubuntu and Valgrind each report 60/60 tests.
- [x] Parser precedence/range fixtures: left-associative operator AST shapes, inclusive `1..10`, reject chained `1..2..3` and nested range composition.
- [ ] Semantic/runtime later: implement inclusive range iteration/pattern semantics (10 must be included in `1..10`).
- [ ] Resume AST inventory: token→AST→codec round-trip coverage, source-span audit, callback/function-pointer type AST/grammar.
- [ ] Open language decision: numeric `<<`/`>>` vs Nexus Flow operand syntax; wait for grammar discriminator, do not heuristic parse. Map generic key/value constraints also remain undecided.

**Pause checkpoint:** branch `refactor/c-core-roadmap`; `main` untouched. Planned 1–2 day break after CI settles. Codegen remains gated behind AST → Parser/Lexer → Semantic → OIR → Verifier completion.


## 2026-11-07 — Resume checkpoint

- [x] Close Parser comparison-precedence regression after all five CI jobs passed (`42055978416`, `4ea2e00589da`; 60/60 on Ubuntu and Valgrind).
- [ ] Complete intrinsic family audit: enumerate every intrinsic keyword, parser entry/branch, resulting AST node, special payload/child structure, source span, codec path, and positive/negative fixture. Expand `test_intrinsic_ast_family()` beyond its nine representative cases; preserve the separate `echo`/`listen` fixture and cover special forms such as `cast`, `panic`, `reg.member`, named arguments, and hardware/system intrinsics.
- [ ] Continue full source-span policy and endpoint matrix for each parser production.
- [ ] Close contextual codec negative fixtures (`AST_NAMED_ARG` and any remaining owner/position constraints).
- [ ] Keep callback/function-pointer and pointer/reference type grammar as an architecture gate until canonical syntax is settled.
- [ ] Keep `<<`/`>>` numeric shift vs Flow grammar discriminator open; do not introduce heuristic parsing.

Resume on `refactor/c-core-roadmap`; `main` remains untouched. AST/parser closure remains the immediate priority; Semantic → OIR → Verifier follow after AST gate, and Codegen remains last.


## 2026-11-07 — Intrinsic AST audit checkpoint

- [x] Expand generic intrinsic token → AST mapping coverage from 9 to 32 cases.
- [x] For all 32 cases, verify expected AST tag, source-location presence, graph validity, AST binary round-trip and decoded graph validity.
- [x] Preserve separate tests for `echo` / `listen` and special payload tests for `cast` / `panic`.
- [x] Document current mapping in `docs/AST_PARSER_PRODUCTION_MATRIX.md`.
- [x] CI run `42401080171` / commit `237597ca5a64`: Windows, Ubuntu, macOS, ASan/UBSan and Valgrind all passed; Ubuntu and Valgrind each report 60/60.
- [ ] Continue intrinsic signature grammar and invalid-argument-form tests; AST Parser acceptance alone does not prove Semantic signature correctness.
- [ ] Source-span audit: specify and test exact start/end offsets for all source-bearing productions (current intrinsic tests assert location presence, not exact endpoints).
- [ ] Continue contextual codec negative cases, especially named argument ownership/order/duplicate constraints.


## 2026-11-07 — Source-span fixes

- [x] Add full source span to packed `!struct` declarations.
- [x] Add full source span to `!(listen)` handlers; align AST line/column to the opening `!`.
- [x] Assert exact byte offsets and start location in Parser tests.
- [x] CI run `42401418322` / commit `ac13f7056143`: all five jobs passed; Ubuntu and Valgrind each report 60/60 tests.
- [ ] Continue production-by-production source-span audit, including child-composed spans and nested/synthesized nodes; only fix confirmed gaps.


## 2026-11-07 — Source-span audit continuation

- [x] Assert `AST_USE` item spans for aliased and unaliased imports (module identifier through optional alias).
- [x] Assert full `AST_DEFER` statement span.
- [x] CI run `42401799340` / commit `41372b18b594`: all five jobs passed; Ubuntu and Valgrind each report 60/60.
- [ ] Continue source-span policy audit for synthesized expression-bodied function nodes and remaining statement/operator productions.


## 2026-11-07 — Parser/spec reconciliation

- [ ] Review the undocumented named-function form `f:name(params) > expression` accepted by `parse_func_decl()`; decide whether it is a legacy compatibility form or should be rejected. Do not change grammar until existing examples and compatibility are checked.
- [ ] Decide source-span policy for its synthetic `AST_BLOCK` / `AST_RETURN` nodes (no source location vs expression-derived span) and add a focused fixture after the policy is established.


- [x] Tasarım kararı: UTF-16/UTF-32 zorunlu OCC core özelliği değil; ileride opsiyonel String modülü veya interoperability kütüphanesine bırakıldı. `str` daima UTF-8.


## OIR Verifier — schema 1.4 runtime-check enforcement

- [x] Accept OIR_MODULE schema 1.4 in the independent Verifier.
- [x] Validate CHECK/TRAP descriptors and bind each required obligation to its exact CHECK, COND_BRANCH, protected operand and terminal TRAP.
- [x] Reject unsupported registry revisions/IDs, missing obligations, detached guards, reversed branch polarity and mismatched fault payloads.
- [ ] Run cross-platform, ASan/UBSan and Valgrind CI for this Verifier pass.

- [x] Tighten runtime-check proof: require unique failure-block predecessor and exact check-kind-to-fault registry linkage.
- [x] String byte-index CHECK remains intentionally fail-closed until OIR has a length-bearing UTF-8 string representation.


## Optimizer design gate

- [x] Create the levelled `--o1` through `--o4` algorithm inventory with prerequisites, ordering, semantic constraints, risks and tests.
- [x] Reconcile optimizer draft documents against the accepted OIR model and separate implemented behavior from future candidates.
- [x] Keep the common stage ABI and profile-to-pass ordering explicit; O1 is registered as pass IDs 1→2→3→4→5.
- [x] Require independent OIR Verifier acceptance after every changed pass output in the host pipeline.

## O2 — Pass 6 closed; Pass 7 initial copy propagation implemented

- [x] Freeze the conservative same-block CSE contract; Pass 6 remains same-block only. Cross-block CSE requires a separate equivalence/use-dominance implementation and tests even though the shared CFG/dominator API is now available.
- [x] Implement unsigned same-block `BIT_AND`, `BIT_OR`, and `BIT_XOR` CSE as pass ID 6; preserve IDs and redirect VALUE uses only.
- [x] Add direct C API and Optimizer DLL dispatch tests, including immutability and idempotence.
- [x] Add independent OIR Verifier acceptance fixture.
- [x] Close Windows, Ubuntu, macOS, ASan/UBSan and Valgrind CI on the exact code commit; run `50492878964`, 5/5 successful.
- [x] Define Pass 7 copy-propagation gate in [O2_COPY_PROPAGATION_DESIGN.md](docs/compiler/optimizer/O2_COPY_PROPAGATION_DESIGN.md): only trivial block-parameter aliases with identical incoming SSA values; identity CAST is not treated as COPY.
- [x] Implement shared C11 CFG reachability/dominator API in `oir_cfg_analysis.h/.c`; add bounded OIR-module CFG extraction, immutable result ownership, one-based query APIs and fail-closed dimension/edge checks.
- [x] Refactor the independent Verifier to consume the shared analysis object directly for SSA and runtime-check dominance queries; remove its duplicate dominator algorithm and avoid copying a second dominator matrix.
- [x] Close the shared CFG analysis API and Verifier integration on Windows, Ubuntu, macOS, ASan/UBSan and Valgrind; CI run `50495927386` passed 5/5.
- [x] Implement initial O2 Pass 7 block-parameter copy propagation: identical incoming SSA value, exact type identity, shared CFG dominance and per-instruction-use dominance; rewrite instruction VALUE operands only, preserving edge arguments and all IDs.
- [x] Add direct positive/mismatch, input-immutability and idempotence tests, Optimizer DLL dispatch coverage and independent Verifier acceptance.
- [x] Close Pass 7 exact-commit CI; run `50496777834` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- [x] Complete O2 Passes 6–9 and host's cumulative Pass 1–9 per-pass Verifier chain before enabling `--o2`; exact CI run `50515013428` passed 5/5.


## 2026-12-19 — O2 Pass 8 SCCP design gate

- [x] Freeze the initial SCCP lattice contract: UNDEFINED / exact typed CONSTANT / OVERDEFINED; constants merge only with exact type identity and equal payload.
- [x] Define executable CFG edges by source terminator plus successor index, including same-destination distinct successor slots.
- [x] Define conditional branch behavior, unresolved-condition fail-safe promotion, and deterministic fixed-point processing.
- [x] Define block-parameter merge using only complete edge arguments from executable incoming edges; preserve loop/backedge monotonicity.
- [x] Define initial scalar allow-list boundaries and reject signed/float/CHAR/RUNE/pointer/unknown or MAY_TRAP semantics unless explicitly proven.
- [x] Require no-change for runtime-check obligations/payload, memory access records and unsupported sidecars; preserve independent Verifier as the acceptance gate.
- [x] Add normative design gate: [O2 SCCP Design](docs/compiler/optimizer/O2_SCCP_DESIGN.md), version 1.0.00.
- [x] Update [Optimizer Pass Inventory](docs/compiler/optimizer/OPTIMIZER_PASS_INVENTORY.md) to reflect Pass 7 closure and Pass 8 design status.
- [x] Implement the typed SCCP lattice primitive in C11: canonical UNDEFINED/OVERDEFINED states, exact type-ID + payload constant equality, monotone merge, malformed-state rejection and output immutability tests.
- [x] Implement validated CFG edge extraction using the shared CFG analysis API; preserve `(terminator_instruction_id, successor_index)` identity and test parallel successor slots to the same destination plus idempotent executable marking.
- [x] Implement deterministic executable-edge/value worklists, final unresolved-value promotion, and executable-edge-only block-parameter merges; diamond, loop/backedge, malformed-argument and fail-closed tests passed.
- [x] Register Pass 8 in the Optimizer stage DLL at O2 only; Pass 8 is closed and its changed output is independently verified. Host `--o2` is enabled after cumulative Pass 1–9 orchestration closed.
- [x] Close exact-code-commit Windows, Ubuntu, macOS, ASan/UBSan and Valgrind CI for SCCP lattice/edge increment; run `50503801660` passed all five jobs.


## 2026-12-19 — O2 Pass 8 implementation increment

- [x] Add `oir_optimizer_sccp.h/.c` with a typed three-state lattice and fail-closed least-upper-bound merge.
- [x] Add exact-type constant merge semantics; differing payloads or type IDs become OVERDEFINED.
- [x] Add validated edge extraction through shared CFG analysis. Edge keys preserve terminator instruction ID and successor index; parallel edges to the same block remain distinct.
- [x] Add idempotent executable-edge marking and direct tests for parallel successor slots.
- [x] Add `oir_optimizer_sccp_typed_lattice` to CTest.
- [x] Exact-commit CI run `50503801660`; all five jobs passed (`50503801660`).
- [x] Pass 8 SCCP conservative scalar subset, stage registration and independent Verifier integration are closed; see the Pass 9 gate below.


## 2026-12-19 — O2 Pass 9 branch simplification design gate

- [x] Freeze Pass 9 scope: consume Pass 8 SCCP facts and rewrite only proven constant boolean COND_BRANCH instructions to BRANCH.
- [x] Specify successor-slot normalization and exact edge-argument reconstruction, including false successor index 1 becoming branch successor index 0.
- [x] Preserve instruction/value/block IDs, runtime-check obligations, source/conversion maps and external sidecars.
- [x] Define no-change and fail-closed behavior for OVERDEFINED/UNDEFINED conditions, malformed edge arguments and runtime-check-associated branches.
- [x] Implement the C11 branch rewrite API: exact boolean lattice/type checks, selected target rewrite and edge-argument successor normalization/filtering; Pass 9 remains branch-only.
- [x] Register Pass ID 9 in the O2-gated Optimizer DLL; reject requests below O2.
- [x] Add Pass 9 stage integration fixture: Optimizer output is sent through the independent Verifier DLL; metadata, selected edge arguments and an unrelated backedge are checked.
- [x] Exact CI run `50513945504` passed Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5), including direct true/false, parallel-edge, malformed-edge, OVERDEFINED/UNDEFINED and idempotence tests.
- [x] Cover runtime-check-obligation branch skip and preservation; final direct/integration suite passed exact CI run `50514375049` on Windows, Ubuntu, macOS, ASan/UBSan and Valgrind (5/5).
- [x] Close Pass 9 for the documented conservative boolean-branch subset.
- [x] Enable host `--o2` only after cumulative Pass 1–9 orchestration and independent Verifier after every pass passed exact CI run `50515013428` (5/5). `--o3` is enabled; `--o4` remains unavailable.

Normative design: [O2 Pass 9 Branch Simplification](docs/compiler/optimizer/O2_PASS9_BRANCH_SIMPLIFICATION_DESIGN.md), version 1.0.00.


## 2026-12-22 — O3 shared OIR rewrite construction

- [x] Extend `OirModuleOwnedInput` with append-only VALUE, OPERAND, INSTRUCTION, BLOCK_PARAMETER and EDGE_ARGUMENT helpers.
- [x] Keep the public `OirModuleInput` pointers/counts synchronized after every successful append; failed appends leave the snapshot unchanged.
- [x] Enforce dense one-based value/instruction IDs, bounded table growth, reference bounds and schema 1.5+ requirements for block parameters/edge arguments.
- [x] Extend `test_oir_module_owned` for append synchronization, duplicate/non-dense value rejection and legacy schema CFG-table rejection. Test is authored, not run.
- [ ] Implement Pass 11's complete SSA/CFG recurrence rewrite, instruction-ID remapping and supported provenance reconstruction.
- [ ] Implement Pass 12's bounded loop cloning, one-to-many SSA/provenance remapping and transactional rewrite.
- [ ] Register both passes in the Optimizer DLL and cumulative host pipeline only after independent Verifier integration.



## 2026-12-22 — O3 Pass 11/12 C transformations and stage integration

- [x] Implement Pass 11 C transformation for one eligible canonical loop: preheader initial-product/delta constants, header product parameter, latch recurrence ADD, candidate-use/edge-argument rewrite.
- [x] Rebuild Pass 11 block instruction ranges and dense instruction IDs; remap value definitions and edge terminator references; serialize/reopen transactionally.
- [x] Integrate Pass 11 into the O3-gated Optimizer DLL; remap SOURCE_MAP/CONVERSION_MAP and add three synthetic SOURCE_MAP entities.
- [x] Add direct Pass 11 transformation fixture and stage/provenance fixture.
- [x] Implement Pass 12 C transformation for one canonical single-block post-tested loop; bound to 8 iterations, 256 added instructions and 64 KiB OIR payload growth.
- [x] Add per-iteration SSA clone mapping, final-iteration induction rewrite, conditional-to-unconditional exit branch rewrite, and self-edge removal.
- [x] Integrate Pass 12 into the O3-gated Optimizer DLL; clone SOURCE_MAP provenance and remap CONVERSION_MAP instruction IDs.
- [x] Add direct Pass 12 boundary/clone/CFG fixture and stage/provenance fixture.
- [x] Update Pass 11/12 normative design docs, optimizer inventory and task record.
- [ ] Run the consolidated C build/tests and independent Verifier checks on the exact commit; intentionally deferred by user request.
- [x] Integrate cumulative host Pass 1→12 ordering with independent Verifier after every pass; expose it as public `--o3` profile. Consolidated test/CI validation remains pending.

## 2026-12-23 — O4 Pass 13 resource-eligibility implementation

- [x] Audit the old schema 2.1 single-`functional_unit_id` model and define schema 2.2 as its direct pre-release replacement; no compatibility parser or translation path is retained.
- [x] Define shared physical-resource capacities, opcode latency/II, alternative resource sets, atomic multi-resource groups, evidence matching and deterministic canonical ordering: [O4 Resource Eligibility Model](docs/compiler/optimizer/O4_RESOURCE_ELIGIBILITY_MODEL.md).
- [x] Replace Target Profile C data types with execution resources and bounded opcode alternatives; remove old functional-unit fields and limits.
- [x] Convert host parser to schema 2.2 `[resources]`, `[scheduling]` and per-fact `[scheduling_evidence]` records; reject schema 2.1 CPU profiles.
- [x] Convert host structural validation to resource references, alternative/group bounds, evidence cardinality and evidence provenance checks.
- [x] Keep the resolved artifact as exact bounded descriptor bytes plus family/CPU composition hash; require CPU schema 2.2 at the host O4 gate. No host C struct is serialized.
- [x] Update the Optimizer DLL's resolved-profile reparse gate to schema 2.2 and remove the schema 2.1 admission condition.
- [x] Replace Pass 13 single-unit lane reservation with deterministic alternative selection and atomic reservation of all resources in a selected group; shared capacity is tracked globally by resource. Current Pass 13 eligibility is restricted to eight single-instruction i64 integer arithmetic/bitwise operations with SSA register operands; comparisons, float and narrower-width operations fail closed.
- [x] Migrate Target Profile parser, Optimizer DLL and scheduler fixtures to schema 2.2; include schema 2.1 rejection and parser coverage for multi-resource groups. Fixtures are registered, not run.
- [x] Add a direct scheduler fixture exercising a two-resource alternative, deterministic fallback to a fully feasible alternate resource, and shared-resource contention. Registered but not run.
- [x] Complete static cross-layer source review of headers, host parser/validator, handoff, exact-byte artifact, Optimizer DLL gate, Pass 13, fixtures and docs. No build/test/CI was run and no runtime success is claimed.
- [x] Define the canonical OIR i64-opcode to target machine-lowering contract and explicitly exclude multi-instruction comparison/boolean materialization from schema 2.2 Pass 13: [O4_OIR_MACHINE_LOWERING_CONTRACT.md](docs/compiler/optimizer/O4_OIR_MACHINE_LOWERING_CONTRACT.md).
- [x] Narrow Pass 13 and the synthetic CPU profile to eight single-instruction i64 operations; add a comparison no-change scheduler fixture (registered, not run). Static cross-layer review complete; build/test/CI still held.
- [x] Source-review Kaby Lake proxy measurements for exact `ADD_01 (R64,R64)` and `IMUL (R64,R64)` forms; record latency, uops, ports and throughput discrepancy in `O4_I5_7300HQ_PROFILE_EVIDENCE.md`.
- [x] Review Intel Optimization Reference Manual front-end delivery figures and record why the 5/6 µops-per-cycle decode/DSB rates are not backend `issue_width` or execution-resource capacities; no unsupported numeric value is imported.
- [x] Source-review exact forms for SUB, NEG, AND, OR, XOR and NOT and their per-opcode port eligibility; complete independent schema 2.2 evidence review with explicit Skylake-family proxy provenance.
- [x] Add the C schema 2.2 CPU profile text builder (`occ_o4_profile_builder`) to transform an existing schema 2.0 CPU identity descriptor plus caller-supplied resource/opcode/evidence records into an atomic schema 2.2 descriptor. The emitter intentionally does not run the canonical parser/validator; final validation remains deferred. Design: [O4_CPU_PROFILE_BUILDER.md](docs/compiler/optimizer/O4_CPU_PROFILE_BUILDER.md).
- [x] Add a concrete Intel Core i5-7300HQ schema 2.2 candidate profile with explicit i7-7700 and Skylake-family proxy evidence; no direct i5 measurement is claimed. O4 remains fail-closed for release use until tests pass.
- [ ] After O4 code closure and static review, synchronize `refactor/c-core-roadmap` with `main`; keep tests/build/CI suspended until the consolidated validation window.



## 2026-12-23 — Native target and independent optimization selection

- [x] Record the CLI contract: `--native` selects the running host OS/architecture target and is independent of optimization level.
- [x] Record the native no-optimizer Verifier path: `occ --native --stop-after-verify program.nxf` skips the Optimizer and stops before the currently unsupported native OS Codegen backend.
- [x] Record that `--native` does not imply `--o4`; O4 remains an explicit optimization request.
- [x] Implement runtime CPU detection and identity lookup in native O4; fail closed unless the identity mapping is marked with an evidence-complete scheduling profile.
- [x] Register evidence-complete schema 2.2 candidate profiles for both exact SKUs and brand-bound identity mappings. [ ] Enable native O4 scheduling only after the consolidated validation gate passes.
- [x] Register CLI regression fixtures for native/cross-target mutual exclusion, cross-target O4 without --cpu, and unknown CPU profile rejection; existing tests cover native without optimization and native O4 fail-closed behavior. [ ] Native O1/O2/O3 matrix and all runtime execution remain deferred to the consolidated validation window.


## 2026-12-23 — Runtime CPU detection foundation

- [x] Add platform-neutral C API for calling-core CPU identity and ISA features.
- [x] Add x86 CPUID identity/cache/feature detection, including OSXSAVE/XCR0 gating for AVX-family features.
- [x] Add initial AArch64 baseline and Linux HWCAP feature detection.
- [x] Add Intel Kaby Lake family/model lookup plus exact i7-7700/i5-7300HQ brand-bound identity mapping; unknown SKUs fall back to generic Kaby Lake with O4 disabled.
- [x] Register the CPU detection library and identity-database CTest fixture (not executed).
- [x] Register a native no-optimizer Verifier-path CLI fixture (not executed).
- [x] Wire runtime detection and identity lookup into native O4 when `--cpu` is omitted; fail closed unless the database entry is marked as having an evidence-complete scheduling profile.
- [x] Register exact i7-7700/i5-7300HQ schema 2.2 profile IDs using CPUID family/model plus boundary-checked brand tokens; leave scheduling_profile_available=0 until consolidated validation passes. [ ] Enable native O4 only after the runtime profile test gate passes.
- [ ] Add detailed ARM64 identity, non-Linux ARM feature providers and heterogeneous-core topology.
- [ ] Expand CPU identity mappings with source-backed vendor/family/model evidence.

- [ ] Implement native Windows/Linux/macOS Codegen backends; until then, `--native --stop-after-verify` validates the no-optimizer frontend/Verifier path, while full native output is not supported by the current BareMetal64-only backend.


## 2026-12-23 — O4 Kaby Lake resource-capacity evidence refinement

- [x] Review the uops.info methodology and supported-microarchitecture list: Kaby Lake measurements are from Core i7-7700, and each Intel Core execution port accepts at most one µop per cycle. Record capacity=1 for each individual modeled physical port; do not duplicate capacity per opcode.
- [x] Separate physical-port capacity from global schema 2.2 issue width in the shared evidence ledger and both CPU evidence documents.
- [x] Review the Intel-authored Skylake microarchitecture paper: four µops/cycle are allocated into the scheduler/ROB, while scheduler dispatch is a distinct pipeline stage. Record the allocation figure as context only; do not infer Kaby Lake issue_width from it.
- [x] Review exact machine forms and per-opcode port eligibility for SUB, NEG, AND, OR, XOR and NOT using explicit Skylake-family proxy provenance.
- [x] Set Pass13 issue_width=4 from the four integer execution units in the Skylake/Kaby Lake client design; distinguish this from the eight physical ports and the front-end decode width.
- [x] Complete exact-form and port-eligibility evidence for SUB, NEG, AND, OR, XOR and NOT with explicit proxy provenance; candidate descriptors are populated. [ ] Independent schema 2.2 runtime validation remains pending.
- [ ] Consolidated build/tests/CI remain deferred; no tests were run in this increment.


## 2026-12-23 — O4 zero-idiom correctness gate

- [x] Identify Intel Core zeroing idioms for same-register SUB and XOR; these bypass ordinary execution ports and cannot use the generic ALU latency/II cost.
- [x] Make Pass 13 reject a whole block containing SUB x,x or BIT_XOR x,x until a dedicated zero-idiom cost class exists.
- [x] Add registered negative scheduler fixtures for both same-SSA zero idioms; tests remain unrun.
- [x] Complete all eight opcode evidence records and populate both schema 2.2 candidate profiles. [ ] Independent schema 2.2 runtime validation remains pending.


## 2026-12-23 — O4 eight-opcode evidence and candidate profiles

- [x] Source-review SUB64rr, NEG64r, AND64rr, OR64rr, XOR64rr and NOT64r against Agner's instruction tables and LLVM's Skylake Client WriteALU model; record Kaby Lake applicability as an explicit microarchitecture proxy, not a direct i7-7700 measurement.
- [x] Separate Pass13 issue_width=4 from the eight physical execution ports and LLVM/front-end decode width=6.
- [x] Exclude same-SSA SUB and BIT_XOR zero idioms from ordinary ALU scheduling; add unrun negative fixtures.
- [x] Populate i7-7700 and i5-7300HQ schema 2.2 candidate profiles with four shared ALU resources, eight opcode costs and 29 provenance records each.
- [x] Add a registered C parser/validator test for both candidate profiles and a builder-to-parser schema 2.2 round-trip test; they check resource alternatives, costs, issue width, evidence count and invalid evidence-count rejection (not executed).
- [ ] Run consolidated parser/validator/scheduler/CLI/Optimizer-DLL/independent-Verifier tests; build and CI remain deferred.
