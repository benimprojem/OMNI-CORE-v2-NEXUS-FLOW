# OMNI CORE COMPLIER
**Version:** 1.1 (gama)  
**Architecture:** Nexus Flow & Handler-Oriented Memory  
**Compiler:** OCC (Omni Core Compiler)
**Language:** Nexus Flow


## OmniCore SDK — Geliştirme Takibi

Derleyicinin güncel geliştirme yönü ve çalışma durumu aşağıdaki kök belgelerde tutulur:

- [Proje durumu](PROJECT_STATUS.md)
- [OCC pipeline ve 99 AST düğümü ilerleme tablosu](OCC_PIPELINE_PROGRESS.md)
- [Geliştirme yol haritası](ROADMAP.md)
- [Güncel görevler](TASKS.md)
- [Multi-Agent Development Workflow — tüm OCC görevleri için zorunlu ajan/review/test döngüsü](MULTI_AGENT_WORKFLOW.md)
- [Semantic Completion & Verification Plan](SEMANTIC_COMPLETION_PLAN.md)
- [1. phase progress — Nexus Flow AST coverage dashboard](NEXUS_FLOW_AST_COVERAGE_DASHBOARD.md)
- [Mimari kararlar](ARCHITECTURE_DECISIONS.md)
- [AREA / ZONE mantıksal bellek modeli](AREA_ZONE_MEMORY_MODEL.md)
- [Önerilen klasör yapısı](PROPOSED_LAYOUT.md)
- [Target modeli ve seçim kuralları](TARGET_MODEL.md)
- [Nexus Flow spec inceleme raporu](SPEC_AUDIT.md)
- [Intent System — Tasarım Notu](INTENT_SPEC.md)
- [Modüler derleyici pipeline mimarisi](COMPILER_PIPELINE.md)
- [OIR v1 ortak artifact formatı](OIR_FORMAT.md)
- [OIR_MODULE — SSA tabanlı ara temsil taslağı](OIR_MODULE.md)
- [OIR_LOWERING_PLAN — IR Lowering aşamalı uygulama planı](OIR_LOWERING_PLAN.md)
- [FRONTEND_COMPLETENESS_AUDIT — Lexer, Parser, AST ve Semantic tamlık denetimi](FRONTEND_COMPLETENESS_AUDIT.md)
- [NEXSUS syntax ↔ AST coverage matrix](NEXSUS_AST_SYNTAX_MATRIX.md)
- [AST representation gaps & design decisions](docs/AST_REPRESENTATION_GAPS.md)
- [OmniCore SDK documentation index](omnicore-sdk/docs/README.md)
- [OIR SOURCE_UNIT, TOKEN_STREAM ve DIAGNOSTICS payload şemaları](OIR_PAYLOAD_SCHEMAS.md)
- [OIR token ID registry](OIR_TOKEN_REGISTRY.md)
- [OIR AST node ve field ID registry](OIR_AST_NODE_REGISTRY.md)
- [Diagnostic ve compilation context sözleşmesi](DIAGNOSTICS_AND_CONTEXT.md)
- [Mevcut pipeline geçiş denetimi](PIPELINE_MIGRATION_AUDIT.md)
- [Derleyici kaynak ve kapasite sınırları](COMPILER_RESOURCE_LIMITS.md)

