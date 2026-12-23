# OmniCore SDK

OmniCore SDK, NEXUS Flow kaynak kodunu analiz etmek ve hedef platformlara taşınabilir çıktılar üretmek için geliştirilen C araç zinciridir.

**Aktif karar:** Compiler uygulaması C-only'dir. `omnicore-sdk/src/` tek kaynak köküdür; ayrı bir `src/c/` katmanı kullanılmaz.

## Durum ve yön

Bu SDK henüz tamamlanmış, çoklu hedef destekli bir derleyici değildir. Modüllerin var olması, tüm dil özelliklerinin doğru işlendiğini veya üretim kalitesinde olduğunu kanıtlamaz.

- [Proje durumu](../PROJECT_STATUS.md)
- [Geliştirme yol haritası](../ROADMAP.md)
- [Mimari kararlar](../ARCHITECTURE_DECISIONS.md)
- [Kanonik klasör yapısı](../PROPOSED_LAYOUT.md)
- [Target modeli](../TARGET_MODEL.md)
- [C compiler build/test talimatları](BUILDING.md)

## Kaynak modülleri

| Yol | Sorumluluk |
|---|---|
| `src/driver/` | OCC CLI ve pipeline orkestrasyonu |
| `src/lexer/` | Lexer |
| `src/parser/` | Parser |
| `src/ast/` | AST modeli ve lifecycle |
| `src/semantic/` | Semantic analiz ve sonuç modeli |
| `src/oir/` | OIR formatı, codec ve lowering |
| `src/module/` | DLL ABI, loader, resolver ve stage adaptörleri |
| `src/codegen/` | Codegen |
| `src/target/` | Target profili, target parser ve otomatik `native.target` üretimi |
| `src/cpu/` | Çalışma zamanı CPU kimliği, ISA özellik algılama ve CPU kimlik veritabanı |
| `src/core/` | Derleme context'i, diagnostics ve failure store |
| `src/tests/` | CTest programları ve NEXUS Flow fixture'ları |
| `src/lang/` | Tanılama mesaj katalogları |
| `src/oce/` | Compiler'dan bağımsız IDE/editor projesi |

## Merkezi kütüphaneler

| Yol | Rol |
|---|---|
| `occ/libs/` | OCC iç kullanımına ait NEXUS Flow kütüphaneleri |
| `occ/dsplibs/` | Merkezi harici bağımlılık koleksiyonu |
| `targets/` | Hedef descriptor dosyaları |

## Native host profili

- `occ --native-profile`: Çalışan host'un OS/ABI şablonundan `targets/native.target` oluşturur veya doğrular.
- Kaynak dosya belirtilmeden çalışır; normal `--native` ve varsayılan host hedefi de profili otomatik oluşturup kullanır.
- CPU algılama eksikse güvenli mimari baseline korunur. Optional ISA özellikleri tüm çekirdekler için güvenli oldukları doğrulanana kadar etkinleştirilmez.
- Stale/bozuk profil etkileşimli onay olmadan değiştirilmez. Şema uyumlu manuel düzenlemeler için `k` (koru), `r` (baseline ile yenile) veya `c` (iptal) seçilir; `k`, optional ISA özelliklerinin tüm çekirdeklerde bulunduğuna dair açık kullanıcı beyanıdır.

## Hedef derleyici akışı

```text
NEXUS Flow -> Lexer -> Parser -> AST -> Semantic
           -> OIR -> Verifier -> Optimizer -> Codegen
```

Bu akış hedef mimaridir; tüm adımların tamamlandığı iddia edilmez. Target descriptor bulunması gerçek backend desteğinin kanıtı değildir.

## Geliştirme ilkeleri

1. Her modül açık C arayüzü üzerinden haberleşir.
2. AST, Semantic, OIR, Verifier ve Codegen sorumlulukları ayrı tutulur.
3. Her özellik için pozitif, negatif ve regresyon testleri eklenir.
4. Tasarım kararı, mevcut uygulama ve gelecek hedefi belgelerde ayrı etiketlenir.
5. Build/CTest, sanitizer ve Valgrind sonuçları yalnızca çalıştırıldıkları kesin commit için geçerlidir.
