# OCC — Geliştirme Yol Haritası

**Proje:** OMNI CORE Compiler (OCC) / NEXUS Flow  
**Uygulama dili:** C11 (C-only)  
**Aktif geliştirme dalı:** `refactor/c-core-roadmap`  
**Yayın dalı:** `main` — bu çalışma sırasında değiştirilmez.  
**Belge türü:** Güncel, kanıta dayalı geliştirme planı  
**Son güncelleme:** 19 Aralık 2026

> Temel kural: Bir özelliğin syntax referansında, AST'de veya kaynak kodda bulunması tek başına tamamlandığı anlamına gelmez. Tamamlanma için modül sorumluluğu, pozitif/negatif testler, platform CI ve ilgili belge uyumu gerekir.

## 1. Hedef mimari ve sıra

OCC, NEXUS Flow kaynak kodunu hedef mimariden bağımsız bir ara temsile ve daha sonra hedef makine koduna dönüştüren modüler C derleyicisidir.

```text
NEXUS Flow
    |
Lexer / Parser
    |
AST
    |
Semantic
    |
OIR Lowering
    |
Independent OIR Verifier
    |
[Optional OIR Optimizer -> Independent OIR Verifier]
    |
Codegen backend
    |
Assembler / Linker / Artifact
```

Zorunlu geliştirme sırası:

1. AST ve syntax sözleşmesi
2. Semantic analiz ve dilin veri/ownership kuralları
3. OIR öncesi dil ve veri modeli kapanış kapısı
4. OIR formatı, lowering ve bağımsız Verifier
5. Modüller arası entegrasyon ve uçtan uca doğrulama
6. Optimizer tasarımı ve entegrasyonu
7. Codegen backend'leri

AST ve Semantic temel altyapısı ile runtime-check üretim/aktarımı tamamlanmıştır. OIR 1.4 runtime-check proof'u CI ile doğrulanmıştır. OIR 1.5 canonical block-parameter/edge-argument modeli CI run `49933804777` ile 5/5 başarılıdır. OIR 1.6 memory/effect codec ve bağımsız Verifier; recursive CALL effect propagation ve malformed-input testleriyle CI run `50045286247` üzerinde Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılıdır. Memory lowering ve memory-sensitive optimization, Semantic ownership/lifetime provenance tamamlanana kadar kapalıdır.

## 2. Güncel durum özeti

