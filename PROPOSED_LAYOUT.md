# OmniCore SDK — Klasör Yapısı ve Taşıma Planı

> **Main dalı düzenleme kaydı:** Bu belge hedef yapıyı tanımlar. `main` dalının fiziksel taşıması henüz tamamlanmış sayılmaz. `NFS Docs/` bu çalışmanın kapsamı dışındadır; klasör ve içeriği aynen korunacaktır. Eski dosyalar doğrulanmadan silinmeyecek, yalnızca sınıflandırıldıktan sonra `temp/` altına taşınacaktır.


31 Ekim 2026 tarihinde ilk fiziksel düzenleme yapıldı. Bu belge mevcut gerçek konumu ve sonraki hedef düzeni birbirinden ayırır.

## Repository kökü için hedef yapı

```text
repository/
├── README.md
├── PROJECT_STATUS.md
├── ROADMAP.md
├── TASKS.md
├── ARCHITECTURE_DECISIONS.md
├── PROPOSED_LAYOUT.md
├── TARGET_MODEL.md
├── NFS Docs/                 # Korunan alan; bu düzenlemede değiştirilmeyecek
├── docs/                     # Normatif OCC/Nexus Flow teknik belgeleri
├── temp/                     # Doğrulanmış eski/mükerrer/build dosyaları
└── omnicore-sdk/              # Kanonik OCC C kaynakları, testleri ve SDK belgeleri
```

`docs/` altındaki mevcut belgeler içerik ve bağlantı kontrolü yapılmadan topluca taşınmayacaktır. Hedefte tek kanonik dokümantasyon alanı `omnicore-sdk/docs/` olacaktır; kök belgeler yalnızca proje durumu, kararlar ve yol haritası gibi proje yönetim kayıtlarını tutar.

## Şu anki yapı

```text
repository/
├── temp/
│   ├── legacy-c/                # Kullanılmayan eski standalone C entry point
│   ├── legacy-tests/            # CMake dışındaki eski .nx test girdileri
│   ├── legacy-docs/             # Eski komut notları ve tarihsel belgeler
│   ├── build-artifacts/         # Eski EXE/DLL/A/OBJ/OIR/ASM ürünleri
│   └── duplicate-docs/          # Byte-for-byte aynı fazladan belge kopyaları
└── omnicore-sdk/
    ├── src/
    │   ├── c/                   # Etkin ve kanonik C derleyici kaynakları
    │   │   ├── main.c
    │   │   ├── parser/
    │   │   ├── codegen/
    │   │   ├── lang/
    │   │   └── tests/
    │   └── oce/                 # Ayrı IDE/editor projesi
    ├── targets/
    ├── occ/
    │   ├── libs/                # Önceden tanımlı Nexus Flow modülleri
    │   │   ├── osmodule.nxf
    │   │   └── coremodule.nxf
    │   └── dsplibs/             # OCM merkezi bağımlılık deposu
    ├── docs/
    ├── CMakeLists.txt
    ├── build_c.bat
    └── build_c.sh
```

CMake etkin kaynak kökü olarak omnicore-sdk/src/c/ kullanır. Çalışma dalında yalnızca C derleyici kaynakları ve C build/test belgeleri tutulur. Normatif teknik belgeler repository kökündeki `docs/` altında; SDK kullanım belgeleri `omnicore-sdk/docs/` altında kalır.

`docs/` normatif OCC/Nexus Flow teknik belgelerinin tek kanonik alanıdır. Nexus Flow için esas alınacak `NEXUS-FLOW-SYNTAX-REFERENCE.md` burada `docs/language/` altında tutulacaktır. `omnicore-sdk/docs/` yalnızca SDK kurulumu, CLI, API ve kullanıcı belgelerini barındırır; kendi `README.md` dosyası bu alanın giriş noktasıdır. Kök README proje tanımı ve geliştirme takibini tutar.

## Dokümantasyon sınırı

- `docs/`: AST, Semantic, OIR, Verifier, compiler architecture, ABI, memory/ownership, language syntax ve teknik kararların normatif kaynakları.
- `omnicore-sdk/docs/`: SDK kurulumu, OCC/OCM komutları, API, target/configuration, troubleshooting ve pratik kullanım kılavuzları.
- Aynı konuyu anlatan iki dosya otomatik olarak duplicate sayılmaz. Yalnızca byte-for-byte aynı blob SHA değerine sahip kopyalar duplicate-docs arşivine taşınabilir.

## Kaynak ağacı ve dağıtım ağacı ayrımı

`omnicore-sdk/` kaynak kodu, CMake, testler, specs ve belgeleri barındırır. `occ/` ise derleme sırasında üretilen dağıtım paketinin köküdür. `build/` klasörü bu paket kökünü aynen üretir; yayınlama aşamasında `build/` dizini `occ/` adıyla dağıtılabilir.

```text
occ/                         # CMAKE_BINARY_DIR; release package root
├── bin/                     # occ, ocm ve stage DLL'leri
├── libs/                    # osmodule.nxf, coremodule.nxf
├── dsplibs/                 # OCM tarafından yönetilen ortak harici bağımlılıklar
├── targets/                 # Target descriptor dosyaları
├── lang/                    # Mesaj/dil kaynakları
└── occ.ocf                  # Paket kökü config dosyası
```

