# OCC — Repository ve C Kaynak Ağacı Düzeni

Bu belge `main` dalının kanonik klasör yapısını ve taşıma kurallarını tanımlar. `NFS Docs/` korunan alandır; bu düzenleme kapsamında içeriğine dokunulmaz.

## Repository kökü

```text
repository/
├── README.md
├── PROJECT_STATUS.md
├── ROADMAP.md
├── TASKS.md
├── ARCHITECTURE_DECISIONS.md
├── PROPOSED_LAYOUT.md
├── CODEBASE_INDEX.md
├── NEXUS-FLOW-SYNTAX-REFERENCE.md   # uyumluluk giriş dosyası
├── NFS Docs/                        # korunan alan
├── docs/                            # normatif OCC/Nexus Flow belgeleri
├── temp/                            # tarihsel ve mükerrer materyal
└── omnicore-sdk/
    ├── src/                         # tek C kaynak kökü
    ├── occ/                         # SDK/derleme paket kaynakları
    ├── targets/
    ├── docs/                        # SDK kullanım belgeleri
    ├── CMakeLists.txt
    ├── BUILDING.md
    ├── build_c.bat
    └── build_c.sh
```

## Kanonik C kaynak ağacı

```text
omnicore-sdk/src/
├── driver/       # OCC CLI giriş noktası ve pipeline orkestrasyonu
├── core/         # CompilationContext, diagnostics, failure store
├── lexer/        # Lexer implementation/API
├── parser/       # Parser implementation/API
├── ast/          # AST node modeli, lifecycle, codec ve doğrulama
├── semantic/     # Semantic analyzer, SemanticResult ve import environment
├── oir/          # OIR container, payload, AST codecs, lowering
├── module/       # DLL ABI, loader, resolver, scheduler ve stage adapter'ları
├── codegen/      # Codegen implementation
├── target/       # Target profile/parser
├── lang/         # Tanılama mesaj katalogları
├── tests/        # C testleri, NXF fixtures ve test yardımcıları
├── oce/          # Compiler'dan ayrı IDE/editor projesi
└── occ.ocf       # Compiler kaynak/config girişi
```

`src/c/` katmanı yoktur ve yeniden oluşturulmayacaktır. Projenin compiler uygulaması baştan sona C'dir; kaynak kökü doğrudan `src/` olmalıdır.

### Modül sınırları

- Lexer, Parser ve AST birbirinden ayrıdır; Parser AST ve Lexer API'lerini kullanır.
- Semantic kendi klasöründedir; AST ve SemanticResult sözleşmelerini kullanır.
- OIR, AST/ Semantic verisini taşınabilir artifact biçimine dönüştürür.
- Module katmanı DLL ABI, loader, resolver ve pipeline stage adaptörlerini barındırır.
- Target parsing/profile işlemleri Codegen'den ayrıdır.
- Core, derleme işi context'i, diagnostics ve failure persistence gibi ortak compiler servislerini barındırır.
- Tests, üretim modüllerinden ayrı tutulur; fixture dosyaları test ağacında kalır.

Klasör ayrımı, modüller arasında iç uygulama bağımlılığı kurma izni vermez. Modüller tanımlı C arayüzleri üzerinden haberleşmelidir.

## Dokümantasyon sınırı

- `docs/`: AST, Semantic, OIR, Verifier, compiler architecture, ABI, memory/ownership, language syntax ve teknik kararların normatif kaynağı.
- `omnicore-sdk/docs/`: SDK kurulumu, OCC/OCM komutları, API, target/configuration, troubleshooting ve kullanım kılavuzları.
- Kök README yalnızca proje tanımı ve güncel durum/indeks bağlantılarını tutar.
- Aynı konuyu anlatan iki dosya otomatik olarak duplicate değildir. Yalnızca aynı blob SHA değerine sahip birebir kopyalar duplicate arşivine alınabilir.

## Dağıtım ağacı

Kaynak kodu `omnicore-sdk/src/` altındadır. CMake build ağacı, dağıtım paketi kökü `occ/` olacak şekilde üretilir:

```text
occ/
├── bin/       # occ, ocm ve stage DLL'leri
├── libs/      # OCC-internal NEXUS Flow modülleri
├── dsplibs/   # Merkezi harici bağımlılıklar
├── targets/   # Target descriptor dosyaları
├── lang/      # Mesaj/dil kaynakları
└── occ.ocf    # Paket config dosyası
```

OCC executable `bin/` içinde kalır; runtime config, target ve lang yolları paket köküne göre çözülür. Proje bağımlılıkları proje dizinlerine kopyalanmaz.

## Arşiv ilkeleri

- `temp/` içindeki içerik tarihçe/karşılaştırma amacıyla tutulur; aktif build girdisi değildir.
- Eski C++ compiler kaynakları, eski build scriptleri ve tarihsel binary çıktılar temp altında kalır.
- Benzersiz eski belgeler silinmez; duplicate klasörüne yalnızca birebir SHA eşleşen kopyalar konur.
- `NFS Docs/` hiçbir taşıma, yeniden adlandırma veya toplu metin değişikliğine dahil edilmez.

## Doğrulama kontrol listesi

- [x] C kaynak kökü `omnicore-sdk/src/` olarak düzenlendi; `src/c/` kaldırıldı.
- [x] `driver/main.c` ayrı giriş noktası klasörüne taşındı.
- [x] Lexer, Parser, AST ve Semantic kaynakları ayrı klasörlere ayrıldı.
- [x] Target parser, Target modülüne taşındı.
- [x] CMake kaynak ve include dizinleri yeni modül yollarına göre güncellendi.
- [ ] Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind CI yeni kaynak ağacı commit'inde başarılı olmalı.
- [ ] CMake/CTest dışındaki script, doküman ve örneklerde kalan eski yol referansları kapatılmalı.
- [ ] Geliştirme dalı, main klasör düzeni tamamlandıktan sonra main ile eşitlenmeli.

## Geliştirme sırası

Repository düzeni ve dal eşitlemesi bitmeden OIR geliştirmesine başlanmaz. Bu belge yalnızca klasör düzenini tanımlar; AST/Semantic/OIR/Verifier/Codegen tamamlanma durumlarını değiştirmez.