| Alan | Durum | Gerçek kapsam / sınır |
|---|---|---|
| C build ve CI | Doğrulanmış temel | Windows, Ubuntu, macOS; Ubuntu ASan/UBSan ve Valgrind işleri mevcut. Son CI sonucu commit'e göre değerlendirilir. |
| Lexer / Parser / AST | Temel altyapı tamamlandı | AST lifecycle/codec, geniş node envanteri, source span ve syntax regresyonları mevcut. Normatif syntax ile uygulama sınırları ayrı tutulur. |
| Semantic | Temel analiz tamamlandı; kapanış işleri var | Scope, type, control-flow, ownership/borrow ve aggregate davranışlarının tümü aynı olgunlukta değildir. Bölüm 3'teki ön koşullar kapanmalıdır. |
| OIR codec | Şema 1.1–1.6 doğrulandı; 1.7 scalar identity eklendi, CI pending | 1.7, mevcut 12-byte type record flags alanında binary/decimal float family ve CHAR/RUNE identity kodluyor; i128/u128/f128/d32/d64/d128 map ekli. 1.6 payload layout ve davranışı değişmedi. 1.7 codec testleri CI bekliyor. |
| OIR Verifier | Desteklenen OIR 1.2–1.7 kapsamı CI ile doğrulandı | CFG, SSA, dominance, opcode/type, CALL, runtime-check proof, block-parameter/edge-argument SSA, memory/effect ve Semantic↔OIR SOURCE_MAP/CONVERSION_MAP çapraz doğrulamaları. Scalar runtime guard ve sabit char/rune cast/arithmetic proof testleri eklendi. CI run `50364503677`: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. `STRING_BYTE_INDEX_BOUNDS` alt kümesi hâlâ fail-closed; host runtime fault dispatch ayrı iştir. |
| OIR lowering | Kısıtlı alt küme; SOURCE_MAP ve CONVERSION_MAP üretimi CI'da doğrulanma aşamasında | Tek fonksiyon/parametresiz scalar ve belirli CFG kapsamı. Lowerer her üretilen talimata AST origin bağlayıp SOURCE_MAP sidecar'ını yazar; desteklenen Semantic scalar conversions için Semantic type→OIR type map'i kurar ve her kararı CAST/SSA bağlantılı CONVERSION_MAP kaydına dönüştürür. Fonksiyon effect summary, üretilen opcode descriptor flag'lerinden türetilir; MAY_TRAP etkileri eksik bırakılmaz. Unsupported scalar families, char/rune runtime-check yolları ve runtime-check içeren conversion tabloları fail-closed kalır. Parametreli fonksiyon, genel çağrı lowering'i, aggregate ve genel loop lowering'i tamamlanmış değildir. Normatif gate [OIR Structured Control-Flow Lowering](docs/compiler/oir/STRUCTURED_CONTROL_FLOW_LOWERING.md) v1.0.00. Multi-statement if/els ve fallthrough SSA join başlangıç alt kümesi implement edildi; typed block parameter/edge argument üretimi ve bağımsız Verifier exact CI `50937716274` ile 5/5. Her dalda atama almadığı kanıtlanan yerel değişkenler için parametre elenmesi eklendi; farklı dallarda bağımsız üretilen fakat eşdeğer SSA değerlerini birleştirme canonicalization işi olarak açık; sıradaki ana iş while/for/infinite loop CFG, loop-carried değerler, break/continue. Foreach ayrı OIR/runtime-check sözleşmesi bekler. |
| Codegen | İlk x86-64 BareMetal NASM backend'i mevcut; genel backend mimarisi sırada | [Codegen Backend Architecture](docs/compiler/codegen/CODEGEN_BACKEND_ARCHITECTURE.md) v1.0.00. Tek fonksiyon ve scalar CFG alt kümesi mevcut; çağrı/çoklu fonksiyon, block parameter, ABI varyantları, register allocation ve object/link entegrasyonu bekliyor. Backend kapsamı genişletilmeden önce OIR structured-loop/SSA-merge lowering kapatılacak. |
| Optimizer | O1 tamamlandı; O2 Pass 1–9 ve host verifier zinciri tamamlandı; `--o2` etkin | [Pass inventory](docs/compiler/optimizer/OPTIMIZER_PASS_INVENTORY.md), [SCCP design](docs/compiler/optimizer/O2_SCCP_DESIGN.md) ve ayrı stage DLL mevcut. O1 sırası 1 folding → 2 identities → 3 SSA forwarding → 4 CFG cleanup → 5 DCE; her pass sonrası bağımsız Verifier. Pass 6 same-block unsigned bitwise CSE CI `50492878964` ile 5/5; ortak CFG/dominator C API'si ve Verifier entegrasyonu CI `50495927386` ile 5/5; Pass 7 block-parameter copy propagation CI `50496777834` ile 5/5 doğrulandı. Pass 8'de typed lattice, successor-indexed edge extraction/marking, bounded deterministic FIFO block/value worklists ve executable-edge-only block-parameter merge helper eklendi. Doğrudan testler CI run `50506219030` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. SCCP için deterministic FIFO worklists, executable-edge-only block-parameter merge ve ilk scalar transfer evaluator eklendi (CONST_BOOL/unsigned CONST_INT, unsigned bitwise ve unsigned comparison allow-list); CI run `50506219030`, `50506779610` ve `50507387273` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind üzerinde 5/5 başarılı. SCCP fixed-point driver eklendi; sabit branch seçimi, diamond parametre birleşimi ve loop/backedge yeniden değerlendirmesi CI run `50508504209` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 doğrulandı. SCCP sabit sonuç rewrite API'si eklendi; proven bitwise/comparison instruction'ları typed CONST üreticilerine dönüştürülürken ID'ler ve CFG side tabloları korunuyor. Rewrite testi CI run `50508923259` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı. Pass ID 8 optimizer DLL'ye O2 gate ile kaydedildi; SCCP çıktısı ayrı Verifier DLL tarafından kabul edildi. `sccp_output_accepted_by_independent_verifier` CI run `50509750210` içinde 5/5 başarılı. Dış METADATA sidecar'ının Optimizer ve Verifier tarafından aynen korunması CI run `50510206536` ile 5/5 doğrulandı. Pass 8 conservative scalar allow-list için kapatıldı; sidecar/runtime-check/memory table, signed/MAY_TRAP, deterministic/equal-diamond, false branch, idempotence ve unsigned width/comparison testleri CI run `50511036136`–`50512353507` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 geçti. Sıradaki Pass 9 redundant comparison/branch simplification; normatif tasarım [O2 Pass 9 Design](docs/compiler/optimizer/O2_PASS9_BRANCH_SIMPLIFICATION_DESIGN.md) altında hazır, C11 API ve O2-gated DLL dispatch eklendi; true/false, parallel-edge, malformed-edge, OVERDEFINED/UNDEFINED ve idempotence testleri eklendi. Optimizer→bağımsız Verifier entegrasyonu metadata ve edge-argument kontrolleriyle CI run `50513945504` içinde 5/5 geçti. Runtime-check-obligation branch skip ve son hardening testleri exact CI `50514375049` ile 5/5 geçti; final CI `50515013428` 89 CTest ve Windows, Ubuntu, macOS, ASan/UBSan, Valgrind 5/5 ile Pass 9'u kapattı. Host O2 profile runner Pass 1 → 9 kümülatif sırayı uygular ve her pass çıktısını bağımsız Verifier'dan geçirir. Exact CI run `50515013428` 89 CTest ve Windows, Ubuntu, macOS, ASan/UBSan, Valgrind 5/5 başarılı; `--o2` etkin, `--o3`/`--o4` kapalı. Bellek/alias optimizasyonları Semantic ownership/lifetime provenance tamamlanana kadar yasak. |