OCC executable `bin/` içinde kalır; runtime config, target ve lang yolları `bin/` dizininin üstündeki paket kökünden çözülür. DLL arama yolu `bin/` olarak kalır. Proje kaynakları veya bağımlılıklar proje dizinlerine kopyalanmaz.

## Sonraki hedef düzen

```text
omnicore-sdk/
├── src/
│   ├── c/
│   │   ├── occ/                 # CLI ve derleme orkestrasyonu
│   │   ├── lexer/               # Lexer
│   │   ├── parser/              # Parser ve AST
│   │   ├── semantic/            # Scope, type, ownership, diagnostics
│   │   ├── ir/                  # Kanonik OIR reader/writer
│   │   ├── optimizer/           # OIR pass'ları
│   │   ├── codegen/             # Backend altyapısı
│   │   └── support/             # Config, path, logging
│   └── oce/                     # IDE/editor; compiler'dan ayrı
├── targets/
├── occ/
│   ├── libs/                    # Önceden tanımlı Nexus Flow modülleri
│   │   ├── osmodule.nxf
│   │   └── coremodule.nxf
│   └── dsplibs/                 # OCM merkezi bağımlılık deposu
├── tests/                       # İleride modül bazlı test ayrımı
├── docs/                     # Normatif teknik dokümantasyon
└── tools/
```

Bu modül ayrımı henüz uygulanmadı. Mevcut src/c/parser/ içinde lexer, parser, AST ve semantic dosyaları birlikte duruyor; bunları ayırmak include ilişkileri ve CMake hedefleri ayrıca düzenlenerek yapılacak.

## Taşıma ilkeleri

1. C tek kanonik derleyici uygulamasıdır.
2. Çalışma dalında compiler kaynakları ve build/test araçları C dilinde tutulur.
3. temp/build-artifacts/ içindeki C build dosyaları geçmiş çıktılardır; aktif build tarafından yüklenmez.
4. IDE/editor src/oce/ compiler frontend ile karıştırılmaz.
5. Yalnızca byte-for-byte aynı belgelerin fazladan kopyaları arşivlenir. İçeriği farklı belgeler sırf adları benziyor diye birleştirilmez.
6. Her sonraki taşıma aynı değişiklikte CMake/build betikleri, runtime yolları ve testlerle birlikte güncellenir.

## Doğrulama kontrol listesi

Bu liste `main` dalındaki fiziksel düzenleme durumunu gösterir.

- [x] C kaynak kökü src/c/ konumuna taşındı ve CMake yolu güncellendi.
- [x] C-only çalışma alanı temizliği yapıldı; C dışı compiler kaynakları ve arşivleri bu daldan kaldırıldı.
- [x] Eski derleme ürünleri kaynak klasörlerinden ayrıldı.
- [x] Aynı belge kopyaları içerik SHA değerleriyle tespit edilip arşivlendi.
- [x] Windows, Linux ve macOS temiz checkout build/test doğrulandı; üçünde de 10/10 CTest geçti.
- [x] Valgrind CI işi definite/indirect leak denetimiyle doğrulandı; 10/10 test geçti.
- [x] Eski C++ kaynakları, bunları derleyen eski `.bat` betikleri ve C++ test dosyası `temp/legacy-cpp/` altına taşındı.
- [x] Tarihli `src - c - 28-01-26/` C snapshot'ı etkin kaynak ağacından çıkarılıp `temp/legacy-c-snapshot/` altına taşındı.
- [x] Tarihsel DLL/EXE/A/OBJ/OIR/ASM çıktıları `temp/build-artifacts/` altına taşındı.
- [x] Eski `stdlib/` ve `dpslib/` yolları `temp/legacy-stdlib/` ve `temp/legacy-dependencies/` altında korundu.
- [x] `NFS Docs/` içeriğinin SHA değeri taşıma öncesi ve sonrası aynı kaldı.
- [x] Geliştirme dalındaki kanonik `omnicore-sdk/src/c/` kaynak ağacı, CMake, testler ve mühendislik belgeleri main'e senkronize edildi.
- [ ] Senkronizasyon sonrası main'in tam dal başında Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind CI doğrulamasını tamamla.
- [ ] Kök `docs/` ile `omnicore-sdk/docs/` bağlantılarını ve göreli linkleri taşıma/senkronizasyon sonrası doğrula.
- [ ] C modüllerinin `occ/`, `lexer/`, `parser/`, `semantic/`, `ir/`, `optimizer/`, `codegen/` ve `support/` olarak fiziksel ayrımını CMake/include geçişiyle birlikte yap.

## Target descriptor alanları

Hedef tanımları aşağıdaki kavramları birbirine karıştırmamalıdır:

- os: windows, linux, macos
- arch: x86_64, aarch64 vb.
- abi: platform ABI / calling convention
- format: PE/COFF, ELF, Mach-O
- cpu_model: isteğe bağlı CPU modeli
- features: isteğe bağlı SIMD/ISA yetenekleri
- assembler, linker: kullanılacak araçlar ve seçenekleri
- backend: bu kombinasyon için gerçek codegen uygulaması

Target descriptor'ın bulunması, ilgili backend'in uygulandığı veya test edildiği anlamına gelmez.