**Semantic aşama durumu (2026-12-15):** SEM-008–SEM-013 desteklenen sözleşmeleri kapsamında VERIFIED/CLOSED. SEM-012 tanılama kolektörü geçersiz girdi ve kayıt reddini fail-closed ele alır; Semantic sonucu reddin nedenine göre `INVALID_DATA`, `LIMIT_EXCEEDED` veya `OUT_OF_MEMORY` olarak ayarlar. Exact source/test head `8a25dcfaaae6738c5ce785fb3a4a86584fee4f31`, CI [49405546330](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49405546330) (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind 5/5). SEM-011; `?-> (e)`, rules/apply/on, unroll/loop, Handler/flow, Thread blokları/modül çağrıları, OS/hardware-facing intrinsics ve malformed AST denetimleriyle mevcut statik C Semantic sözleşmesi kapsamında VERIFIED oldu. Exact source/test head `1061a6785a646e9a51a4fd53167fa7afc38dd30a`, CI #6526 (Windows, Ubuntu, macOS, ASan/UBSan, Valgrind 5/5). `e` yalnızca catch bloğunda görünür; payload tipi şimdilik `any` ve runtime error ABI tanımlı değildir. Thread race-freedom, OS privilege/hardware availability ve runtime retry davranışı bu doğrulamanın iddiası değildir. SEM-013; SemanticResult tablo işaretçisi/count/capacity bütünlüğü ve OIR Semantic AST artifact çapraz referans kontrolleriyle VERIFIED oldu. Exact source/test head `e9f6ca6e9c83d4bb1b05f2386fb103b8fa259e34`, CI [49408632289](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49408632289) 5/5 geçti. SEM-014 — cross-platform integration ve Semantic release gate — nihai dal başı `dba17bdc0eb58f9f3e035f38d85970701fa9d0aa` üzerinde CI [49411395928](https://github.com/benimprojem/OMNI-CORE-v2-NEXUS-FLOW/actions/runs/49411395928) ile Windows, Ubuntu, macOS, ASan/UBSan ve Valgrind kontrollerinin tamamı (5/5) geçti. **Semantic aşaması kapatıldı.** OIR'a geçmeden önce `main` dalı `PROPOSED_LAYOUT.md` hedef yapısına göre düzenlenecek; `NFS Docs/` aynen korunacak, doğrulanmış eski/mükerrer/build dosyaları `temp/` altına taşınacak ve ardından geliştirme dalındaki çalışmalar düzenlenmiş `main` ile eşitlenecek. Fonksiyon içi jump hedef adı Semantic'te denetlenir; CFG bağlantısı, lexical-scope ve lifetime doğrulaması OIR/MR-OIR-016 kapısında kalır. Ayrıntılar [Semantic Completion Plan](SEMANTIC_COMPLETION_PLAN.md) ve [SEM-011 Catch Binding](docs/SEM-011-CATCH-BINDING.md) ile [SEM-011 Nexus Constructs](docs/SEM-011-NEXUS-CONSTRUCTS.md) içinde tutulur.

**Uygulama kararı:** Bu çalışma dalında tek etkin derleyici uygulaması C dilindedir. Kaynak kodu, build sistemi ve testler C tabanlıdır. OmniCore; Windows, Linux ve macOS için, seçilebilir CPU mimarisi ve isteğe bağlı CPU yetenekleriyle hedef üretmeyi amaçlar. Açık hedef seçilmezse host OS + host architecture varsayılan alınır. Gerçek platform desteği ilgili backend ve testlerle doğrulanır.

---

## Burada Bir dilin ve o dile ait bir Derleyicinin tam tasarım planları bulunmaktadadır. Umarım bu bilgiler kendi dil ve derleyicilerini tasarlayan kişiler için öğretici ve bilgilendirici olur. Eğer buradaki bilgiler içerisinde herhangi bir öneriniz veya eleştiriniz var ise paylaşmaktan çekinmeyin.
---

## Nexus Flow dil belgeleri

Yeni, baştan düzenlenen dil referansı: [NEXUS FLOW — Language Reference Manual](NEXUS-FLOW-REFERENCE.md).

Bu manuel yalnızca Nexus Flow kaynak dilinin sözdizimini ve dil seviyesindeki kullanım kurallarını kapsar. Her bölüm; kurallar, kapsam, örnekler, geçersiz kullanımlar, hata/uyarı açıklamaları ve özellik olgunluk durumuyla birlikte yazılacaktır. Tasarım aşamasındaki veya kısmen tanımlı konular açıkça işaretlenecektir.

Önceki kapsamlı belge, yeni manuel tamamlanana kadar değiştirilmeden eski referans olarak korunur: [Eski Syntax Reference](docs/language/syntax-reference.md).

Bu README proje tanımı, OCC mimarisi, geliştirme durumu ve yol haritası için kullanılır. Dil referansı burada kopya olarak tutulmaz.

Compiler geliştirme sırası AST → Parser → Lexer → Semantic → OIR → Verifier olarak korunur. Codegen, önceki aşamaların gereksinimleri ve doğrulamaları kapanmadan genişletilmez.