OIR_MODULE schema 1.6 payload'unu değiştirmeden provenance metadata için SOURCE_MAP (ID 2) ve CONVERSION_MAP (ID 14) sidecar yaklaşımı onaylandı. Wire sözleşmesi `docs/oir/OIR_SOURCE_MAP_CONVERSION_MAP.md` içinde tanımlıdır. AST source_id round-trip düzeltmesi, section registry/codec, frontend SOURCE_MAP üretimi, Semantic passthrough, lowering instruction-origin ve iki-artifact SOURCE_MAP Verifier proof'u önceki CI run'larıyla doğrulandı. Şimdi Semantic→OIR primitive type eşlemesi, schema 1.7 float family flags, CONVERSION_MAP lowering ve Verifier CAST/SSA çapraz kontrolleri eklendi. Run `50121472805`: Ubuntu, Windows, ASan/UBSan ve Valgrind başarılı; macOS kuyrukta. Lowering CONVERSION_MAP integration fixture ve Semantic conversion regresyon testleri yeni CI run'ında. Runtime-check/char/rune proof ve conversion cross-artifact negatif fixture matrisi hâlâ açık.

## 3. Semantic dil/veri modeli — ertelenmiş kapsam ve ön koşullar

Bu bölümdeki maddeler Semantic/dil kapsamındaki ertelenmiş genişletmelerdir. Mevcut OIR 1.4 runtime-check ve Verifier proof kapanışını geçersiz kılmaz; yeni parametreli/aggregate/memory lowering işleri için ilgili veri modeli ön koşulu olarak kalırlar.

### 3.1 String, Char ve metin kodlama sözleşmesi

**Karar / hedef:**
- Kaynak dosyaları ve `str` değerleri UTF-8 byte dizileri olarak ele alınır.
- `char` kesin olarak tek byte'lık değerdir; geçerli aralığı 0–255'tir. UTF-8 karakteri veya Unicode code point anlamına gelmez.
- `rune` kesin olarak bir Unicode scalar value temsil eder; surrogate aralığı (`U+D800–U+DFFF`) geçersizdir. UTF-8 kaynak/literal decode işlemleri `rune` üretimine uygun olmalıdır.
- `str` UTF-8 byte dizisidir. Byte length, Unicode scalar/code point count ve grapheme count ayrı kavramlardır; `len` için hangi birimin kullanılacağı açık API sözleşmesiyle tanımlanır.

**Yapılacaklar:**
- [x] Kaynak girdisinin tamamı için UTF-8 doğrulaması: yorumlar dahil tüm kaynak byte'ları Parser girişinde kontrol edilir; malformed sequence için byte konumlu tanı üretilir. CI run `49590637988` beş işin tamamında başarılıdır. Dış API/runtime sınırları ayrıca açık.
- [x] String/char escape kümesini `\\`, `\\'`, `\\\"`, `\\n`, `\\r`, `\\t`, `\\0`, `\\xHH` olarak uygula; Parser decoded payload üretir, ham source span ayrı kalır. String ve rune için `\\u{...}` scalar escape eklendi; char byte-only kalır.
- [x] `\\0`, quote, backslash, newline, tab ve iki haneli hex escape decoding; unknown escape reddi.
- [ ] Rune literal (`r'…'`) ve string/rune `\\u{...}` sınır, bozuk escape ve AST round-trip testlerinin yeni CI doğrulamasını tamamla.
- [x] Embedded NUL ile byte length ayrımı: AST `string_value` + `string_length`; AST v9 codec embedded NUL byte'larını korur.
- [x] `char` tek byte (0–255) olarak kararlaştırıldı; UTF-8 çok byte karakter `char` literal'ı olarak kabul edilmeyecek.
- [x] `rune` türü Unicode scalar value olarak kararlaştırıldı; surrogate aralığı dışlanacak.
- [x] `char` decoded tek-byte payload Parser/AST'de uygulanıyor; Semantic AST tüketiminde length/value/payload invariant kontrolü eklendi.
- [x] Lexer/Parser rune literal'ı (`r'…'`) ve string/rune `\\u{...}` decode desteğini ekledi; AST v9 mevcut `rune_value` alanını kullanır, Semantic scalar/payload invariant'ını doğrular. Yeni test CI'si bekleniyor.
- [x] Açık char/rune ↔ integer dönüşüm kuralları Semantic'e eklendi: örtük dönüşüm/promotion yok; compile-time constant aralıkları doğrulanıyor; char 0..255, rune geçerli Unicode scalar aralığında.
- [ ] Char/rune cast regresyonlarının CI doğrulamasını tamamla; runtime-known checked conversion'ın OIR hata/sonuç temsilini Codegen öncesinde normatif olarak belirle.
- [x] Core string indexing/iteration byte-oriented tanımlandı ve Semantic'e eklendi: `str[index]` → `byte`; `loop(item in str)` → `byte`; `len(str)` byte length; known literal byte length için negative/out-of-bounds index kontrolü; byte access read-only (UTF-8 integrity).
- [ ] String byte index/foreach testlerini tüm CI işlerinde doğrula; runtime string index bounds check'ini OIR sözleşmesine taşı; UTF-8 scalar iteration, grapheme segmentation ve slicing sözleşmesini ayrı String API için tasarla.
- [x] C API sınır sözleşmesi belgelendi: pointer + `size_t` length, byte-based source spans, AST owned payload length, embedded NUL ve NUL-terminated legacy API sınırları.
- [x] Parser C API explicit-length testi eklendi: NUL terminator olmayan byte buffer ve length dışındaki trailing byte parser tarafından okunmuyor.
- [ ] Public C API string-view ownership/lifetime testleri ve external module boundary fixtures ekle; yeni Parser testi CI doğrulamasını tamamla.
- [x] ASCII/Türkçe kaynak, yorum içindeki bozuk UTF-8, hatalı continuation byte, escape, embedded NUL ve AST round-trip regresyonları eklendi; CI run `49590637988` Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind üzerinde başarılıdır.
- [ ] Rune scalar sınırları, malformed Unicode escape ve char/rune cast range testlerini tüm CI işlerinde doğrula.

**Mevcut kod bulgusu:** Lexer `TOKEN_STRING`, `TOKEN_CHAR` ve append-only `TOKEN_RUNE` tokenlarını ayırır; `char` için tek-byte kaynak sınırı ve escape şekli kontrolü vardır. Parser string/char escape'lerini decoded byte payload'a dönüştürür, unknown escape'i reddeder ve string payload'ını UTF-8 olarak doğrular. `ASTLiteral.string_value` decoded byte'ları, `string_length` açık uzunluğu taşır; embedded NUL korunur. AST debug printer de açık uzunluğu kullanır. AST stream v9 bu alanları serialize eder; legacy v1–v8 okunur. Semantic ASM label çözümlemesi decoded string payload'a uyarlandı. Rune primitive type kaydı, parametre tipi testi, rune literal decode ve scalar/payload Semantic kontrolü eklendi. Açık char/rune-integer cast aralık kontrolü ve string byte index/foreach Semantic desteği de eklendi; genişletilmiş testlerin CI doğrulaması sürüyor. Kaynak genelinde UTF-8 doğrulaması yorumlar dahil uygulanır; bozuk byte konumlu tanı ve geçerli Türkçe yorum testi vardır. String/char, Semantic char invariant ve source-wide UTF-8 değişiklikleri CI run `49590637988` ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind üzerinde başarılıdır.

### 3.2 Ownership, move/copy ve yaşam süresi

- [ ] Her değer kategorisi için copy, move, borrow ve destroy davranışını tanımla: scalar, string, array/dynamic array, map, struct/union, pointer/reference, closure ve resource handle.
- [ ] Atama, parametre aktarımı, dönüş, capture ve aggregate içine yerleştirme davranışını aynı ownership tablosuna bağla.
- [ ] `_>` relocation ile açık `copy` işleminin farkını ve kaynak kimliğinin ne zaman geçersizleştiğini kesinleştir.
- [ ] Scope kapanışında deterministik cleanup sırasını; `defer`, `free`, `?;` ve `}?;` etkileşimini tanımla.
- [ ] Use-after-release, dangling alias/projection, owner invalidation ve control-flow merge kontrollerinin kalan Semantic testlerini kapat.
- [ ] Runtime promotion ve dinamik büyüme durumlarında stack-to-heap geçişinin identity/ownership davranışını tanımla.
- [ ] GC veya zorunlu reference counting eklemeden NEXUS Hybrid Memory modelini uygulama sınırlarıyla belgeleyip test et.

### 3.3 area / zone ve soyut bellek modeli

- [ ] `area` ve `zone` için allocation, sharing, locality ve lifetime kurallarını dil seviyesinde kesinleştir.
- [ ] `area >> zone` ve `area << zone` aktarımının atomik all-or-nothing davranışını doğrula.
- [ ] `release(addr(x))`, `free`, scope cleanup ve Halt cleanup arasındaki kaynak yaşam döngüsünü tek sözleşmede birleştir.
- [ ] Fiziksel cache/NUMA eşlemesini dil semantiğinden ayır; hedef/runtime katmanına bırak.
- [ ] OIR'a taşınacak memory/effect/provenance metadata'sının minimum alanlarını belirle.

### 3.4 Tür sistemi ve veri yapıları

- [ ] Primitive type registry için `bit`, `byte`, `char`, `bool`, integer, float, decimal ve pointer/reference ayrımlarını; width, signedness ve representation kurallarıyla sabitle.
- [ ] Numeric promotion, explicit cast, forced-width, overflow ve literal typing kurallarını tek normatif tabloda topla.
- [ ] Return conversion ve operand/result representation kurallarını Semantic ile uyumlu hale getir.
- [ ] Array, dynamic array ve Map için element/key/value type, indexing, growth, copy/move ve ownership davranışını kapat.
- [ ] Nested array element type ve dimension bilgisinin SemanticResult'ta kaybolmamasını sağla.
- [ ] Vec2/Vec3/Vec4 boyut ve SIMD kurallarını tanımla; desteklenmeyen işlemleri fail-closed yap.
- [ ] Function pointer/closure type ve callback saklama/çağırma modelini, canonical type syntax netleşmeden OIR'a taşımama.

**Kapsam dışı / bilinçli erteleme:** 128/256-bit taşınabilir literal evaluator, f128/d128 geniş literal çözümleme, runtime overflow mekanizması ve henüz normatif AST sözleşmesi olmayan Hard-L davranışları ayrı iş olarak tutulur. Bunlar bu kapanış kapısına otomatik eklenmez; gereksinim ve test planı olmadan mevcut 64-bit Semantic davranışı değiştirilmez.

### 3.5 Semantic kural sırası ve kontrol akışı

- [ ] Semantic rule execution order'ı belirle: symbol/scope resolution, type resolution, expression typing/conversion, ownership/borrow, control-flow merge ve final consistency.
- [ ] Her kuralın ön koşulunu, ürettiği metadata'yı ve bağımlı kontrolleri belgele.
- [ ] Jump hedef etiketi, label scope/duplicate ve unreachable davranışlarını aynı control-flow sözleşmesinde doğrula.
- [ ] Loop/range/select/scan için Semantic kapsamı ile AST'nin koruduğu bilgiyi karşılaştır; eksik guard/exhaustiveness/lifetime testlerini tamamla.
- [ ] Hatalı SemanticResult'ın OIR lowering'e geçmesini engelleyen host gate testlerini koru.

**Çıkış ölçütü:** String/Char, ownership/memory, type representation ve rule order sözleşmeleri normatif dokümanlarda tanımlı; ilgili pozitif/negatif C testleri ve sanitizer/Valgrind CI sonuçları yeşil; AST/Semantic artifact alanları OIR'ın ihtiyaç duyacağı anlamı kayıpsız taşıyor.

## 4. CALL ve OIR 1.3 kapanışı

OIR 1.3 function signature codec ve Verifier CALL semantiği uygulanmıştır. Bu iş, OIR'ın tamamlandığı veya parameterized lowering'in hazır olduğu anlamına gelmez.

- [x] Schema 1.3 function signature ve parameter type table codec.
- [x] FUNCTION type/signature eşleşmesi, return/parameter type, calling convention, range/overlap ve unreferenced entry kontrolleri.
- [x] Schema 1.1/1.2 okuma uyumluluğu.
- [x] Verifier'da callee function, signature, argument arity/type ve result/return type kontrolü.
- [x] Geçerli direct CALL, argument type/arity ve result type negatif testleri.
- [x] Void signature ile CALL result bulunması ve non-void signature ile result bulunmaması için ek test fixture'ları yazıldı.
- [x] Son ek CALL sınır testleri CI run `49544495165` ile doğrulandı: Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind başarılı.
- [x] OIR 1.3 function signature belgesi, module codec ve verifier spec arasındaki sürüm/durum ifadeleri güncellendi.

**Sınır:** Schema 1.3 parametre türlerini tanımlar; fonksiyon gövdesinde incoming parameter SSA value origin henüz temsil edilmez. Parametreleri sahte constant, synthetic instruction veya undocumented entry-block operand olarak kodlamak yasaktır.

## 5. OIR geliştirme — ön koşul kapısı sonrasında

### 5.1 Format ve codec
- [x] Sürümlenmiş OIR_MODULE 1.1/1.2/1.3/1.4/1.5 codec ve sınır kontrolleri.
- [x] Signature tabloları ve public lookup API.
- [ ] String/Char ve primitive representation kararları sonrasında OIR type registry'yi güncelle.
- [ ] Aggregate, array/map, pointer/reference, memory/effect ve debug/source-map tablolarını ayrı, sürümlü artışlarla tasarla.
- [x] [OIR_SSA_PARAMETERS.md](OIR_SSA_PARAMETERS.md) canonical block-parameter/edge-argument modelini kabul et.
- [ ] OIR_MODULE 1.5 codec + independent Verifier + positive/negative test/CI gate'ini kapat. Entry/edge temel kontrolleri ve diamond/loop fixture'ları eklendi; platform CI kapanışı bekleniyor. Parameterized lowering bu kapıdan önce etkinleştirilmez.

### 5.2 Lowering
- [x] Desteklenen parametresiz scalar function ve sınırlı CFG lowering dilimini fail-closed biçimde uygula.
- [ ] Parametre SSA origin ve verifier kontrolü tamamlanmadan parameterized lowering açma.
- [ ] Multi-function, CALL lowering ve external/import resolution sözleşmesini ekle.
- [ ] Branch içi assignment, SSA merge/phi ve structured loop CFG lowering'i ekle.
- [ ] Array/map/aggregate ve memory operations lowering'ini ancak semantic metadata hazır olduktan sonra ekle.
- [ ] Her genişletmede destek matrisi ve pozitif/negatif lowering testlerini güncelle.

### 5.3 Independent Verifier
- [x] Bağımsız shared library ve ortak `OccStageModuleV1` ABI.
- [x] Structural, CFG, terminator, SSA definition/use ve dominance kontrolleri.
- [x] Schema 1.3 signature ve CALL arity/type/result kontrolleri.
- [x] Mevcut schema 1.4 runtime-check obligation invariants ve fail-closed testleri; CI run 49886507904 Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind 5/5 başarılı.
- [ ] Yeni OIR tabloları geldikçe ilgili invariant ve fail-closed testlerini ekle.
- [ ] Optimizer entegre edildiğinde yalnızca kayıtlı OIR producer stage ID'lerini kabul et.
- [ ] Parameter SSA origin modelini ve verifier kontrollerini ekle.
- [ ] Block parameter/phi merge modelini ve verifier kontrollerini ekle.
- [ ] Memory/effect metadata ve LOAD/STORE verifier kontrollerini ekle.
- [ ] Aggregate ve source-map tabloları tanımlandığında ilgili verifier kontrollerini ekle.

**OIR çıkış ölçütü:** Codec, lowering ve Verifier aynı normatif şemayı uygular; her desteklenen AST/Semantic yapısı için round-trip/lowering/Verifier testleri vardır; desteklenmeyen yapılar açık hata üretir; invalid artifact Codegen'e ulaşamaz.

## 6. Optimizer tasarımı, Codegen ve hedefler

O1–O4 pass envanteri ve güvenlik sözleşmesi hazırdır. Ayrı no-op DLL yalnızca stage/Verifier entegrasyonunu sınar; gerçek optimizasyon pass'i olarak sayılmaz.

- [x] Optimizasyon algoritmalarını `--o1` (temel), `--o2` (standart), `--o3` (ileri) ve `--o4` (agresif) seviyelerine göre sınıflandır: [OPTIMIZER_PASS_INVENTORY.md](docs/compiler/optimizer/OPTIMIZER_PASS_INVENTORY.md).
- [x] Her algoritma için OIR önkoşullarını, bağımlı analizleri, sıralamayı ve invalidation kurallarını kaydet.
- [x] Her pass için davranış koruma, risk, determinism, pozitif/negatif test ve fail-closed şartlarını kaydet.
- [x] Mimari bağımsız OIR pass'lerini target/Codegen'a özgü işlerden ayır.
- [x] Mevcut optimizer taslaklarını envanterle uzlaştır; uygulanmış davranış gibi sunulan desteklenmeyen iddiaları tarihsel/taslak olarak sınırla.
- [x] Ortak ABI, resolver, scheduler, Verifier producer gate ve driver entegrasyon noktalarını incele: [OPTIMIZER_STAGE_INTEGRATION.md](docs/compiler/optimizer/OPTIMIZER_STAGE_INTEGRATION.md).
- [x] Stage ID 9, module ID `0x00010007`, artifact kind 12, config codec, Lowering/Optimizer producer allow-list ve ayrı no-op Optimizer DLL eklendi. Direct stage testleri Ubuntu, Windows, ASan/UBSan ve Valgrind'da başarılı; macOS kuyrukta.
- [x] O1 scalar constant-folding, local identities, conservative DCE ve ilk conservative CFG cleanup pass'lerini ayrı pass ID'leriyle uygula; CI kapanışı bekleniyor.
- [x] CLI `--o1` ve host kontrollü Verifier → tek pass → Verifier driver döngüsünü dört O1 pass'i için entegre et; `--o2`–`--o4` kapalı.
- [ ] OIR ve Verifier çıkış ölçütleri kapanmadan backend kapsamını genişletme.
- [ ] Target modelini OS, architecture, ABI, CPU features, object format ve toolchain olarak ayır.
- [ ] x86-64 Windows/System V/macOS ABI backend'lerini ayrı doğrula.
- [ ] AArch64 backend'i ayrı codegen ve runtime testleriyle geliştir.
- [ ] Assembler/linker/packager ve external symbol resolution sözleşmelerini tamamla.
- [ ] NEXSUS özel işlemci backend'ini yalnızca ISA/ABI/register/execution modeli somutlaştığında başlat.

**Mevcut sınır:** C backend'in desteklediği x86-64/NASM profili dışındaki target descriptor'ların parse edilebilmesi, o target için makine kodu desteği olduğu anlamına gelmez. NEXSUS CPU ISA henüz derleyici backend ön koşulu değildir.

## 7. Modüler mimari ve kalite kuralları

- AST, Semantic, OIR, Verifier ve Codegen ayrı sorumluluklara ve açık C arayüzlerine sahip olmalıdır.
- OIR modüller arası standart aktarım katmanıdır.
- Genel doğrulama Codegen içine taşınmaz; Verifier bağımsız kalır.
- C++ kaynak, C++ modül veya C++ build katmanı bu çalışma alanının kapsamında değildir.
- Her yeni özellik için pozitif, negatif, sınır ve gerektiğinde allocation-failure testleri eklenir.
- Build, test, sanitizer ve Valgrind sonuçları birbirinden ayrı raporlanır.
- Kodlanmış fakat CI'da doğrulanmamış özellik tamamlandı sayılmaz.
- Değişiklikler küçük ve izlenebilir commit'lerle yalnızca `refactor/c-core-roadmap` dalında yapılır; `main` ancak kullanıcı tarafından belirlenen entegrasyon aşamasında ele alınır.

## 8. Yakın çalışma sırası

1. [x] String/char/rune literal, escape, UTF-8 source validation, byte indexing ve scalar cast kapsamı; ilgili CI kayıtları TASKS.md içinde.
2. [x] Semantic runtime-check üretimi → SEMANTIC_AST 1.6 → OIR 1.4 obligation aktarımı.
3. [x] Bağımsız Verifier'ın CFG/SSA/type/CALL ve schema 1.4 runtime-check proof kapsamı; CI run 49886507904 tüm beş işte başarılı.
4. [ ] Schema 1.5 block-parameter/edge-argument proof ve diamond/loop fixture'ları; genişletilmiş CI run 49933804777 Ubuntu, Windows ve ASan/UBSan'da başarılı, Valgrind sürüyor, macOS kuyruğa alınmış.
4. [ ] Parameterized function için incoming parameter SSA origin veri modelini tasarla; wire format, codec, verifier invariant ve negatif/pozitif fixture matrisi kabul edilmeden lowering'e geçme.
5. [ ] Block parameter/phi merge sözleşmesini parameter SSA modeliyle birlikte netleştir ve doğrula.
6. [ ] Memory/effect metadata ve LOAD/STORE sözleşmesini tanımla; ardından Verifier testlerini ekle.
7. [ ] Aggregate/source-map ve dil genelinde conversion/promotion doğrulamasını OIR temsilleri hazır oldukça sırayla ekle.
8. [x] Verifier desteklenen OIR sözleşmeleri için CI çıkış kapısı kapandı; Optimizer O1 pass seti 1→2→3→4→5 tamamlandı ve CI ile doğrulandı.
9. [ ] O2 Pass 6 same-block unsigned bitwise CSE uygulaması ve doğrudan/DLL/bağımsız Verifier testleri eklendi; exact-commit CI kapanışı sürüyor. O2'nin tamamı ve CLI profili kapalı.

## 9. Tamamlanma raporu

Her iş için şu kanıtlar tutulur:

- **Durum:** Planlandı / Devam ediyor / Kodlandı / CI doğrulandı / Tamamlandı
- **Kod:** Etkilenen C modülleri ve commit
- **Test:** İlgili test adı ve sonucu
- **CI:** Commit'e bağlı Windows/Ubuntu/macOS ve sanitizer/Valgrind sonucu
- **Sınır:** Desteklenmeyen veya ertelenen davranış
- **Sonraki adım:** Tek, ölçülebilir iş

Yüzde tamamlanma kullanılmaz. Test edilmemiş işler tamamlandı olarak işaretlenmez.


**Gelecek / opsiyonel String modülü:** `str` OCC çekirdeğinde UTF-8 kalır. UTF-16/UTF-32 desteği zorunlu core özelliği değildir; ileride bağımsız String modülü veya interoperability kütüphanesinde ele alınabilir. `str16`, `str32`, `to_utf16`, `to_utf32`, `from_utf16`, `from_utf32` şimdilik yalnızca ayrılmış tasarım önerileridir; mevcut dil/API desteği değildir.
