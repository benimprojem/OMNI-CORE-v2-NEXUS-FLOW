# NEXUS FLOW — Syntax Reference Guide

**Language:** NEXUS Flow  
**Compiler project:** OMNI-CORE Compiler (OCC)  
**Document type:** Language syntax and semantics reference  
**Version:** 1.1 (gama; canonical reference reconciled with the active C compiler branch)

> Bu belge NEXUS Flow dilinin normatif sözdizimi ve dil-semantik başvuru kaynağıdır. Derleyici mimarisi, modül sorumlulukları ve geliştirme durumu kök [README](../../README.md) ile OCC ilerleme belgelerinde tutulur.
>
> **Olgunluk notu:** Dil tasarımında tanımlanmış olmak, özelliğin Lexer, Parser, AST, Semantic ve OIR katmanlarında uygulandığı anlamına gelmez. Mevcut uygulama sınırları ve açık semantik kararlar açıkça belirtilir. Kod örnekleri tek başına uygulama garantisi değildir.
>
> **Normatif konum:** Bu dosya OCC deposundaki tek normatif Nexus Flow syntax referansıdır. Derleyici uygulama durumu ve açık işler `OCC_PIPELINE_PROGRESS.md` ile AST/syntax matrisinde izlenir.
>
> Dil özelliklerinin diğer dillerle karşılaştırması ve eksik özellik envanteri için [NEXUS-FLOW-LANGUAGE-COMPARISON.md](NEXUS-FLOW-LANGUAGE-COMPARISON.md) belgesine bakın.

---

## Bölüm 1. TASARIM FELSEFESİ: MİNİMALİZM VE AKIŞ

1.  **Handler-Oriented (Masa):** Değişkenler sadece veri değil, birer "istasyon" (Handler) olarak görülür. `(h)` boşsa veri akar, doluysa kilitlenir.
2.  **Deterministik Bellek:** `area` ve `zone`, OS bağımsız mantıksal bellek alanlarını ifade eder. Fiziksel bellek/cache eşlemesi hedef topolojisine bırakılır; sahiplik (Ownership) ayrıca tanımlanır.

### 1.1 `area` ve `zone` bellek alanları

- `area`: çekirdeğe veya çekirdek grubuna yakın/yerel bellek alanı niyeti.
- `zone`: birden fazla çekirdeğin erişebildiği daha geniş paylaşım alanı niyeti.
- Bunlar doğrudan L1/L2 ve L3/L4 garantisi değildir. Cache paylaşım topolojisi işlemciye göre değiştiğinden fiziksel eşleme target/runtime katmanında yapılır.
- Bare-metal/OS bağımsız hedeflerde özel runtime; OS üzerinde çalışan hedeflerde OS adapter aynı dil kontratını uygular.
- Hangi fiziksel havuzdan tahsis yapılacağını seçen yerleşim politikası henüz tasarım aşamasındadır; mevcut sözdizimine yeni bir ayar eklenmiş değildir.

Ayrıntı ve açık kararlar: [AREA_ZONE_MEMORY_MODEL.md](../../AREA_ZONE_MEMORY_MODEL.md).

---

---

## Bölüm 2. TANIMLAYICILAR VE TİPLEME SİSTEMİ**

###  2.1 Identifiers (Niyet Belirleyiciler)**
---
| Önek | Adı | Açıklama |
| --- | --- | --- |
| `v:` | **VAR** | Değiştirilebilir değişken. Sahiplik son bloktadır. |
| `c:` | **CONST** | Derleme anı sabitleri (Değiştirilemez). |
| `m:` | **MUST** | Normal değer bildirimi; initializer zorunludur ve bağlama değiştirilemez. Modül yüklemez. |
||||
| `nt:`| **NewType**| Tip takma adları (Typedef-like). |
||||
| `r:` | **RESERVE**| Gelecekteki kullanımlar için ayrılmış. |
| `t:` | **RESERVE**| Gelecekteki kullanımlar için ayrılmış. |
| `o:` | **RESERVE**| Gelecekteki kullanımlar için ayrılmış. |
||||
| `*`  | **Pointer**| Ham bellek adresi. |
| `**` | **P2P** | Pointer to Pointer. |
| `&`  | **Ref** | Bellek referansı. |
| `&&` | **RESERVE** | Referansın referansı için henüz tanımlı değildir; kullanılmaz. |

 > `&&T` mevcut Nexus Flow type syntax'ında tanımlı değildir ve reserved kabul edilir. `**T`, pointer katmanlarının iç içe geçmesini ifade eder; `&T` referans türüdür.
 > Pointer/reference türleri `*T`, `**T` ve `&T` biçimlerinde Parser tarafından local variable, function parameter, return type ve `nt:` hedef tipi bağlamlarında kabul edilir. SemanticResult bunları katman başına ayrı type ID ve `base_type_id` ilişkisiyle temsil eder; `**T` iki Pointer kaydı, `&T` Reference kaydı üretir. Bu yapısal kayıt pointer validity, mutability, nullability, aliasing ve borrow/lifetime kurallarının tamamlandığı anlamına gelmez.

### 2.1.1 Pointer ve Referans Modeli

Nexus Flow iki ayrı bellek erişim katmanı kullanır:

1. **Raw pointer (`*T`, `**T`)** — C benzeri düşük seviyeli adres erişimi. Otomatik null, bounds, aliasing veya lifetime garantisi vermez. Güvenli referans kurallarını sağlamaz; bu yüzden yalnızca açıkça yönetilen düşük seviyeli kod için düşünülmelidir.
2. **Safe reference (`&T`, `&mut T`)** — Derleyicinin sahiplik, erişim çakışması ve yaşam süresi kurallarıyla denetlemesi gereken referans. `&T` paylaşımlı/değiştirilemez; `&mut T` tekil/değiştirilebilir erişimdir.

#### Tür ve erişim tablosu

| Yazım | Kategori | Anlam | Hedefe yazma | Güvenlik durumu |
|---|---|---|---|---|
| `*T` | Raw pointer | Bir ham adres üzerinden `T` nesnesine erişim | Raw pointer kurallarına göre mümkün | Otomatik null/lifetime/bounds/alias garantisi yok |
| `**T` | Raw pointer katmanı | Pointer'a işaret eden pointer (`*(*T)`) | Her katman ayrı dereference edilir | Her katmanda raw pointer riskleri geçerli |
| `&T` | Shared reference | `T` nesnesine paylaşımlı, salt-okunur erişim | Hayır | Borrow/lifetime/alias kontrolleri zorunlu; kaynak ömrünü aşamaz |
| `&mut T` | Exclusive reference | `T` nesnesine tekil, değiştirilebilir erişim | Evet | Aynı anda başka shared/exclusive erişim ve owner üzerinden erişim yasak |

#### Kurallar

- **Raw pointer başlatma/nullability:** Yerel `*T` / `**T` binding'i ilk kullanımdan önce uyumlu pointer değeriyle atanmalıdır; global/static raw pointer C benzeri zero-init ile `null` başlatılır. `null` ayrı literal tipidir ve yalnızca raw pointer hedeflerine atanabilir/geçirilebilir; `&T` / `&mut T` non-null safe reference türleridir ve `null` kabul etmez. Raw pointer nullable kalır: Semantic, pointer'ın null olmadığını, hedefinin yaşadığını, bounds veya aliasing güvenliğini garanti etmez. Dereference, bu düşük seviyeli riskleri programın üstlendiği bir işlemdir.
- Raw pointer ile safe reference aynı tür değildir; `*T` otomatik olarak `&T`'ye dönüşmez ve tersi de geçerli değildir.
- Raw pointer dereference işlemi unary `*` ile yapılır. `**p`, iki pointer katmanını art arda açar. `*integer` gibi pointer olmayan operandlar Semantic hatasıdır.
- **Use-after-release / dangling allocation pointer:** `area()`/`zone()` ile ayrılmış belleğin yaşam süresi `free()` ile sona erdiğinde veya `?;` / `}?;` Halt etkin yürütme bağlamındaki tüm sahiplikleri temizlediğinde, ilgili allocation/kaynak ve ondan türetilen bütün alias/projection pointer'ları geçersiz olur. Bu kural serbest bırakma nedeninden bağımsızdır: `free()`, Halt cleanup veya eşdeğer bir close/release işlemi kaynağı sonlandırdıysa eski handle/pointer tekrar kullanılamaz. Aynı adres daha sonra başka allocation (ör. password buffer) için yeniden kullanılsa bile eski pointer yeni allocation'a erişemez. Derleyici, sonlandırıldığı bilinen kaynağın sonraki her okuma/yazma/dereference/borrow kullanımında açık Semantic hata üretmelidir; kontrol akışı birleşiminde olası yollardan herhangi birinde kaynak serbest bırakılmışsa güvenli kullanım kanıtlanana kadar erişim reddedilir. Semantic/Runtime allocation identity ve lifetime generation ile bunu takip etmeli; kökeni veya canlılığı kanıtlanamayan pointer erişimini güvenli tarafta reddetmelidir. Bu güvenlik sözleşmesi normatiftir; allocation provenance + alias invalidation implementasyonu SEM-005 kapsamında henüz doğrulanmamıştır.

- Raw pointer hedefi tür uyumluysa atanabilir ve bileşik atama alabilir. Bu kabul, pointer'ın geçerli veya güvenli olduğunu kanıtlamaz.
- `&T` paylaşımlı referansları birden fazla bulunabilir; aktif shared borrow varken owner üzerinden yazma yapılamaz.
- `&mut T` tekil borrow'dur. Aktif olduğu sürece başka shared/mutable borrow oluşturulamaz ve owner üzerinden doğrudan okuma/yazma yapılamaz.
- Borrow kaynağının yaşam süresi referansın kullanılabildiği süreden kısa olamaz. Yerel değişkene ait referans blok dışına kaçamaz; fonksiyondan döndürülen referansın kaynağı çağrı sonrasında yaşamaya devam etmelidir.
- Derleyici referansın kaynağını veya yaşam süresini kanıtlayamıyorsa safe reference oluşturmayı reddetmelidir. Raw pointer bu kontrolleri atlamak için örtük bir dönüşüm değildir.
- Raw pointer için nullability, pointer arithmetic, explicit unsafe-region syntax ve target ABI kuralları ayrıca tanımlanacaktır; bu başlıklar mevcut sözleşmede tamamlanmış değildir.

#### Raw pointer kullanımı — mevcut sözdizimi

```nxf
v:single!*i32;
v:double!**i32;
v:value!i32 = *single;
v:inner!*i32 = *double;
v:deep_value!i32 = **double;
*single = 42;
```

- `*single` bir pointer katmanını, `**double` iki katmanı dereference eder.
- `*single = 42` hedef `i32` ise geçerlidir; `*single = "text"` tür uyuşmazlığıdır.
- `*r = value` ve `*r += value` gibi yazmalar `&T` shared reference için reddedilir. Aynı hedefe raw `*T` üzerinden yazma mevcut Semantic sözleşmesinde kabul edilebilir.
- `a * b` binary çarpma, `*p` unary dereference'tir; Parser bunları konumlarına göre ayırır.

#### Safe borrow kullanımı — onaylanmış dil tasarımı

Borrow oluşturma ifadelerinin normatif biçimi:

```nxf
v:value!i32 = 10;
&r!i32 = &value;                 # shared, salt-okunur borrow
&s!i32 = &value;                 # ikinci shared borrow serbest

&mut editable!i32 = &mut value;  # tekil mutable borrow
# editable aktifken value veya başka bir reference üzerinden erişim yasak
```

Paylaşımlı bir safe reference üzerinden dereference edip yeniden borrow oluşturulabilir:

```nxf
v:owner!i32 = 10;
&r!i32 = &owner;
&s!i32 = &*r; # aynı hedefe yeni shared reborrow
```

- `&*r`, yalnızca kaynağı Semantic tarafından izlenen `&T` shared reference olduğunda kabul edilir; yeni referans aynı owner/projection kökenini korur.
- `&*p` biçiminde raw pointer dereference sonucundan safe reference üretilemez; raw pointer güvenli provenance/lifetime garantisi sağlamaz.
- `&*r` üzerinden `&mut T` üretimi ve `&mut T` kaynağından shared reborrow mevcut uygulamada reddedilir. Bunlar SEM-005 kapsamındaki ayrı eksiklerdir.

##### Mutable parent reborrow — desteklenen Semantic davranışı

Mutable bir safe reference üzerinden yeni bir mutable reference oluşturmak için dereference edilmiş parent veya onun bir member projection'ı kullanılır. Child'ın ömrü parent'ın ömrü içinde kalmalıdır. Parent, child'ın aktif scope'u boyunca doğrudan okunamaz, yazılamaz, yeniden borrow edilemez veya başka bir çağrıya geçirilemez. Child sona erince parent yeniden kullanılabilir.

```nxf
v:owner!i32 = 10;
&mut parent!i32 = &mut owner;

{
    &mut child!i32 = &mut *parent;
    *child = 20;
    # *parent = 30;  # Child aktifken parent erişimi yasak
}

*parent = 40; # Child scope sona erdi; parent yeniden etkin

struct:Pair { v:left!i32, v:right!i32 }
v:pair!Pair;
&mut pair_ref!Pair = &mut pair;
{
    &mut left_ref!i32 = &mut pair_ref.left;
    *left_ref = 50;
}
pair_ref.right = 60;
```

Kurallar:
- Child referans parent'ın referans verdiği aynı owner/projection yoluna bağlıdır; parent'ın kökeni child'a aktarılır ve projection suffix'i owner yoluna eklenir.
- Child oluşturulurken parent'ın mutable borrow'u child tarafından geçici olarak devralınır (suspend). Bu sürede parent identifier/member/index erişimi, reassignment, move/relocate, call argümanı olarak geçirme ve yeniden borrow girişimleri fail-closed reddedilir.
- Child scope kapanışında child borrow kaldırılır ve parent borrow yeniden etkinleştirilir (resume). Parent'ın scope'u child'dan kısa olamaz.
- İç içe mutable reborrow'lar parent → child → grandchild biçiminde zincirlenebilir; yalnızca en içte aktif child kullanılabilir. Her child kapanışında bir üst parent yeniden etkinleşir.
- Mutable parent-child ilişkileri control-flow snapshot'larında korunur. if/els, select/default ve scan/else yollarında mutable origin, parent identity ve projection path aynı olmalıdır; farklı graph'lar birleştirilmez ve Semantic hatası üretilir.
- Loop gövdesindeki child, her iteration scope'u kapandığında serbest bırakılmalıdır. Back-edge üzerinde kalıcı child ilişkisi değişikliği güvenli biçimde birleştirilemiyorsa reddedilir.
- Owner üzerinden parent'ın dışındaki kanıtlanmış disjoint projection erişimi devam edebilir; parent binding'in kendisi child aktifken askıdadır.
- Uygulama, tek ve izlenebilir exclusive origin gerektirir. Unknown veya branched provenance fail-closed reddedilir. `&mut T` kaynağından shared reborrow henüz desteklenmez.

**Uygulama durumu:** C Semantic katmanında doğrudan `&mut *parent`, member projection reborrow, nested parent-child cleanup, control-flow graph eşitliği ve temel OOM hata yayılımı uygulanmış ve test edilmiştir. SEM-005 henüz tamamlanmamıştır: snapshot restore başarısızlığında tam rollback eşitliği, select/scan/loop için daha geniş lifecycle matrisi, index/member karışık ve dinamik projection testleri, erken dönüş/dangling-origin kontrolleri açık kalır. Bu nedenle OIR aşamasına geçilmez.

Dizi elemanına referans vermek için indeks doğrudan borrow operandının parçasıdır:

```nxf
v:refs[4]!i32 = [10, 20, 30, 40];
&fourth!i32 = &refs[3];         # refs dizisinin dördüncü elemanına referans
&mut first!i32 = &mut refs[0];  # farklı sabit indeks; çakışmayan projection
```

- `&refs[3]` bir **dizi elemanına** referans verir; hedef türü elemanın türüdür (bildirimde `&fourth!i32` gibi).
- `&refs` ise dizinin tamamına referans verme girişimidir ve farklı bir hedef türü (`&i32[4]` benzeri array-reference) gerektirir; bu sözdizimi bu bölümde tanımlı değildir.
- Sabit ve farklı indeksler ayrı borrow projection'larıdır. Dinamik indeksin hangi elemana karşılık geldiği kanıtlanamıyorsa çakışma denetimi muhafazakâr davranır.

| İşlem | **&T** shared borrow | **&mut T** exclusive borrow |
|---|---|---|
| Aynı veya çakışan projection için ikinci borrow | Shared/shared izinli | Çakışan ikinci borrow yasak |
| Birbirinden bağımsız struct alanları | Shared/shared izinli | Ayrı alanlara ayrı mutable borrow izinli |
| Farklı sabit array indeksleri | Shared/shared izinli | Farklı sabit indekslere ayrı mutable borrow izinli |
| Kaynak/projection üzerinden doğrudan okuma | İzinli; çakışan exclusive borrow varsa yasak | Çakışan borrow süresince yasak |
| Kaynak/projection üzerinden doğrudan yazma | Çakışan shared veya exclusive borrow süresince yasak | Çakışan borrow süresince yasak |
| Referans üzerinden okuma | İzinli | İzinli |
| Referans üzerinden yazma | Yasak | İzinli |
| Borrow kaynağının scope dışına taşınması | Yasak | Yasak |

#### Projection (alan/eleman) bazlı borrow kuralları

Borrow takibi yalnızca değişkenin tamamına göre değil, bilinen lvalue erişim yoluna göre yapılır. Yol, kök değişkene göre sıralı alan ve indeks adımlarından oluşur:

- Kök değişken: boş yol (""), yani tüm nesne.
- Struct alanı: **.field**; iç içe alanlar birleştirilir (ör. **.position.x**).
- Sabit array indeksi: **[N]**; farklı sabit indeksler bağımsız kabul edilir.
- Çalışma zamanında belirlenen indeks: **[*]**; tüm indekslerle çakışır.
- Union alanı: **.\***; aynı union içindeki tüm üyeler aynı depolamayı paylaştığı için üyeler birbirleriyle çakışır.
- Kök veya ortak üst yol, altındaki bütün yollarla çakışır. Örneğin **.position**, **.position.x** ile çakışır; **.position.x** ve **.position.y** ise ayrı struct alanlarıdır.
- Raw-pointer dereference veya kökü güvenilir biçimde belirlenemeyen hesaplanmış lvalue için yol bilinmez. Güvenli tarafta kalmak için bilinmeyen provenance çakışıyor kabul edilir; böyle bir ifade güvenli borrow kaynağı olarak kabul edilmez.

Struct alanları ve sabit indeksler için örnek:

~~~nxf
struct: Point { v:x!i32, v:y!i32 }
f:main() {
    v:point!Point;
    &mut x_ref!i32 = &mut point.x;
    &mut y_ref!i32 = &mut point.y; # Ayrı struct alanları: izinli
    # &mut again!i32 = &mut point.x; # Aynı alan: çakışma hatası

    v:items[3]!i32 = [10, 20, 30];
    &mut first!i32 = &mut items[0];
    &mut second!i32 = &mut items[1]; # Farklı sabit indeks: izinli
    # &mut dynamic!i32 = &mut items[index]; # Dinamik indeks: mevcut borrow ile çakışabilir
}
~~~

Union ve iç içe aggregate örneği:

~~~nxf
union: Bits { v:word!i32, v:octet!u8 }
struct: Container { v:value!Bits, v:guard!i32 }

f:main() {
    v:data!Container;
    &mut word_ref!i32 = &mut data.value.word;
    # &mut octet_ref!u8 = &mut data.value.octet; # Union ortak depolaması: çakışma
    &mut guard_ref!i32 = &mut data.guard; # Kardeş struct alanı: bağımsız
}
~~~

Bu ayrım, bellekte gerçek bir fiziksel ayrıştırma veya runtime bounds garantisi değildir. Sabit indeks ayrımı yalnızca Semantic'in bildiği sabit indeksler için geçerlidir; dinamik indeksler ve bilinmeyen pointer kökenleri konservatif değerlendirilir. Union üyeleri için aktif üye takibi yapılmaz; borrow güvenliği açısından tüm üyeler aynı storage projection kabul edilir.

**Projection yazma sınırı (regresyonla doğrulanan):** Aktif `&mut` borrow ile çakışan owner/projection yoluna doğrudan yazma reddedilir. Borrow edilen alanın kardeş struct alanına yazma ve farklı sabit array indeksine yazma, yolların ayrık olduğu kanıtlanıyorsa kabul edilir. Inline array içindeki struct alanlarında da aynı hassasiyet geçerlidir: `items[0].left` borrow edilmişken `items[0].left` yazımı reddedilir, `items[0].right` ve `items[1].left` yazımları kabul edilir. Dinamik indeksler ayrık oldukları kanıtlanamadığından konservatif çakışma kuralını izler. Bu davranış, test commit `12929a276b9bc77d00bb452988f25a78dabfa21c` ile eklenen regresyon testleri ve CI ile doğrulanmıştır.


#### Aggregate alanlarında safe reference sınırı

Mevcut Semantic, struct/union alanlarında doğrudan **&T** veya **&mut T** saklanmasına izin vermez. Bu kural NewType referans takma adları ve içinde safe reference alanı bulunan iç içe struct/union türleri için de geçerlidir. Alan seviyesinde owner/projection/lifetime metadata'sı ve aggregate kopyalama/taşıma kuralları henüz tanımlı olmadığından bu tür bildirimler açık hata ve öneriyle reddedilir. Referansı şimdilik yerel bir **&reference!T** veya **&mut reference!T** binding'inde tutun. Bu sınır raw pointer alanlarına otomatik güvenlik sağlamaz; raw pointer ayrı, denetlenmeyen düşük seviyeli erişim sözleşmesidir.

#### Fonksiyon çağrısı ve geçici borrow

Fonksiyon argümanında doğrudan oluşturulan **&owner** / **&mut owner** borrow'u çağrı süresi boyunca geçici kabul edilir. Semantic bu borrow'u:
1. Owner üzerindeki hâlihazırda etkin referanslarla,
2. Aynı çağrının daha önce kontrol edilmiş argümanlarıyla
karşılaştırır. Shared/shared çakışmasına izin verilir; shared/exclusive ve exclusive/exclusive çakışmaları reddedilir. Birbirinden bağımsız alan veya sabit indeks borrow'ları aynı çağrıda birlikte kullanılabilir. Geçici borrow çağrı kontrolü tamamlandıktan sonra bırakılır.

~~~nxf
f:edit(a!&muti32, b!&muti32) {}
f:main() {
    struct: Point { v:x!i32, v:y!i32 }
    v:point!Point;
    edit(&mut point.x, &mut point.y); # İzinli
    # edit(&mut point.x, &mut point.x); # Çakışma hatası
}
~~~

#### Reference parameter kökeni ve scope kaçışı

Bir fonksiyonun **&T** parametresi, çağıranın sağladığı referansın yaşam süresi kökenini taşır. Bu köken, aynı fonksiyon içindeki shared-reference yerel alias'larına ve desteklenen bir çağrının aynı reference parametresini döndürmesiyle oluşan sonuç binding'ine aktarılır.

- Parametreden türetilen shared reference, yalnızca kaynak parametrenin yaşam süresini aşmayan bir scope içinde tutulabilir.
- Parametre kökenli referansı global veya kaynak parametreden daha uzun ömürlü bir outer-scope binding'e kopyalamak Semantic hatasıdır. Tanı kaynak referansı, hedef binding'i ve scope kaçışını bildirir; öneri referansı yerel scope'ta tutmayı söyler.
- Fonksiyon dönüş kökeni analizi, aynı reference parametresinin doğrudan döndürüldüğü desteklenen yolları tanır. Yerel alias üzerinden dönüş henüz call-return analizinde eşleştirilmediğinden fail-closed reddedilir.
- Global/static ömürlü bir reference binding doğrudan döndürülebilir. Bilinmeyen veya tutarsız köken kabul edilmez.
- Mutable reference kopyalanamaz. Kökeni izlenemeyen mutable parameter alias'ını başka bir çağrı üzerinden çoğaltmak desteklenmez; doğrudan **&mut owner** argümanları ve desteklenen return-origin yolları ayrı olarak denetlenir.

Bu kurallar, parametre referansının geçerli bir çağrı içinde kullanılmasını engellemez; yalnızca referansın onu sağlayan kaynağın ömrünü aşmasını engeller.

#### Borrow çakışması tanıları

Çakışma tanısı istenen owner ve projection yolunu, etkin referansın adını/türünü ve onun yolunu bildirir. Öneri; ilgili referansın scope'unu bitirmeyi veya geçerli başka bir owner'a yeniden bağlamayı söyler. Ayrı struct alanları ve farklı sabit indeksler bağımsız olabilir; dinamik indeks ve bilinmeyen pointer kökeni konservatif değerlendirilir. Hata konumu, borrow ifadesinin kaynak konumundan alınır.

**Uygulama durumu:** **\*T**, **\*\*T**, **&T** ve **&mut T** tür yazımları ile **&value** / **&mut value** borrow ifadeleri Parser/AST tarafından üretilir; mutable-reference AST flag'i codec round-trip içinde korunur. Semantic lvalue ve const-owner kontrollerini; alan/indeks projection yollarını; shared/exclusive çakışmalarını; owner üzerinden projection-aware erişimi; reference reassignment ve lexical owner lifetime kontrollerini uygular. Struct alanları, sabit/dinamik array indeksleri, union üyeleri, iç içe union yolları ve fonksiyon çağrısı geçici borrow'ları regresyon testleriyle doğrulanmıştır. Struct/union alanlarında safe reference saklanması, NewType takma adları ve iç içe aggregate'ler dahil, provenance/lifetime takibi tamamlanana kadar fail-closed olarak reddedilir. Doğrudan isimle çağrılan fonksiyonlarda ve Group instance method'larında, desteklenen bütün return yollarının aynı reference parametresini döndürdüğü kanıtlanırsa çağrı argümanının owner/borrow kökeni yeni reference binding'ine aktarılır; positional/named eşleme ve örtük **self** dışlama kuralları test edilmiştir. Bilinmeyen veya tutarsız return kökenleri fail-closed davranır. Bu kapsam fonksiyon değerleri üzerinden çağrıyı ve aggregate içinde saklanan reference kökenlerini kapsamaz. Raw-pointer alias/provenance analizi, explicit lifetime annotation, nullability ve target ABI açık olduğundan pointer/reference Semantic tamamlanmış sayılmaz.

---

###  2.2 Tipler **

- v:x = 100;        # default i32
- v:x!u8 = 100;     # u8 zorlama


- **Hard-Lock (`!`):** `v:sayi!u64 = 50`. Veri "50" 8 bit olsa bile 64-bit yer ayrılır.
- **Integer literal geniş aralığı (ertelendi):** `i128`/`u128` türleri tanımlı olsa da, 64-bit signed evaluator'ın ötesindeki literal aralık doğrulaması şimdilik uygulanmaz. `INT64_MAX` üstü pozitif literal ve `INT64_MIN` altı negatif literal için 128-bit range garantisi verilmez; büyük literal kullanımı, desteklenen bir typed/cast yolu üzerinden doğrulanmadıkça Semantic tarafından kabul edilmiş sayılmamalıdır. Bu özellik ileride portable integer kütüphanesiyle (128-bit ve gerekirse 256-bit) ele alınacaktır. `f128`/`d128` literal genişletmesi de bu aşamada kapsam dışıdır.

**Desteklenen temel tipler (C compiler branch):** `bit`, `byte`, `char`, `rune`, `bool`, `str`, `i8`, `i16`, `i32`, `i64`, `i128`, `u8`, `u16`, `u32`, `u64`, `u128`, `f32`, `f64`, `f128`, `d32`, `d64`, `d128`. `d32`, `d64` ve `d128` Decimal (ondalık) numeric tipleridir; 128-bit integer/floating/decimal tipleri de Semantic type resolution ve ilgili numeric kontrollerinde desteklenir. `Vec2`, `Vec3`, `Vec4`, `map`, `array`, `any` ve `void` kendi tür/aggregate kurallarıyla ayrıca tanımlanır. `hex` bir storage type değildir; hexadecimal numeric literal yazımı `0x` önekiyle yapılır (ör. `0x2A`).

**Implicit function type variable (`t`):** `t` is a type placeholder used in function parameter and return type positions. This is distinct from the declaration prefix `t:`, which remains reserved. Repeated standalone `t` parameter types in one function signature share one call-site type binding: the first corresponding argument infers the type, and later `t` arguments must be compatible with it. A `t` return type is inferred from the argument corresponding to the first `t` parameter (including named arguments).

```nxf
f:identity(value!t)!t { ret value; }
f:sum(a!t,b!t)!t { ret a + b; }

f:main() {
    v:number!i32 = identity(7);
    v:total!i32 = sum(2, 3);
    # sum(2, "wrong") is a Semantic type error: both parameters share t.
}
```

Current implementation covers standalone `t` parameter unification and return inference, including nested raw-pointer/reference forms (`*t`, `&t`) and nested callback parameter/return signatures. Repeated `t` occurrences unify within the same function signature. Generic aggregate element forms remain outside this contract.

### String, Char ve Rune sözleşmesi

| Tür | Normatif anlam | Temsil |
|---|---|---|
| `str` | UTF-8 metin dizisi | Açık byte length ile taşınan byte sequence |
| `char` | Tek ham byte | 0–255 aralığında bir byte |
| `rune` | Tek Unicode scalar value | U+0000–U+D7FF veya U+E000–U+10FFFF |

- `char`, Unicode karakteri anlamına gelmez. UTF-8 çok-byte kaynak karakteri doğrudan tek bir `char` literal'ı olamaz.
- `rune`, tek Unicode scalar value temsil eder; UTF-16 surrogate aralığı U+D800–U+DFFF geçersizdir.
- `str` uzunluğu byte cinsindendir. Unicode scalar sayısı ve grapheme sayısı ayrı işlemlerdir; bu üç ölçü birbirinin yerine kullanılamaz.
- Embedded NUL geçerli string verisidir. Mantıksal uzunluk her zaman açık byte length alanıdır; `strlen` bu uzunluğun yerine geçmez.
- Kaynak dosyasının tamamı UTF-8 olmalıdır. Kontrol; kod, string/char literal, yorum ve Lexer'ın yok saydığı diğer kaynak byte'larını kapsar. Malformed, overlong, surrogate, out-of-range ve kesilmiş sequence'ler reddedilir.
- C API sınırlarında UTF-8 pointer + explicit byte length kullanılır. NUL-terminated C string yalnızca ayrıca tanımlanmış interoperability sınırında kullanılabilir.
- Rune literal biçimi `r'…'` şeklindedir ve tam bir Unicode scalar value taşımalıdır. Ham UTF-8 scalar veya `\u{H...}` escape kullanılabilir; escape 1–6 hexadecimal digit içerir. Surrogate ve U+10FFFF üzerindeki değerler reddedilir. `str` içinde `\u{...}` aynı scalar'ı UTF-8 byte dizisine kodlar. `char` byte tabanlı kalır ve `\u{...}` kabul etmez.

**Geçerli string / char / rune örnekleri:**

```nexus
v:greeting!str = "Merhaba, dünya";
v:empty!str = "";
v:embedded_nul!str = "A\0B";
v:escaped!str = "Satır 1\nSatır 2";
v:turkish_letter!str = "\xC3\xA7"; # UTF-8: ç
v:letter!char = 'A';
v:newline!char = '\n';
v:zero_byte!char = '\0';
v:last_byte!char = '\xFF'; # char değeri 255
v:ascii_rune!rune = r'A';
v:turkish_rune!rune = r'ç';
v:emoji!rune = r'\u{1F642}';
v:unicode_text!str = "Merhaba \u{1F642}";
```

**Geçersiz veya desteklenmeyen örnekler:**

```nexus
v:multi_byte!char = 'ç';       # UTF-8 karakteri iki byte: char olamaz
v:two_bytes!char = 'AB';       # char tam bir decoded byte olmalı
v:bad_string!str = "\xC3"; # tek başına geçersiz UTF-8 byte dizisi
v:unknown_escape!str = "\q"; # tanımsız escape
v:surrogate!rune = r'\u{D800}'; # surrogate scalar değildir
v:too_large!rune = r'\u{110000}'; # U+10FFFF üzeri geçersiz
v:empty_rune!rune = r'';       # tam bir scalar gerekir
v:multi_rune!rune = r'AB';    # birden fazla scalar olamaz
v:bad_unicode!str = "\u{}"; # en az bir hex digit gerekir
```

Notlar:
- `'\xFF'` geçerli bir tek-byte `char` değeridir; `"\xFF"` ise geçerli UTF-8 oluşturmadığı için reddedilir.
- `"\xC3\xA7"` geçerlidir; iki byte birlikte UTF-8 `ç` karakterini oluşturur.
- String byte length, Unicode scalar count ve grapheme count farklıdır. `str[index]` byte-indexing yapar ve tek `byte` döndürür; Unicode karakteri veya kelime seçmez. Negatif olmayan compile-time integer constant index kabul edilir; runtime index `u8`, `u16`, `u32`, `u64` veya `u128` olmalıdır (aynı temel türe sahip NewType dahil). Runtime signed integer ve `any` index reddedilir. `str[start..end]` slice syntax'ı bu sözleşmede tanımlı değildir; karakter/rune ve substring seçimi ayrı API/syntax tasarımı gerektirir.
- `r'…'` bir rune literal'ıdır ve tam bir Unicode scalar value içerir. `r'ç'` iki UTF-8 byte'ı taşısa da tek scalar'dır; `r'\u{1F642}'` U+1F642 değerini üretir. `\u{...}` string içinde UTF-8 byte'larına kodlanır.

**Uygulama durumu:** Lexer `TOKEN_RUNE` ile `r'…'` literal'ını tanır. Parser rune scalar değerini AST `rune_value` alanına yazar; `\u{...}` escape'ini string için UTF-8 byte dizisine, rune için scalar değerine çözer. Semantic rune aralığını ve UTF-8 payload eşleşmesini doğrular. Rune scalar/Unicode escape, char/rune cast range ve string byte index/foreach regresyonlarının son tüm-platform CI doğrulaması bekleniyor. String/char decoded payload, explicit byte length, embedded NUL ve kaynak genelinde UTF-8 doğrulaması önceki CI run `49590637988` ile tüm beş işte başarılıdır. Semantic explicit char/rune-integer cast, byte indexing, byte foreach, known-literal bounds ve read-only string byte access uygular; runtime bounds/checked conversion OIR sözleşmesine bırakılmıştır.

Ayrıntılı uygulama kapısı: [String / Char / Rune implementation contract](STRING-CHAR-RUNE.md).

**Bit/byte temsil türleri (C compiler branch):** `bit` tek bitlik veri, `byte` ham 8-bit saklama birimidir. `bool` mantıksal doğruluk türü; `u8` ise aritmetik işaretsiz tamsayıdır. Aynı fiziksel genişlik, türlerin örtük olarak birbirine dönüştürülebileceği anlamına gelmez.

| Tür ailesi | Desteklenen yazımlar | Anlam |
|---|---|---|
| Tek bit | `bit` | Tek 0/1 veri biti |
| Ham byte | `byte` | 8-bit ham saklama birimi |
| Bit vektörü | `8bit`, `16bit`, `32bit`, `64bit`, `128bit` | N bitlik maske/flag vektörü |
| Byte bloğu | `1byte`, `2byte`, `4byte`, `8byte`, `16byte` | N byte ham veri bloğu |

Bu türler değişken bildiriminde açık tür işaretiyle yazılır; `!` tür adının parçası değil, zorlamanın işaretidir:

```nxf
v:enabled!bit = 1;
v:packet_type!byte = 0x2A;
v:flags!16bit = 0x0101;
v:header!4byte;
```

PC bellekleri byte adreslenebilir olduğundan tekil `bit` değeri bir byte'lık slot kullanır. Yalnız slotun bit 0 alanı değer taşır: `0x00` false, `0x01` true; bit 1–7 sıfır/rezervedir. Ayrı `bit` değişkenleri otomatik paketlenmez. Paketli alanlar `Nbit` ile ifade edilir.

Bit vektörleri LSB-first sıralanır: `flags[0]` ilk byte'ın bit 0'ı (maske `0x01`), `flags[7]` ilk byte'ın bit 7'si (maske `0x80`), `flags[8]` ikinci byte'ın bit 0'ıdır. Genel eşleme `byte_index = bit_index / 8`, `bit_offset = bit_index % 8` biçimindedir. Bu, bit vektörünün kanonik byte sıralamasıdır ve CPU integer endianness'inden bağımsızdır. `Nbit` saklama boyutu N/8 byte, `Nbyte` saklama boyutu N byte'tır. `sizeof(value)` byte cinsinden boyut döndürür.

`!Type` açık zorlamadır. Bit/byte hedeflerine sabit tamsayı atanırken değer hedef aralığına sığmalıdır; örneğin `1` → `bit`, `255` → `byte` veya `8bit` geçerlidir, `2` → `bit` ve `256` → `8bit` geçersizdir. Daha dar unsigned/bit temsil türünden daha geniş hedefe sıfır genişletme güvenlidir. Kanıtlanamayan dinamik daraltma sessizce kesilmez ve Semantic tarafından reddedilir. Başarılı dönüşümler SemanticResult/OIR metadata'sında açık dönüşüm olarak saklanır; bu kayıt tek başına runtime komutunun üretildiği anlamına gelmez.
**Oyun/Grafik:** `Vec2`, `Vec3`, `Vec4` (SIMD Destekli).

---

###  2.3 Değişkenler**  Veri çeşitleri
* Değişkenler
```
v:sayi = 100;   # i32
                    
v:liste = [1, 2, 3]; # listenin içindeki en büyük elemana göre tipi ayarlar.

# Derleme zamanı sabiti
c:PI = 3.14159;

# Normal, fakat yeniden atanamayan değer
m:runtime_limit = get_limit();

# Ondalık tam sayı literal
v:val = 10E3; # Scientific notation

# Üslü sayılar.
v:vall= 10^^15;

`c:` derleme zamanı sabitidir: initializer zorunludur ve yalnızca derleme zamanında belirlenebilen sabit ifadelerden oluşabilir. Literal'lar, sabit unary/binary işlemler, sabit array/tuple/struct literal'ları, sabit değer üzerinde cast ve daha önce tanımlanmış başka `c:` sabitlerine referans kullanılabilir. Fonksiyon çağrıları, mutable değişken okumaları ve `m:` değerleri `c:` initializer'ında kullanılamaz. `m:` ise normal bir değer bildirir: initializer çalışma zamanında değerlendirilebilir, değer okunabilir, ancak isim üzerinden sonradan yeniden atama veya güncelleme yapılamaz. `m:` türünü initializer ifadesinden çıkarır ve program/blok kapsamında kullanılabilir.

**Initializer name binding:** `v:`, `m:` and `c:` declarations resolve their initializer before the newly declared name becomes visible in its own initializer. A declaration cannot initialize itself by accidentally resolving its own new binding. When an inner block declares a name that shadows an outer binding, the initializer resolves the outer binding; the new binding becomes visible after initializer validation. A same-scope duplicate declaration remains an error. For `c:`, references to earlier compile-time constants are permitted, but self-reference is not. Program-scope declarations are visible to functions according to their declaration kind; block-local declarations are visible only in their lexical block and nested blocks. A declaration in an inner block may shadow an outer declaration, but two declarations with the same name in one lexical scope are rejected.

`use` modül/kaynak yükleme ve import işlemidir; `m:` dosya varlığı kontrolü veya dependency bildirimi değildir.

```nxf
use osmodule;
m:connection_limit = 8;
```

## Tip zorlama. '!' Eğer programcı zorlamak isterse:
v:pi!f64 = 3.1415; # '!' operatörüyle tip mühürlenir (Hard-lock).

loop(i, i < 100, i++) -> {
    v:sonuc = i * 2.5; 
    # Mixed integer/float promotion is intentionally rejected: Semantic does not infer cross-family conversions between integers, binary floats (f*), or decimals (d*). Use an explicit cast when conversion is intended.
}

f:hassas_toplam(a:!f64, b:!f64)!f64 {ret a + b }
# Burada, içeri giren her veriyi f64'e zorlar.

f:topla(a, b) {ret a + b }
# Kullanım: topla(5, 10) veya topla(a:5, b:10)

v:sonuc = topla(a:10, b:20);
```
	 
### 2.3.1 Literal ve Intrinsic Sözdizimi (Mevcut Lexer/Parser sınırı)

**Uygulanan literal kuralları:**

- Sayısal literal: şu an ondalık tam sayı ve ondalık kesir biçimleri desteklenir (ör. `12`, `3.14`).
- String literal çift tırnakla yazılır: `"metin"`.
- Karakter literal tek tırnakla yazılır: `'A'`.
- String içinde ters eğik çizgi (``) kendisinden sonraki karakterin kapanış tırnağı olarak yorumlanmasını engeller. Örneğin `"a\\\"b"` tek bir string tokenıdır.
- Karakter literalinde ters eğik çizgi, sonraki karakteri kaçışlı karakter olarak tüketir. Eksik literal veya EOF ile biten kaçış Lexer hatasıdır.
- Parser, string/char literal'larını decoded byte payload ve explicit byte length olarak aktarır; rune literal'ı scalar değeriyle AST'ye aktarılır. String/char escape kümesi `\\`, `\'`, `\"`, `\n`, `\r`, `\t`, `\0` ve tam iki haneli `\xHH` biçimleridir. String ve rune ayrıca `\u{H...}` (1–6 hex digit) kabul eder; Unicode scalar UTF-8'e kodlanır. Bilinmeyen/bozuk escape, surrogate ve U+10FFFF üzeri değer reddedilir. Char tam bir decoded byte olmalıdır.

**String byte indexing ve iteration:**

```nxf
v:text!str = "Türkçe 🌍";
v:first_byte!byte = text[0];
loop(v:item!byte in text) {
    # item UTF-8 byte değeridir; rune değildir.
}
```

- `len(text)` UTF-8 byte sayısını döndürür. `text[index]` sıfır tabanlı byte offset kullanır ve salt-okunur `byte` verir; byte üzerinden yazma UTF-8 bütünlüğünü korumak için reddedilir. Negatif index ve literal uzunluğu biliniyorsa byte sınırı dışındaki index Semantic'te reddedilir; runtime index OIR'da bellek erişiminden önce sınır kontrolünden geçmelidir.
- `loop(item in text)` byte byte ilerler; çok byte'lı UTF-8 karakter birden fazla iterasyon üretir.
- Rune/code point ve grapheme iteration bu core byte işlemlerinden ayrıdır; explicit String API tasarımına bırakılmıştır. String slicing için henüz normatif dönüş tipi/UTF-8 sınır kuralı yoktur.

**Char / Rune açık dönüşümleri:**

```nxf
v:code!u32 = cast('A', u32);             # char byte değeri
v:scalar!u32 = cast(r'🌍', u32);         # Unicode scalar değeri
v:letter!rune = cast('A', rune);         # U+0041
v:ascii!char = cast(r'\u{41}', char);    # yalnızca U+00FF'e kadar
```

- `char` ve `rune` örtük dönüştürülmez ve aritmetik promotion'a katılmaz. Dönüşüm `cast(value, type)` ile açık olmalıdır.
- `char` → integer unsigned byte değerini, `rune` → Unicode scalar sayısal değerini sağlar; hedef integer width/signedness ve normal explicit numeric narrowing kuralları geçerlidir.
- Integer → `char` checked conversion ile 0..255; integer → `rune` checked conversion ile geçerli Unicode scalar aralığıdır.
- `char` → `rune` aynı sayısal değeri korur. `rune` → `char` checked conversion olup yalnızca U+00FF ve altı için geçerlidir.
- Float ↔ `char`/`rune` dönüşümü bu sözleşmede yoktur. Derleme zamanında bilinen aralık hataları Semantic tarafından reddedilir. Runtime değeri için checked conversion gerekir; runtime hata temsili OIR aşamasında tanımlanacaktır.

**Intrinsic biçimleri:**

```nxf
v:converted = cast(value, i32);
panic("critical failure");
```

- `cast(value, type)`: İlk argüman kaynak ifade, ikinci argüman hedef tür adıdır. Semantic, numeric primitive türler ve `char`/`rune`/integer scalar türleri arasında tanımlı açık dönüşümlere ve uyumlu tür dönüşümlerine izin verir; ham pointer'a açık kaçış (`&T` → `*T`) ayrıca desteklenir. Numeric olmayan uyumsuz kategoriler (ör. `str` → `i32`) reddedilir. `any`/raw pointer'dan güvenli referans üretilemez; güvenli referans `any` içine cast edilerek provenance bilgisi kaybedilemez. Cast sonucu hedef türdür. Sayısal daraltma/kesme ve hedef mimariye özgü çalışma zamanı ayrıntıları OIR/backend sözleşmesinde ayrıca tanımlanacaktır.
- `panic("message")`: Mevcut Parser uygulamasında mesaj string literalidir. Değişken veya genel ifade mesajı henüz desteklenmiş kabul edilmez.

**Desteklenen sayısal yazımlar:** Ondalık tam sayı/ondalık kesir (`12`, `3.14`), hexadecimal (`0xFF`), binary (`0b1010`), octal (`0o17`), bilimsel gösterim (`10E3`, `1e-3`) ve rakam gruplama ayıracı (`1_000`, `1.5_25e-2`). Ayraç yalnızca iki geçerli rakam arasında kullanılabilir. Tür ekleri (`12u8`, `1.5f32`) desteklenmez ve tek bir `TOKEN_ERROR` ile reddedilir. Rolling delay için tanımlı `500ms` biçimi istisnadır: Lexer bunu `TOKEN_NUMBER` + `ms` identifier tokenlarına ayırır; birim Parser tarafından rolling metadata bağlamında tüketilir. `^^` sayısal literal biçimi değil, ayrı bir üs alma operatörüdür. Parser `^^` operatörünü right-associative olarak ayrıştırır; `a^^b^^c`, `a^^(b^^c)` biçimindedir. Üs alma, unary eksi işaretinden daha sıkı bağlanır.

---

* Diziler (Arrays)
```
v:sayi[]; # Dinamik array Tanımlama
  sayi = [10, 20, 30, 40, 50]; # Atama. Otomatik u8 olur.
  

v:sayilar[5]!i32 = [1, 2, 3, 4, 5]; #Statik Tanımlama ve atama.
v:buffer[2*8+1]!i32; # Derleme zamanında hesaplanan pozitif sabit boyut.

# Boyut ifadeleri tamsayı literal'ları ve +, -, *, /, % işlemlerini destekler.
# % yalnızca integer operand'larla geçerlidir; sonuç pozitif olmalı, taşma ve sıfıra bölme kabul edilmez.

v:matris[3][3]!f32 = [
    [1.2, 0.3, 0.6],
    [0.5, 1.0, 0.1],
    [0.4, 0.2, 1.1]
];


# Bir fonksiyona parametre tipi olarak array vermek için `a![]`, ya da tip zorlama bir array `a!i32[]`

# Normal
f:listele(a![]) { ... }

# Tip zorlama
f:liste(a!i32[], ...){ ... }

# Çok boyutlu parametre ve imza uyumluluğu
f:matrisAl(veri:f64[2][2]) { ... }

# Çağrı sırasında eleman türü, boyut sayısı ve sabit boyutlar denetlenir.
# Parametredeki [] ilgili boyutta herhangi bir uzunluğu kabul eder.
# Örneğin i32[] parametresi i32[5] dizisini kabul eder; i32[4] kabul etmez.

```

* Haritalar (Maps / Dictionaries) normal bir türdür; fonksiyon parametresinde `a:map` biçimi tercih edilir. `a!map` biçimi mevcut Parser tarafından hard-type parametre olarak da kabul edilir, ancak map için zorunlu değildir. Yerel değişken bildiriminin mevcut grameri `!Type` biçiminde olduğundan `v:notlar!map;` bugün için kullanılan bildirim biçimidir; buradaki `!` map'e özgü bir key/value kuralı değil, değişken bildiriminin hard-type işaretidir.

Map tek bir sabit key/value tür çiftiyle sınırlandırılmak zorunda değildir. Anahtarlar çoğunlukla string olabilir; değerlerin türleri map içindeki kayıt/öğe bazında tutulabilir. Bu nedenle `map<str, i32>` biçimini zorunlu kılmıyoruz. Bu generic yazımın gelecekte isteğe bağlı bir kısıtlama olarak desteklenip desteklenmeyeceği henüz kararlaştırılmamıştır; mevcut Parser bu yazımı henüz desteklemez.

**Mevcut Semantic sözleşmesi:** Map index read sonucu `any` türündedir; aynı Map içinde farklı türde değerler saklanabilir ve bu değerlerin yazılması tek bir value type kuralına bağlanmaz. String ve numeric key kullanımı regression testleriyle doğrulanmıştır; henüz bir key-type whitelist/hashability kuralı uygulanmaz. `c:` ile bağlanmış Map değeri index üzerinden değiştirilemez. Bunlar static Semantic kontrolleridir; runtime storage, hashing, ownership ve copy davranışını tek başına tanımlamaz.

```nxf
v:notlar!map;
  notlar["Ali"] = 90;
  notlar["Veli"] = 85;
  
v:notu = notlar["Ali"]; # 90  
# Yukarıdaki v:notu , notlar["Ali"] içeriğinin kopyasıdır. 

notu = notu +5; # notu değeri 95 oldu.
# notlar["Ali"] değeri yeni bir değer kaydedilene kadar değişmez.

notlar["Ali"]<-notu; # Artık "notlar["Ali"]"nin değeri 90 değil 95 dir. 
# notu içerisi boşaltıldığı için 0 dır, tekrar kullanılmıyorsa blok bittiğinde silinir.

# Normal map parametresi
f:listele(a:map, ...) { ... }

# Eski / açık hard-type parametre yazımı; map için gerekli değildir
f:listele_legacy(a!map, ...) { ... }

```

* Matematiksel Vektörler - Oyun ve grafik programlama için SIMD destekli tipler.
*   `Vec2`: `[x, y]` 
*   `Vec3`: `[x, y, z]` 
*   `Vec4`: `[x, y, z, w]` 

```nxf
v:a!Vec2 = [1.0, 2.0];
v:b!Vec2 = [3.0, 4.0];
v:sum2 = a + b;             # [4.0, 6.0]
v:diff2 = a - b;            # [-2.0, -2.0]

v:c!Vec3 = [1.0, 2.0, 3.0];
v:d!Vec3 = [2.0, 3.0, 4.0];
v:product3 = c * d;         # [2.0, 6.0, 12.0]
v:negative3 = -c;            # [-1.0, -2.0, -3.0]
c += d;                      # [3.0, 5.0, 7.0]

v:e!Vec4 = [1.0, 2.0, 3.0, 4.0];
v:f!Vec4 = [2.0, 2.0, 2.0, 2.0];
v:quotient4 = e / f;         # [0.5, 1.0, 1.5, 2.0]

f:vec_process(a!Vec3, ...) { ... }
```

**Vektör aritmetiği (Semantic sözleşmesi):**
- `Vec2`, `Vec3` ve `Vec4` aynı boyuttaki iki vektör arasında bileşen bazında `+`, `-`, `*`, `/`, `%` ve `^^` işlemlerini destekler.
- Unary `-` vektörün her bileşeninin işaretini değiştirir.
- `+=`, `-=`, `*=`, `/=` bileşik atamaları aynı boyuttaki vektörlerde desteklenir.
- Operand boyutları eşleşmelidir. `Vec2` ile `Vec3` gibi farklı boyutlar Semantic hatasıdır.
- Vektör ile skalerin karıştırılması şu an desteklenmez; skaler yayılımı/broadcast için dil kuralı henüz tanımlanmamıştır.
- Başlatıcı tam olarak vektör boyutu kadar sayısal bileşen içermelidir. Örneğin `Vec3` üç bileşen ister.
- Bu maddeler Semantic kabul sözleşmesidir; SIMD kod üretimi ve çalışma zamanı davranışı Codegen/backend aşamasına aittir.

---

### 2.4 TAM OPARATÖR REFERANSI

####  2.4.1 Aritmetik ve Atama (Bellek Odaklı)**
Bu operatörler, işlem sonucunu her zaman en küçük sığabileceği tipe (u8, i16 vb.) otomatik dökümler.

* `+`, `-`, `*`, `/`, `%` (Modülo)
* `^^` (Üs alma)

> Uygulama durumu (2026-11-03): Lexer `^^` tokenını üretir; Parser `parse_power()` ile sağ birleşimli AST üretir. Semantic matching numeric operand kontrolü vardır. Promotion/overflow ve OIR opcode/lowering kapsamı açık kalır.
* `+=`, `-=`, `*=`, `/=` (Bileşik atama)
* `++`, `--` (Artırma/Azaltma)


#### 2.5 Karşılaştırma ve Mantık**

//is → type identity

* `==` (Eşit mi?)
* `!=` (Eşit değil mi?)
* `===` (Tam eşitlik: Hem değer hem de Tip/Bellek boyutu aynı mı?)
* `==!` (Zorlamalı eşitlik: Tipleri görmezden gel, sadece bit dizilimine bak)
* `>`, `<`, `>=`, `<=`
* `&&` (VE), `||` (VEYA), `!` (DEĞİL)

**Mevcut ifade önceliği (yüksekten düşüğe; parantezler her zaman önceliklidir):**

| Sıra | Operatör grubu | Birleşme |
|---:|---|---|
| 1 | Çağrı, üye erişimi, indeks, postfix `++ --` | postfix |
| 2 | Power `^^` | sağdan; unary eksi operandından daha sıkı |
| 3 | Unary `!`, `~`, `-` | sağdan |
| 4 | `*`, `/`, `%` | soldan |
| 5 | `+`, `-` | soldan |
| 6 | Bitwise `&` | soldan |
| 7 | Bitwise `^` | soldan |
| 8 | Bitwise `|` | soldan |
| 9 | `<`, `<=`, `>`, `>=` | soldan |
| 10 | `==`, `!=`, `===`, `==!` | soldan |
| 11 | `..` | tek aralık |
| 12 | `&&` | soldan |
| 13 | `||` | soldan |
| 14 | Nexus Flow akış operatörleri | akış grameri |
| 15 | `=`, `!!=`, capture `<-` | sağdan / capture grameri |

Bu tablo mevcut C Parser üretim sırasını yansıtır. `&&` `||`'dan daha yüksek önceliklidir. Kısa devre yürütme davranışı ayrıca OIR/lowering sözleşmesinde doğrulanmalıdır.

#### 2.6 Bit düzeyinde işlemler ve indeks erişimi

Bitwise işlemler `bit`, `byte`, sabit genişlikli `Nbit` ve `Nbyte` temsil türlerinde; ayrıca Semantic'in izin verdiği tamsayı türlerinde uygulanır. İki operandlı işlemlerde operand türleri aynı olmalı; genişlik veya temsil türü farklıysa örtük dönüşüm yapılmaz. Gerekli dönüşüm açık `!` zorlamasıyla yazılır.

| Operatör | İşlem | Kural |
|---|---|---|
| `&` | Bitwise AND | İki eş tür operand |
| `|` | Bitwise OR | İki eş tür operand |
| `^` | Bitwise XOR | İki eş tür operand |
| `~` | Bitwise NOT | Tek bitwise-capable operand; aynı tür/genişlikte sonuç |
| `&=`, `|=`, `^=` | Bitwise bileşik atama | Lvalue ve sağ operand uyumlu/eş tür olmalı |
| `==`, `!=` | Eşitlik | Aynı temsil türü ve genişlikte karşılaştırma |

```nxf
f:update_flags() {
    v:flags!8bit = 0;
    v:mask!8bit = 0x05;

    flags |= mask;       # bitleri etkinleştir
    flags &= ~mask;      # maskede 1 olan bitleri temizle
    flags ^= mask;       # maskede 1 olan bitleri tersle

    v:has_flag!bool = (flags & mask) != 0;
}
```

`Nbit[index]` erişimi tek bir `bit` okur veya yazar. İndeks 0 tabanlı ve LSB-first'tir. `Nbyte[index]` erişimi bir `byte` okur veya yazar; indeks 0 ilk byte'tır.

```nxf
f:inspect() {
    v:flags!16bit = 0;
    v:enabled!bit = 1;
    flags[0] = enabled;        # ilk byte, LSB
    v:high!bit = flags[15];    # ikinci byte, MSB

    v:data!4byte;
    v:first!byte = data[0];
    v:last!byte = data[3];
}
```

Sabit olarak hesaplanabilen negatif veya sınır dışı indeks Semantic hatasıdır. Dinamik indeks için çalışma zamanı sınır kontrolü henüz OIR/Verifier/runtime sözleşmesinde tamamlanmamıştır. Bit/byte indeksleme OIR lowering kapsamına henüz alınmamıştır.

**Önemli:** `<<` ve `>>` Nexus Flow'un Zone Write / Flow Feed akış operatörleridir; bit kaydırma işlemi değildir. Bu işaretlere sayısal shift anlamı yüklenmez.

#### 2.6.1 Bit kaydırma operatörleri

Nexus Flow'da `<<` ve `>>` Zone Write / Flow Feed anlamlarını korur. Bit kaydırma için ayrı operatörler kullanılır:

| Operatör | Anlam |
|---|---|
| `<<<` | Bit dizisini sola kaydır |
| `>>>` | Bit dizisini sağa kaydır |

```nexus
v: u8 = 1;
v:left!u8 = v <<< 2;    // 00000001 -> 00000100
v:right!u8 = left >>> 1; // 00000100 -> 00000010
```

Kaydırma işaretli türlerde de yalnızca bit dizisini işler; işaret biti özel korunmaz. Boşalan bitler sıfırla doldurulur, genişlik dışına çıkan bitler atılır. Kaydırma miktarı tür genişliğine eşit veya büyükse sonuç sıfırdır. Sonuç türü sol operandın türüdür. İki operand da integer olmalıdır; kaydırma miktarının integer türü sol operanddan farklı olabilir. Sabit negatif miktar Semantic hatasıdır; dinamik negatif miktar çalışma zamanında trap üretir. Bu aşamadaki Semantic ve OIR lowering kapsamı integer türleridir; Nbit üzerinde kaydırma, bit-vektör OIR işlemleri tamamlandığında ayrıca açılacaktır. Nbyte ham bloklarında bit kaydırma doğrudan tanımlı değildir.

OIR opcode karşılıkları `bit.shl` ve `bit.shr` olarak tanımlanmıştır. Bağımsız Verifier, sol operand/sonuç türlerinin aynı integer türü olmasını ve kaydırma miktarının integer olmasını doğrular. İlk lowering dilimi tek yapılandırılmış scalar türle sınırlıdır; farklı genişlikte sağ operandın genel lowering desteği henüz tamamlanmamıştır.



####  2.7 Özel Operatörler**

* `.(nokta)` :  Grup/Namespace çözümleyici.Üye erişimi (Metot veya özellik).
* `..` : Aralık (Range) belirtme; iki uç da dahildir (`1..10` = 1, 2, …, 10; toplam 10 değer). Tek bir aralık ifadesinde ikinci `..` kullanılamaz; aralık zincirleme yazımı geçersizdir.
* `...` : Fonksiyonlar için çoklu prametre
- **Named argument bağlama:** İsimler görünür parametrelerle birebir eşleşir; aynı parametreye positional ve named yoldan iki kez değer verilemez; duplicate, unknown name, eksik required parametre ve named argümandan sonra positional argüman reddedilir. Default parametreler eksik bırakılabilir ve açıkça verilebilir; default expression türü parametre türüyle uyumlu olmalıdır. Callback ve instance method çağrıları aynı görünür parametre eşleştirme kurallarını uygular; `self` named argument listesinde görünmez.
- **Variadic güvenlik sınırı:** `...` yalnızca ABI tarafından tanımlanan düz değerleri ve açıkça yönetilen raw pointer'ları kabul eder. Safe reference (`&T`, `&mut T`) veya içinde safe reference taşıyan bir değer variadic argüman olarak geçirilemez; variadic imzada parametreye özgü borrow/lifetime sözleşmesi bulunmaz. Safe reference gerekiyorsa typed parameter kullanılmalıdır.
* `.=` : String birleştirme operatörü. Mevcut string'e yeni string ekler.

**Legacy unpack notu:** Eski `(data) ...> (h)` biçimi aktif Nexus Flow operatörü değildir ve Core Parser tarafından reddedilir. Aynı amaç gerekirse özel sembol yerine normal bir modül fonksiyonu olarak tasarlanacaktır (önerilen ad: `coremodule.unpack(data)`). Bu fonksiyonun veri biçimi, dönüş türü ve hata sözleşmesi tanımlanmadan standart API kabul edilmeyecektir. Dosya açma/okuma, veri çözme ve normalizasyon ayrı sorumluluklardır. `AST_UNPACK` kimliği codec uyumluluğu için ayrılmıştır; Parser bu düğümü üretmez.

**C Parser uygulama sınırı (2026-11-11):** Parser `^^` (sağ birleşimli), binary bitwise `& | ^` (AND > XOR > OR), sayısal bit kaydırma `<<< >>>`, Flow Feed / Zone Write `<< >>`, `+=`, `-=`, `*=`, `/=`, `&=`, `|=`, `^=` ve `.=` operatörlerini ilgili AST biçimlerinde ayrıştırır. Sayısal shift `AST_BINARY_EXPR` ve OIR `bit.shl` / `bit.shr` opcode'larını (26/27) kullanır; Flow operatörleri `AST_NEXUS_PIPE` / `AST_NEXUS_FLOW` yolunda kalır. Shift'in iki operandı integer olmalıdır; sağ operandın genişliği sol operanddan farklı olabilir. Verifier sol operand/sonuç türü eşitliğini ve integer shift-count türünü denetler; mixed-width RHS için bağımsız Verifier testi vardır. Semantic sabit negatif miktarı reddetmeli, dinamik negatif miktar trap sözleşmesini sağlamalıdır; scalar lowering kapsamı ve Nbit/bit-vector desteği henüz tam değildir. Logical `&&` / `||` Semantic bool kontrollerine sahiptir; kısa devre yürütme OIR/lowering aşamasında ayrıca doğrulanmalıdır. Select/scan pattern kollarındaki `when condition` guard'ı Parser tarafından kabul edilir; AST'de kol gövdesi `AST_IF(condition, body)` biçiminde kanonikleştirilir. Scan içindeki `else` catch-all kolu da Parser tarafından kabul edilir; AST'de `AST_SCAN_ARM.pattern == NULL` olarak temsil edilir ve son kol olmak zorundadır. Guard, pattern binding'leri tanımlandıktan sonra aynı kol scope'u içinde Semantic tarafından bool koşulu olarak denetlenir. Enum constructor pattern binding'leri subject enum'unun ilgili payload alan türlerini alır; Semantic guard denetimi bu binding türleri tanımlandıktan sonra yapılır. Exhaustiveness, duplicate unguarded variant ve payload arity kontrolleri Semantic regression testleriyle doğrulanmıştır; OIR pattern lowering'i sonraki aşamadır. Ayrıntılı uygulama matrisi: [NEXSUS_AST_SYNTAX_MATRIX.md](../../NEXSUS_AST_SYNTAX_MATRIX.md).

---


---

## Bölüm 3. NEXUS AKIŞ OPERATÖRLERİ (THE 15 KEYS)**

| Öncelik | Operatör | Adı | İşlevi / Açıklaması |
| --- | --- | --- | --- |
| **1** | `(h)` | **Handler (Masa)** | Bellek adresini rezerve eder. İşlem öncesi masa hazır olmalıdır. |
| **2** | `<-` | **Capture (Yakala)**| Değeri veya sonucu masaya kilitler. |
| **3** | `_>` | **Relocate** | Masayı/Context'i başka bir bölgeye taşır (Örn: GPU'ya). |
| **4** | `?(n,ms)`| **Rolling** | Hata durumunda n kez ms milisaniye bekleyerek tekrar dener. |
| **5** | `?->` | **Catch (Saptırıcı)**| deneme başarısızsa akışı hata bloğuna sapıtır. |
| **6** | `?=>` | **Fallback** | Hata saptırıcı yoksa veya veri `null` ise alternatif veri enjekte eder. |
| **7** | `->`  | **Success (Başarı)**| Veriyi bir sonraki işleme/fonksiyona taşır. |
| **8** | `!->` | **Ignore (Sessiz)** | Hata olsa bile akışı zorla devam ettirir. |
| **9** | `<<`  | **Zone Write** | Veriyi atomik olarak paylaşımlı belleğe yazar. |
| **10** | `>>`  | **Flow Feed** | Veriyi atomik olarak akışa besler. |
| **11** | `(e){}`| **Error Block** | Saptırılan hatanın işlendiği son durak. |
| **12** | `?;` / `}?;` | **Halt** | Her iki biçim de yürütme bağlamındaki bütün etkin masa/kaynak sahipliklerini sonlandırır; `}?;` blok kapanışına yazılan biçimdir, kapsamı daraltmaz. |
| **13** | `!!`  | **Panic** | Kritik durdurma. |
| **14** | `@`   | **Reserved / Deferred** | Intent tasarımı etkinleştirilene kadar Core Parser tarafından kabul edilmez. |
| **15** | `!!=` | **Directive** | .target sistemi ve derleyici talimatları. |

> `!!=` tokenı mevcut Parser'da infix assignment düğümü olarak da tüketilir. `!!=[target = ...] { ... }` biçimindeki prefix target-directive örnekleri normal Parser'ın tamamlanmış grameri değildir; Directive/Target katmanı sözleşmesi ayrıca kapanmalıdır.
>
> `??` AI-logic tokenı/AST ailesi olarak ayrılmıştır; sorgu payload'ı, bağlamı ve Semantic davranışı normatif olarak tanımlanmamıştır.
>
> `=?>` ve `<--` eski Flow token yazımlarıdır; güncel Core Parser gramerinde yer almaz. Koşullu statement kontrolü `(koşul) ? ...` biçimini, foreach döngüsü ise `loop(item in collection)` biçimini kullanır.

---


## Bölüm 4. MASA (HANDLER) VE SAHİPLİK MEKANİZMASI

### 4.1 Masa Kuralları

- **Table Occupied:** `(h)` doluysa ve `<-` ile yeni veri yazılmaya çalışılırsa masa önce geçerli biçimde boşaltılmalıdır; dolu masanın üzerine yazmak Semantic hatasıdır.
- **Move-on-Flow:** Masa üzerinden işleme/akış veriyi kopyalamaz; sahiplik kurallarına göre aynı depolama nesnesini kullanır. Kaynak masa bir hedefe devredilmişse eski masa geçersiz olur.
- **Zero-Cost Handover:** Masalar arası transfer, veriyi çoğaltmak yerine sahiplik/adres kaydını hedef masaya aktarır.

### 4.1.1 `(h)` Masa (Handler) Yaşam Döngüsü

- **Lexical scope:** Her `(h)` yalnızca tanımlandığı bloğun üyesidir. Başka bir bloktan doğrudan adla erişilemez; dışarı sızan masa referansı geçersizdir.
- **Lifetime:** Masa, sahibi olduğu blok aktivasyonundan uzun yaşayamaz. Blok normal yoldan terk edildiğinde hâlâ o bloğa ait kaynaklar otomatik cleanup kapsamındadır.
- **Ownership:** Her dolu masa/kaynak için tek sahip bulunur. Aynı kaynak iki masanın eşzamanlı sahibi olamaz.
- **Relocate / ownership handoff:** `(h) _> (hand)` kaynak masanın tuttuğu adresin sahipliğini, aynı noktada oluşturulan yeni `(hand)` Handler'ına devreder. İçerik ve fiziksel bellek adresi değişmez; veri taşınmaz ve örtük kopyalama yapılmaz. Devir tamamlandığında `h` eski sahip olarak geçersizleşir; aynı allocation kimliği `hand` tarafından sahiplenilir. Hedef Handler önceden tanımlanmış veya ileride etkinleşecek bir masa değildir: parantezli hedef, `_>` konumundaki zorunlu masa oluşturma bildirimidir. Hedef adı zaten etkin bir Handler/sahip tarafından kullanılıyorsa çakışma Semantic hatasıdır.
- **Borrow:** Başka bir bloktan gelen ödünç kaynak, açık sahiplik devri olmadan iç blok tarafından serbest bırakılamaz veya sahiplenilemez.
- **Use-after-move / use-after-halt:** Taşınmış ya da sonlandırılmış masa üzerinden sonraki erişim Semantic hatasıdır.

Relocate yazımı kaynak masadan yeni hedef masaya doğrudur: `(h) _> (hand)`. Her iki tarafta da parantez zorunludur. `(hand)`, `_>` noktasında oluşturulur; hedef daha önce tanımlanmış veya ileride etkinleştirilecek bir Handler değildir. Sonraki `(hand) -> ...` ifadesi mevcut adres içeriğini fonksiyona ya da bloğa girdi yapar. Örneğin `(hand) -> process(hand);` veya `(hand) -> process(hand) { ... }`. `->` yeni masa oluşturmaz ve sahipliği yeniden devretmez.

Yeni kaynak üretilecekse masa `(h) <- expression` ile oluşturulur. Sağ taraftaki ifade doğrudan bir değer de olabilir: `(a) <- "bu string testi."` örneğinde `a`, string verisinin adresini tutan masadır. Başarılı üretimden sonra `(h) -> process(h);` biçimiyle masa bir işlem/akışa verilebilir. Kopyalama gerekiyorsa açık `copy` işlemi kullanılmalıdır; `_>` ve `->` örtük kopyalama yapmaz.


**Adres sahipliği devri örneği**

```nexus
f:main() {
    (h) <- acquire_resource();

    # Adres sahipliği hand'e geçer; içerik aynı yerde kalır.
    (h) _> (hand);

    prepare_environment();
    validate_configuration();

    # hand mevcut içeriğiyle işleme girer.
    (hand) -> process(hand);
}
```

`_>` satırında `(hand)` Handler'ı oluşturulur ve adresin sahipliği devredilir. Kod normal sırayla ilerler; içerik aynı bellek adresinde kalır. Daha sonraki `(hand) -> ...` ifadesi bu mevcut içeriği seçilen fonksiyon veya bloğa girdi yapar; yeni kaynak ifadesi değerlendirilmez. Çağrıya bağlı `{ ... }` bloğu normal işlem gövdesidir; `?->` hata yakalama bloğuyla aynı anlamı taşımaz.

### 4.1.2 Halt: Etkin Kaynakların Toplu Sonlandırılması

Halt, tek bir masayı seçip kapatma işlemi değildir. `?;` ve `}?;` yürütme bağlamındaki bütün etkin masa/kaynak sahipliklerini sonlandırır. Semantic cleanup, mevcut function frame'in tüm nested lexical scope'larını kapsar; global ve çağıran frame allocation'ları korunur. Named thread payload içindeki Halt yalnızca payload kaynaklarını temizler. Aralarındaki fark yazım konumudur; temizleme kapsamı farklı değildir:

- **Statement Halt — `?;`:** Bir statement noktasında yazılır. O anda etkin olan bütün masalar ve sahip olunan kaynaklar sonlandırılır; devam eden normal akış sona erer.
- **Block-end Halt — `}?;`:** Blok kapanışına yazılır. Aynı global etkin-kaynak sonlandırma davranışını uygular. Yalnızca son bloğun kaynaklarını temizleyen yerel bir kısaltma değildir.
- Her iki biçim de blok normal biçimde kapanmış olsun veya olmasın, o yürütme bağlamında etkin kalan tüm sahiplikleri kapsar.
- Tek bir kaynağı serbest bırakmak için Halt kullanılmaz; ilgili kaynağın kendi close/free/release API'si çağrılır.

Örnek:

```nexus
{
    (input)  <- file.open("input.bin", r);
    (output) <- file.open("output.bin", w);
    {
        (socket) <- net.connect(endpoint);
        process(input, output, socket);
        ?; # İç blokta olsa da bütün etkin masaları/kaynakları sonlandırır.
    }
}
```

```nexus
{
    (input)  <- file.open("input.bin", r);
    (output) <- file.open("output.bin", w);
    process(input, output);
}?; # Blok kapanışında yazılır; etkin tüm masaları/kaynakları sonlandırır.
```

**Sahiplik ve cleanup sınırları:**
- `_>` ile devredilmiş kaynak eski masanın ve eski bloğun cleanup kaydından çıkar; hedef masanın sahipliğine geçer.
- Normal blok çıkışında yalnızca o blok aktivasyonuna ait ve başka yere devredilmemiş kaynaklar otomatik temizlenir.
- `?;` veya `}?;` çalıştığında etkin yürütme bağlamındaki tüm sahiplik kayıtları bir kez temizlenir; sonraki normal kullanım mümkün değildir.
- Temizleme deterministiktir. Her kaynak en fazla bir kez sonlandırılır.
- Cleanup sırasında hata oluşsa bile kalan cleanup işlemleri tamamlanır; hata birleştirme ve birincil hata politikası defer/runtime cleanup sözleşmesiyle aynıdır.

C Parser statement Halt için `AST_NEXUS_HALT`, blok kapanışındaki `}?;` için `AST_BLOCK_HALT` üretir. AST biçimleri farklı olsa da Semantic/OIR sözleşmesinde ikisi de aynı etkin-kaynak sonlandırma işlemini temsil etmelidir. `AST_BLOCK_HALT` yalnızca ait olduğu bloğun son çocuğu olabilir. Bu syntax tanımı, cleanup lowering ve bağımsız OIR Verifier işlerinin tamamlandığı anlamına gelmez.

---

### 4.2 Standart Masa Takma Adları (Shims)
- `(h)` : Handle/Header (Dosya/Sistem kaynakları).
- `(e)` : Handle/Header (Hata işleme).
- `(ok)`: Boolean/Result (Kontrol mekanizmaları).
- `(v)` : Value (Ham veriler).
- `(v, val)` : Value (Ham veriler).
- `(it)`: Iterator (Döngü akışları).

---

### 4.3  Nexus Flow Mantığı
>* Kural: `(h)<- fn() ?->{}` operatörü. `(false, null, none, unknown)` hata/boşluk durumlarını anlatır.
>  Ternary kontrole benzer: Başarılı ise sola, başarısız ise akış sağa kayar.
>  Bu listede geçen `null` artık ayrı bir literal tokenıdır ve null pointer değerini ifade eder. `none` henüz literal değildir; Option/Maybe türünün boş varyantı ayrıca tanımlanmalıdır. `null` değerinin yalnızca nullable pointer hedeflerine atanması Semantic doğrulamasında zorunlu kılınacaktır.
```
# Hata Saptırmalı Akış, hatayı işleme bloğuna iletir.
(h) <- file.open("a.txt",r) ?-> (e){ echo(e); };
(h) -> process(h);

# Başarılı akış sahipliği devreder; hand artık kullanılamaz.
v:hand!i32 = 7;
(hand) -> consume(hand);
# echo(hand); # Semantic hatası: hand moved durumundadır.

# Hedef çağrı tipi uyuşmazsa sahiplik devri yapılmaz.

```

`->` sol taraftaki yerel binding'in sahipliğini hedef çağrı/işlem bloğuna aktarır. Semantic hedefi doğrulamadan binding'i moved yapmaz. Kontrol akışı birleşiminde herhangi bir devam edebilir yol kaynağı taşıdıysa kaynak birleşim sonrasında moved kabul edilir; diğer alternatif dal kendi giriş durumunda kaynağı kullanabilir. Bu aşamada tekil identifier kaynak aktarımı doğrulanır; `(in, out)` gibi tuple/çoklu kaynak aktarımının sahiplik doğrulaması henüz tamamlanmamıştır.

**ÖRNEK AKIŞ (SAMPLE FLOW)**

```
# İki dosyayı aç, veriyi taşı ve kapat
(in)  <- file.open("input.txt",r)  ?-> !!("Giriş dosyası yok");
(out) <- file.open("output.txt",w) ?-> !!("Çıkış dosyası yok");

(in, out) -> {
    v:data <- file.read(in);
    file.write(out, data);
}?; # Akış biter, masalar imha edilir.

```




## Bölüm 5. KONTROL YAPILARI (CONTROL FLOW)

### 5.1 Unified Loop (Tekil Döngü)
Tüm döngü varyasyonları `(loop)` çatısı altındadır.

```
# Range Loop
loop(1..100){ echo(it) } // 1 ve 100 dahil

# For Loop
loop(i, a < b, i++){... kodlar...}

# Foreach
loop(v:item in list){ echo(item) }
                         
# Koşullu loop (while-benzeri; ayrı while anahtar kelimesi yok)
loop(a < b){ ....  a++;}
loop(a < b, a++){ .... }

# Loop (infinity)
loop{
    process();
    (a == EOF) ? break;
}

# Rolling Loop (Zaman Ayarlı) Hata saptırma.. Hata saptırmak yerine bir etiketede atlayabilir. ?(5, 500ms)->(newhttp);
# Aşağıdaki kod http.open() başarılı olursa kontrol sola akar. 
# Başarısız olursa toplamda 5 kez tekrar dener her denemede 500ms bekler. Hala hata alırsa kontrol sağa kayar.
(h) <- http.open("www.indir.net?545.zip")?(5, 500ms)->(e){echo("hata: {e} /n")};
(h) -> ......

# hata üretmesin alternatifi işlesin.
(h) <- translate("google",data")?(3, 500ms)?=> (data); # hata durumunda datayı orjinal halinde (h) iletir.
(h) -> ......


# unroll(c) ->loop... Döngüyü derleme anında düzler (Zero-jump).
f:fast_process() {
    v:data = [10, 20, 30]

    # Normalde (loop) ile dönerdik ama sayı sabitse:
    unroll(3) -> loop(item in data) {
        # item her adımda dizinin ilgili eleman değerini alır; derleyici gövdeyi 3 kez açar
        core.io.print(item) 
    }
}

f:send_packets() {
    v:ports = [80, 443, 8080]

    # Derleyici burayı 3 bağımsız fonksiyon çağrısı gibi aşağı doğru açar.
    unroll(3) -> loop(p in ports) {
        # Artık 'p' bir değişken değil, o adımın sabit değeridir.
        core.net.open_port(p)
    }
}

```

### Foreach koleksiyon sözleşmesi

`loop(item in collection)` biçiminde iterator her turda koleksiyonun **eleman değerini** temsil eder:

- Statik ve dinamik diziler desteklenir. `T[]` türündeki dinamik dizide iterator türü `T` olarak çıkarılır; çok boyutlu dizide bir boyut tüketilir.
- Dizi literalinden veya doğrudan literal ile başlatılmış değişkenden tür çıkarımı yapılabilir. Element türü bilinmiyorsa Semantic rastgele bir tür uydurmaz.
- Map koleksiyonunda iterator map değeridir. Map değerleri heterojen olduğundan iterator türü `any` olur; key/value tuple'ı veya key iterator'ı bu sözdiziminin parçası değildir.
- Açık iterator türü, Map'in `any` değer türünü daraltamaz; çalışma anında tür güvencesi olmadığı için örneğin `i32` iterator bildirimi Semantic hatasıdır.
- Range iterator'ı mevcut endpoint türünü kullanır.
- Scalar koleksiyonlar foreach için geçersizdir.

Map anahtarlarını veya key/value çiftlerini dolaşmak için ayrı bir dil/AST/runtime sözleşmesi gerekebilir; bu bölüm böyle bir davranış tanımlamaz.


### 5.2 - 6: Dallanma (If / Elsif / Els)


**AST / Semantic bütünlük kuralı:** `if` düğümü bir koşul ifadesi ve birincil (then) statement/blok içermelidir. `els` kolu isteğe bağlıdır. Parser dışından gelen veya bozulmuş AST'de koşul ya da birincil kol eksikse Semantic açık hata üretir; eksik düğüm sessizce kabul edilmez.

#### Koşullu Kontrol Operatörü `? :`

Koşulun sonucuna göre tek bir kontrol veya işlem seçilir. Bu yapı ternary kontrol mantığıyla çalışır; değer döndürmek zorunda değildir.

- `(koşul) ? işlem;` — koşul doğruysa işlem çalışır. Yanlışsa normal akış devam eder.
- `(koşul) ? işlem_A : işlem_B;` — doğruysa A, yanlışsa B çalışır.
- `:` ve alternatif kol zorunlu değildir.
- Her iki kolda da normal ifadeler, bloklar veya kontrol aktarımı bulunabilir.
- `break` ve `continue` yalnızca geçerli bir loop kapsamı içindeyken kullanılabilir.
- İç içe döngülerde her iki komut da en yakın etkin döngü kapsamına uygulanır; iç döngüden çıkış dış döngünün kapsamını kapatmaz.
- Bir fonksiyon gövdesi kendi kontrol kapsamını başlatır. Döngü içinde tanımlanan iç fonksiyon, tanımlandığı dış döngünün `break`/`continue` yetkisini devralmaz.
- Döngü tamamlandıktan sonra `loop` kapsamı kapatılır; sonraki `break` veya `continue` geçerli değildir.
- `if` / `elsif` / `els` dalları yeni bir döngü kapsamı oluşturmaz; bir döngü içinde bulunuyorlarsa dallardaki `break` ve `continue` geçerlidir.
- Bu operatör, Bölüm 3'teki veri/işlem akışı için kullanılan `->` operatöründen ayrıdır.
- Tek satırlı kollar bir statement olmalı ve `;` ile biter. Blok kolları `{ ... }` ile biter.
- Koşul parantezli yazılır; böylece `?` işareti Rolling (`?(n,ms)`) ve Halt (`?;`) kullanımlarından parser tarafından ayırt edilir.
- Lexer, `?->`, `?=>` ve `?;` gibi mevcut çok karakterli operatörleri tek token olarak önce tanır. Koşullu kontrolün `?` token'ı yalnızca tamamlanmış `(koşul)` sonrasında parser tarafından kabul edilir.

Dilbilgisi:

```text
ConditionalControl := "(" Expression ")" "?" ControlArm [ ":" ControlArm ]
ControlArm         := Statement | Block
```

Bu yapı statement seviyesinde kontrol seçimidir; kendi başına ternary değer üretmez.

Örnekler:

```nexus
(a == EOF) ? break;
(a == 5) ? break : continue;

(a > 10) ? process(a);
(a > 10) ? process(a) : process(b);

(a == 0) ? {
    echo("zero");
} : {
    echo("non-zero");
}
```

Koşullu kontrol, OIR aşamasında iki yönlü CFG dallanmasına dönüştürülür. Alternatif kol yoksa FALSE yolu doğrudan devam block'una bağlanır. Operatörün kendisi bir değer üretmez; seçilen kolun sonucu normal ifade/statement kurallarına tabidir.

```
# Standart Karşılaştırma
A:  if(a == b){ ... }
    els { ... }

B:  if (a == b){ ... }  
    elsif(a >= 1){ ... }  
    els { ... }  
    
C:  if (a == b) status = 1; 
    els status = -1;
    
D:  (a == b) ? break;

E:  (a == b) ? break : continue;

F:  (a == b) ? process(a);

G:  (a == b) ? process(a) : process(b);

```



### 5.3 Etiketli atlama: `label:>`, `?>(label)` ve `jump(label)`

> `?>(label);` or `jump(label);` targets a label declared with `label:>`.
| **Atlama (Jump)** | Akışı tamamen başka bir etiketli `label:>` noktaya transfer eder. |

```nexus
jump(out);
# İleri veya geri tanımlanmış bir label hedeflenebilir.

out:> {
    process();
}
```


**Önemli kontrol akışı kuralı:** `jump(label)` aynı basic block içinde bir konuma atlamakla sınırlı değildir. Hedef etiket, fonksiyon içindeki başka bir basic block'un giriş noktası olabilir. Jump, bulunduğu block'u sonlandırır ve kontrolü hedef block'a aktarır; aradaki kaynak satırları yürütülmez. Hedef block kaynak kodda ileri veya geri konumda bulunabilir. Bu nedenle `jump`, fonksiyon içindeki farklı kontrol akışı bölgelerine doğrudan geçiş yapmak için kullanılan genel etiketli aktarım komutudur. Fonksiyon kapsamı ve lexical-scope güvenliği ayrıca denetlenir.

**Çoklu giriş ve ölçeklenebilirlik:** Aynı hedef label'a fonksiyon içindeki birden fazla farklı block'tan `jump(label)` ile ulaşılabilir. Bir hedefin predecessor sayısı veya fonksiyon içindeki toplam jump sayısı için dil seviyesinde keyfî sabit bir sınır tanımlanmaz. Gerçek sınırlar OIR formatının temsil kapasitesi, kullanılabilir bellek ve uygulama güvenlik limitleridir; bunlara ulaşıldığında derleme açık hata vermeli, atlama/kenarları sessizce kaybetmemelidir. Her basic block tek bir terminator ile sona erer; birden fazla çıkış gerekiyorsa ilgili koşullu veya çok seçenekli kontrol yapısı ayrı CFG kenarları üretir.


#### Jump ve lexical scope kaynak ömrü

`jump(label)` bir basic block'tan diğerine kontrol aktarır; basic block değişimi tek başına kaynak ömrünü bitirmez. Kaynak ömrü lexical scope'a bağlıdır.

- Hedef label, kaynak noktanın içinde bulunduğu lexical scope ile aynı scope'ta veya onun bir üst scope'unda olmalıdır. Daha derin bir scope'a ya da kaynak scope ile kardeş olan başka bir scope'a atlayarak o scope'un giriş/başlatma adımlarını atlamak geçersizdir.
- `jump` aynı lexical scope içinde başka bir basic block'a gidiyorsa scope hâlâ aktiftir. Daha sonra aynı scope içindeki önceki bir etikete geri dönmek de mümkündür; bu durumda scope'a ait masalar ve kaynaklar erken temizlenmez.
- `jump` bir veya daha fazla lexical scope'tan çıkıyorsa, terk edilen scope'ların yaşam süresi sona erer. Bu scope'lara ait otomatik kaynak temizliği, normal scope çıkışıyla aynı şekilde çalıştırılmalıdır.
- Daha sonra terk edilmiş bir scope'un içindeki etikete yeniden girilerek eski kaynak aktivasyonunun sürdürülmesine izin verilmez. Yeni bir scope aktivasyonu ancak normal scope giriş yoluyla oluşturulabilir.
- `?;` ve `}?;` yürütme bağlamındaki bütün etkin masa/kaynak sahipliklerini sonlandırır. `}?;` blok kapanışında yazılan biçimdir; yalnızca o bloğun kaynaklarıyla sınırlı değildir. Tekil kaynak bırakma işlemi ilgili close/free/release API ile yapılır.
- Kaynağın `_>` ile başka bir scope'a taşınması halinde sahiplik transferi kuralları geçerlidir; eski scope aynı kaynağı ikinci kez serbest bırakamaz.

Bu kuralların OIR karşılığı ve negatif/pozitif testleri, Multi-Rule OIR test **MR-OIR-016** içinde tanımlanır.

### 5.3.1 NEXUSFLOW: SELECT ve SCAN

NexusFlow'da `select` ve `scan` benzer şekilde dallanma oluşturur; ancak aynı işi yapmazlar:

- `select(expr)`: Bir ifadenin değerini seçeneklerle karşılaştırır. İlk eşleşen branch çalışır.
- `scan expr`: Bir enum, sealed type veya struct değerinin yapısını/pattern'ini inceler. Eşleşen varyantın taşıdığı alanları değişkenlere bağlayabilir.
- İkisi de **statement** yapısıdır; kendi başlarına değer üretmezler.
- Her iki yapıda da branch gövdeleri normal NexusFlow ifadeleri, bloklar veya başka kontrol yapıları içerebilir.

#### A) SELECT — Değere göre seçim

`select`, subject ifadesini değerlendirir ve sonucu branch pattern'leriyle karşılaştırır. Eşleşen ilk branch çalıştırılır; sonraki branch'lere devam edilmez.

Desteklenen branch biçimleri:

| Pattern | Anlamı |
| --- | --- |
| `value -> { ... }` | Tek bir değerle eşleşir. |
| `value1 | value2 -> { ... }` | Verilen değerlerden herhangi biriyle eşleşir. Tek branch'tir. |
| `start..end -> { ... }` | Belirtilen aralıkla eşleşir. |
| `default -> { ... }` | Hiçbir önceki branch eşleşmediyse çalışır. |

Örnek:

```nexus
select(choice) {
    1 | 2 -> {
        echo("Bir veya iki");
    }

    3..5 -> {
        echo("Üç ile beş arası");
    }

    default -> {
        echo("Diğer değer");
    }
}
```

Bu örnekte:

1. `choice` değerlendirilir.
2. Değer 1 veya 2 ise ilk branch çalışır.
3. İlk branch eşleşmez ve değer 3 ile 5 arasındaysa ikinci branch çalışır.
4. Hiçbiri eşleşmezse `default` çalışır.

`1 | 2` iki ayrı branch anlamına gelmez; aynı gövdeye yönlenen çoklu değer pattern'idir. `default` isteğe bağlıdır. Yazılmamışsa eşleşme bulunmayan durumda bu `select` için ek bir branch çalışmaz.

**Branch yapısı ve Semantic doğrulaması:** `select` içindeki `default` kolu en fazla bir kez bulunabilir ve son kol olmalıdır. `scan` içindeki `else` kolu en fazla bir kez bulunabilir ve son kol olmalıdır. Parser `scan else` sırasını doğrudan reddeder; Semantic ayrıca dışarıdan üretilmiş AST'lerde bu kuralı savunmacı olarak doğrular. Her iki yapının subject/selector ifadesi ve her kolun gövdesi zorunludur; normal eşleşme kolları pattern içermelidir. `select default` pattern içermez. Eksik veya bozuk AST kolları açık Semantic tanıları üretir.
Pattern düğümleri Semantic aşamasında da yapısal olarak doğrulanır: binding adları boş olamaz; constructor pattern adı ve en az bir binding taşımalıdır; pattern listesinde yalnızca binding, constructor ve literal düğümleri kabul edilir. Desteklenmeyen veya bozuk AST düğümleri sessizce atlanmaz, kaynak konumlu Semantic tanısı üretir.

#### B) SCAN — Tür ve yapı pattern eşleştirmesi

`scan`, subject değerinin türünü/varyantını inceler. Enum ve sealed type varyantları eşleştirilebilir; pattern içindeki parametreler yerel değişkenlere bağlanabilir. Struct pattern'leri de aynı pattern mekanizmasının kapsamındadır.

Temel pattern biçimleri:

| Pattern | Anlamı |
| --- | --- |
| `TypeName -> { ... }` | Parametre taşımayan varyant/tür eşleştirmesi. |
| `TypeName(a,b) -> { ... }` | Varyantın alanlarını `a`, `b` değişkenlerine bağlar. |
| `TypeName(a,b) when cond -> { ... }` | Tür/pattern eşleşmesine ek koşul uygular. |
| `else -> { ... }` | Hiçbir pattern eşleşmediğinde varsayılan kol. |

Örnek enum ve kullanım:

```nexus
nt:enum: Task {
    IO(file!str)
    Compute(a!i32, b!i32)
    Network(url!str)
    Cleanup
}

v:current_task!Task = Compute(10, 20)

scan current_task {
    IO(f) -> {
        echo("Dosya: {f}");
    }

    Compute(a,b) when a>0 && b>0 -> {
        v:result = a + b
        echo("Compute sonucu: {result}");
    }

    Network(url) -> {
        echo("Adres: {url}");
    }

    Cleanup -> {
        echo("Temizlik işlemi");
    }

    else -> {
        echo("Bilinmeyen görev");
    }
}
```

**Pattern binding kapsamı:** `IO(f)` eşleştiğinde `f`, yalnızca ilgili branch gövdesinde kullanılabilir. `Compute(a,b)` için de `a` ve `b) aynı şekilde yalnızca o branch'e aittir. Bu isimler dış kapsama taşınmaz ve başka branch'lerin binding'leriyle çakışmaz.

**Guard (`when`):** Önce varyant/pattern eşleşmesi yapılır; ardından `when` koşulu değerlendirilir. Guard doğruysa gövde çalışır. Guard yanlışsa o pattern kolu seçilmez ve tarama sonraki uygun pattern'lerle devam eder. Guard ifadesinin türü `bool` olmalıdır.

#### C) SELECT içinde SCAN kullanımı

İki yapı iç içe kullanılabilir. Dıştaki `select` genel işlem yolunu, içteki `scan` ise seçilen yolun içindeki tür/varyantı belirler.

```nexus
select(choice) {
    1 | 2 -> scan current_task {
        IO(f) -> {
            echo("Dosya işlemi: {f}");
        }

        Compute(a,b) when a>0 && b>0 -> {
            v:result = a + b
            echo("Compute sonucu: {result}");
        }

        Network(url) -> {
            echo("Ağ işlemi: {url}");
        }

        Cleanup -> {
            echo("Temizlik işlemi");
        }

        else -> echo("Bilinmeyen görev")
    }

    3..5 -> {
        echo("Fast path branch");
    }

    default -> {
        echo("Geçersiz seçim");
    }
}
```

Burada dıştaki `select` yalnızca `choice` değerine bakar. Değer 1 veya 2 olduğunda ilgili branch içindeki `scan` çalışır. `scan` ise `current_task` değerinin hangi varyant olduğunu bulur.

#### D) SCAN ve diziler

`scan` subject'i bir dizi olduğunda dizi elemanları üzerinde pattern taraması yapılabilir. Her eleman, ilgili pattern'lerle eşleştirilir. Bu kullanım, tek bir enum değerini taramaktan farklı olarak sequence/iterator akışı gerektirir.

```nexus
v:loop_tasks!Task[] = [Compute(1,2), IO("a.txt"), Cleanup]

scan loop_tasks {
    Compute(a,b) -> loop(i, 0..2) {
        echo("Compute loop: {i}, değerler: {a}+{b}");
    }

    IO(f) -> {
        echo("Dosya okundu: {f}");
    }?;

    Cleanup -> echo("Temizlik yapılıyor")

    else -> echo("Bilinmeyen görev")
}
```

Dizi kullanımında pattern binding'leri ilgili elemanın eşleşmesi sırasında oluşturulur. Derleyici bu modu OIR'de iterator ve loop kontrol akışıyla temsil eder.

**Açık semantik notu:** Dizi taramasında `else` kolunun her eşleşmeyen eleman için mi çalışacağı, yoksa tüm dizi taramasında hiçbir eşleşme bulunmadığında bir kez mi çalışacağı ayrıca kesinleştirilecektir. Bu davranış netleşmeden derleyiciye varsayılan bir yorum yüklenmemelidir.

#### E) Derleyici ve OIR davranışı

Parser, `select` ve `scan` için ayrı AST düğümleri üretir. Analyzer pattern türlerini, binding sayısını/türlerini, guard koşullarını, tekrar eden pattern'leri ve enum/sealed type kapsamını doğrular.

OIR aşamasında:

- `select` sabit ve uygun tamsayı pattern'lerinde jump table'a dönüştürülebilir.
- Aralıklar veya jump table için uygun olmayan pattern'ler karşılaştırma/dallanma zinciriyle işlenebilir.
- `scan` önce tür/varyant etiketini kontrol eder; yalnızca eşleşme doğrulandıktan sonra payload alanlarını çıkarır.
- `when` guard'ı pattern eşleşmesinden sonra ayrı bir koşullu dallanma olarak uygulanır.
- Her branch normal tamamlandığında ortak çıkış bloğuna bağlanır. `ret`, `break` veya `continue` ile sonlanan branch'ler kendi kontrol aktarımını korur.
- Hedef işlemci jump table desteklemiyorsa Codegen aynı davranışı karşılaştırma ve dallanma komutlarıyla üretir.

Özetle: `select` **değer seçer**, `scan` ise **yapı/varyant eşleştirir**. İkisi statement tabanlıdır ve birbirlerinin yerine kullanılmak zorunda değildir.

Ayrıntılı tasarım: [NexusFlow Scan Select Syntax Spec.md](scan-select.md)

### 5.3.2 NEXUSFLOW: ÇOKLU KURAL İŞLEYİCİ (MULTI-RULE ENGINE)

Multi-Rule Engine, fonksiyonun ön koşullarını topluca doğrular ve koşullara bağlı trigger'ları/aksiyonları yönetir. Kural kümeleri `rules` ile tanımlanır ve `apply rules(...)` ile fonksiyon akışına uygulanır.

#### 1. Kural tanımı

```nexus
rules CNC_Safety(w, h, tool) {
    # Bariyerler: tümü test edilir, hatalar birlikte raporlanır.
    w > 2800 :=> "Genişlik sınırı aşıldı";
    h > 2100 :=> "Yükseklik sınırı aşıldı";

    # Normal trigger kuralları: eşleşenlerin tamamı kaydedilir.
    (w == h) -> SquareMode;
    tool == "Diamond" -> HighSpeed;

    # İsteğe bağlı özel kurallar:
    always -> LogMetrics;
    default -> StandardSettings;
}
```

#### 2. Bariyerlerin toplu değerlendirilmesi

Bir RuleSet içindeki bütün `:=>` bariyerleri değerlendirilir. Koşulu doğru olan her bariyerin mesajı hata listesine eklenir. İlk hatada durulmaz.

- Hiç hata yoksa trigger değerlendirmesine geçilir.
- Bir veya daha fazla hata varsa fonksiyon durur ve tüm hata mesajları birlikte raporlanır.
- Bariyer hatası oluştuğunda o RuleSet'in trigger'ları, `on` handler'ları ve normal fonksiyon akışı çalıştırılmaz.

Örneğin hem genişlik hem yükseklik sınırı aşılmışsa iki mesaj da raporlanır; fonksiyon tek bir başarısızlık sonucu ile durdurulur.

#### 3. Trigger ve on handler'ları

Bariyerlerin tamamı başarılıysa bütün normal trigger koşulları değerlendirilir. Birden fazla koşul doğruysa tüm trigger adları kaydedilir; yalnızca ilk eşleşme seçilmez.

```nexus
f:buildPart(w, h, tool) {
    apply rules(CNC_Safety(w, h, tool));

    on CNC_Safety.SquareMode {
        v:angle = setAngle(90);
    }

    on CNC_Safety.HighSpeed {
        v:rpm = 18000;
    }

    cut(rpm, mode, angle);
}
```

`on` blokları derleme sırasında ilgili RuleSet/trigger çiftiyle eşleştirilir. İlgili handler'lar, başarılı `apply rules` değerlendirmesinin parçası olarak çalışır. Birden fazla trigger eşleşirse handler'lar kaynak sırasına göre yürütülür. Handler tanımlanmamış trigger hata değildir; yakalanmamış olay olarak kalır.

#### 4. Birden fazla apply rules

`apply rules` çağrıları kaynak kod sırasıyla yürütülür. Önceki RuleSet başarılıysa sıradaki değerlendirilir. Herhangi bir RuleSet bariyer hatası üretirse o RuleSet'in bütün bariyer mesajları raporlanır; sonraki `apply rules` çağrıları ve fonksiyonun normal akışı çalıştırılmaz.

#### 5. always ve default (isteğe bağlı)

İkisi de zorunlu değildir. Ok operatörlü biçimde sağ taraf bir **trigger adıdır**:

```nexus
always -> LogMetrics;
default -> Success;
```

- `always -> LogMetrics;`: Bariyer aşaması başarılı olan her uygulamada `LogMetrics` trigger'ını üretir.
- `default -> Success;`: Hiçbir normal trigger eşleşmediğinde `Success` trigger'ını üretir. Bu trigger, `on RuleName.Success { ... }` ile yakalanabilir.
- Mevcut Parser gramerinde `always` ve `default` yalnızca ok biçimini kabul eder; sağ taraf tek bir statement olarak ayrıştırılır. Blok biçimindeki `always { ... }` / `default { ... }` kullanımı henüz desteklenmez.
- `always` ve `default` tanımları isteğe bağlıdır; ikisi de yoksa otomatik bir işlem oluşmaz.

#### 6. Derleyici temsili

Parser; `AST_RULESET_DECL`, `AST_RULE_BARRIER`, `AST_RULE_TRIGGER`, `AST_RULE_ALWAYS`, `AST_RULE_DEFAULT`, `AST_APPLY_RULES` ve `AST_ON_BLOCK` düğümlerini oluşturur. Analyzer isim çözümlemesi, argüman/tip uyumu, yinelenen trigger adları ve handler eşleşmelerini doğrular.

Semantic AST bütünlük kuralları:
- RuleSet adı zorunludur; parametre listesi yalnızca değişken bildirimlerinden oluşur.
- `m:` immutable, değişken ve `group` bildirimleri boş/eksik isim taşıyamaz; bu kural harici AST girdileri için de Semantic tarafından uygulanır.
- Bariyer düğümünde koşul ve tanı mesajı; trigger düğümünde koşul ve aksiyon/olay adı zorunludur.
- Bariyer ve trigger koşulları bool olmalıdır; bariyer mesajı `str` olmalıdır.
- `always` / `default` düğümlerinde aksiyon/olay adı zorunludur. Aynı RuleSet içinde trigger olay adları yinelenemez.
- `apply rules` bir RuleSet adı taşımalıdır. `on` bloğu RuleSet adı, olay adı ve gövde gerektirir.
- Bu yapısal koşullar dışarıdan üretilmiş AST'lerde de Semantic tarafından doğrulanır; eksik alanlar sessizce atlanmaz.
- İkili ifadeler ve Nexus Flow operatörleri iki operand gerektirir; eksik sol/sağ düğüm dışarıdan oluşturulmuş AST'de de reddedilir.
- Döngü AST'si geçerli bir döngü türü ve gövde gerektirir. Foreach biçimi iterator ile collection alanlarının ikisini de taşımalıdır; koşullu döngü koşulsuz bırakılamaz.
- Cast düğümü kaynak değer ve hedef tip düğümünün ikisini de gerektirir. Reserved `AST_UNPACK` düğümü Parser tarafından üretilmez; geriye dönük AST uyumluluğunda kaynak ifadesi zorunludur.

OIR Builder, her bariyer için koşul dallanması ve hata biriktirme adımı üretir. Tüm bariyerler test edildikten sonra hata listesi boş değilse bütün kayıtlar raporlanır ve ayrı bir `RuleSetFailureExit` yoluna gidilir; bu yol normal `RETURN` ile aynı değildir. Hata yoksa bütün normal trigger koşulları birer kez değerlendirilir ve sonuçları SSA boolean değerleri olarak saklanır. Ardından eşleşen `on` handler'ları kaynak sırasıyla koşullu bloklar halinde yürütülür. Sonrasında varsa `always`, normal trigger eşleşmemişse varsa `default` aşaması çalışır. Canlı başarılı yollar `ApplyContinue` bloğunda birleştirilir.

Trigger adları Analyzer aşamasında sabit kimliklere çözülür; OIR'ın çalışma zamanında metin karşılaştırması yapması gerekmez. Handler gövdesi `ret` veya başka bir sonlandırıcı kontrol akışı içerirse sonraki handler'a yapay bir CFG bağlantısı kurulmaz. Hata biriktirme işlemlerinin nihai opcode/runtime ABI karşılığı ayrıca belirlenecektir.

> Not: `group` içindeki `rules ... => group { ... }` biçimi temel `rules Name(params) { ... }` sözdiziminden ayrı bir organizasyon katmanıdır; ayrı lowering/çözümleme adımı olarak ele alınacaktır.

Ayrıntılı AST, Analyzer ve OIR semantiği: [Multi-Rule Engine Formal Specification](multi-rule-engine.md).

---

### 5.4 Group ve Group Metotları

`group Name { ... }`, ilişkili fonksiyonları, metot takma adlarını, Group'a ait nominal türleri ve iç Group'ları tek bir ad alanında toplar. Group bir sınıf/nesne allocation mekanizması değildir; instance dispatch yalnızca Group içinde tanımlanan nominal tür ile ilişkilendirilen metotlarda oluşur.

**Temel sözdizimi:**

```nxf
group Storage {
    struct:Storage {
        v:value!i32
    }

    # Instance method: ilk parametre self olmalıdır.
    open => f:open_impl(self) {
        self.value = 1;
        ret;
    }

    # Static method: self parametresi yoktur.
    parse => f:parse_impl(text!str) {
        ret;
    }

    # Group'a doğrudan ait fonksiyon (method alias değildir).
    f:version()!u32 { ret 1; }

    default {
        echo("Storage default action");
    }
}

v:storage!Storage;
storage.open();
Storage.parse("config");
Storage.version();
Storage; # default metodu çağırır
```

**Metot eşleştirme ve çağrı kuralları:**
- `public_name => f:implementation(...) { ... }` biçiminde sol taraf çağrılan metot adıdır; sağ taraf gerçek fonksiyon implementation'ıdır.
- Instance method için ilk parametre `self` olmalıdır. `self` türü, Group'a ait nominal Struct tanımından çıkarılabilir veya açıkça `self!Storage` yazılabilir. `self` ilk sırada değilse ya da açık tür Group türüyle uyuşmuyorsa Semantic hatasıdır.
- Static method `self` parametresi içermez. Instance üzerinden static method çağrısı ve tür/Group adı üzerinden instance method çağrısı reddedilir.
- Çağıran `self` argümanını vermez; receiver otomatik geçirilir. Named argüman eşleştirmesi `self` sonrasındaki ilk açık parametreden başlar; `self:` adı çağırana açık değildir.
- Positional ve named argümanlar parametre sayısı, isim, tekrar, çakışma ve tür uyumu açısından denetlenir. Fazla positional argüman ve bilinmeyen/tekrarlanan named argüman reddedilir. Default parametreler eksik bırakılabilir; default initializer parametre türünü infer eder ve çağrıdaki açık argümanlar bu infer edilmiş türle uyumlu olmalıdır. Mevcut grammar aynı parametrede hem açık tür hem default initializer yazımını desteklemez. Variadic `...` son parametredir; safe reference ve safe reference içeren değerler variadic tail'e geçirilemez.
- Public method alias adları benzersizdir. Implementation function adı başka alias'la veya Group içindeki doğrudan fonksiyonla çakışamaz. Overload desteklenmez.
- Group içindeki Struct/Enum/Union türleri Group scope'una aittir. Dış scope ve nested Group bu türleri otomatik olarak devralmaz; nested Group kendi türlerini tanımlar.
- `default { ... }` Group'ın varsayılan dispatch gövdesidir. Bare Group expression `Storage;` bu metodu çağırır; `default` yoksa bare Group dispatch hatadır.
- `child => group { ... }` nested Group tanımlar; `Storage.child.method(...)` biçiminde erişilir.

**Nested Group örneği:**

```nxf
group Database {
    sql => group {
        connect => f:connect_impl(self, path!str) { ret; }
    }
    memory => group {
        clear => f:clear_impl() { ret; }
    }
}

Database.sql.connect("app.db");
Database.memory.clear();
```

**Semantic sözleşmesi:** Parser; Group, nested Group, method alias, direct function, nominal type ve default gövdesi için AST üretir. Semantic; alias/implementation uniqueness, Group type scope, `self` receiver visibility/type/order, static/instance dispatch, hidden receiver exclusion, positional/named/default/variadic argument binding ve tür uyumunu doğrular. Overload desteklenmez; public alias adları benzersizdir. OIR/Verifier ve target ABI/runtime dispatch sonraki aşamalardır.

### 5.5 Relocate (`_>`)

Relocate operatörünün normatif davranışı Bölüm 4.1.1'de tanımlanır. `_>` kaynak kod konumundan ilerideki başka bir kapsamda tanımlanacak Handler masasına veri ve sahiplik yönlendirir; yürütme sırasını değiştirmez. Başarılı relocation sonrasında eski kaynak binding kullanılamaz. `->` ile işlem akışına aktarma ve `_>` ile başka masaya relocation ayrı işlemlerdir.

### 5.6 Named Thread Block

Nexus Flow'da isimlendirilmiş thread çalışma gövdesi şu biçimdedir:

```nexus
(worker)>{ 
    v:value = 7;
}
```

- `worker` blok kimliğidir; `>{` özel tokenı thread bloğunu açar.
- Parser bunu `AST_THREAD_BLOCK` düğümüne dönüştürür; isim ve gövde AST'de korunur.
- `worker`, Semantic aşamasında tutulan thread payload listesinde kayıtlı kimliktir. `spawn(worker)` bu listeden tam gövdeyi çözer; Thread modülü gövdenin tamamını yeni thread'in yürütme bağlamına aktarır. Gövde ana akışta ayrıca yürütülmez. `spawn(worker_fn)` ise sıfır parametreli bir fonksiyon girişini thread içinde çalıştırır.
- Thread bloğu dışındaki bir `SLOT_VAR`'a doğrudan erişemez. Dış değişkenin değerini kullanmak gerekiyorsa açıkça `copy(...)` ile yakalanmalıdır; örneğin `(local) <- copy(outer);`. `copy(...)` thread payload bağlamında tam olarak bir kaynak expression alır; argümanı içindeki dış değişken kullanımları payload capture listesine alınır. Aynı sembol birden fazla kez kopyalansa da listede tek kayıt tutulur. Doğrudan dış değişken erişimi Semantic hatasıdır. Payload içindeki yerel değişkenler capture edilmez.
- Capture, `spawn(worker)` anında dış değişkenin **değer snapshot'ını** payload'a alır; çağıran thread'in stack adresi canlı referans olarak taşınmaz. Pointer değişkeni capture edilirse yalnızca pointer değeri kopyalanır, gösterdiği bellek deep-copy edilmez. Paylaşımlı bellek veya sahiplik aktarımı gerekiyorsa ilgili memory/Thread API sözleşmesi kullanılmalıdır. Her explicit-copy dış identifier annotation'ı SemanticResult içinde `SEMANTIC_RESULT_ANNOTATION_FLAG_THREAD_CAPTURE` ile işaretlenir. Gerçek snapshot ve payload'a yerleştirme Thread runtime/OIR-Codegen sorumluluğundadır.
- Explicit `copy(...)` capture, safe reference'ları ve Semantic tarafından izlenen allocation-derived handle/address değerlerini reddeder; pointer/handle değerini kopyalamak backing allocation'ın lifetime'ını uzatmaz veya sahipliği devretmez. İzlenmeyen raw pointer değerleri ise raw-pointer riskleriyle değer olarak kopyalanır; bu işlem onlara safe-reference garantisi kazandırmaz.
- Her isimli thread bloğu listeye bir kez kaydedilir; aynı isimle ikinci tanım Semantic hatasıdır. `spawn` tek bir identifier alır: identifier kayıtlı bir `thread_block` adı veya sıfır parametreli fonksiyon olmalıdır. Bilinmeyen ad, hatalı argüman türü veya hatalı argüman sayısı Semantic hatasıdır.
- Thread bloğu bağımsız payload'dır; başka bir `thread_block` içinde tanımlanamaz. İç içe thread blokları Semantic hatasıdır.
- Thread payload'ın lexical scope'unu kendi child `AST_BLOCK` düğümü yönetir; Core `AST_THREAD_BLOCK` için ikinci bir scope açmaz.
- `spawn(worker)` ve `spawn(worker_fn)` normal Thread modül API çağrılarıdır; Core özel spawn intrinsic'i üretmez. Fonksiyon parametreli ise bu biçimde argüman aktarımı yoktur; payload veya ayrı Thread argüman API'si gerekir. İsimli payload'ın çözülmesi, thread oluşturma, payload aktarımı, scheduling ve yürütme garantisi Thread runtime/ilerideki OIR-Codegen entegrasyonunun sorumluluğundadır.
- `mode` ve `timeout` AST alanları şimdilik ayrılmıştır ve Parser bunları `NULL` bırakır. Bu alanlara ait syntax henüz tanımlanmamıştır.





---

## Bölüm 6. FONKSİYONLAR (FUNCTIONS)
| Açıklama | Tanımlama | Syntax |
| -------- | --------- | ------
* **Main** | `f:main(argc, argv)!i32 { ... }` |
  
**Process CLI argument contract (normative):** The entry function's `argc` is the number of command-line arguments excluding the executable path; `argv` is a dynamic one-dimensional `str[]` in the same order, also excluding executable path. `argc == len(argv)`; empty invocation gives 0 and an empty array; no NULL sentinel. Runtime creates both before calling `main`; AST treats them as ordinary parameters. Runtime boundary strings are UTF-8. Windows/POSIX adapters normalize platform command-line behavior; bare-metal may supply an injected vector or empty values. Semantic validation and runtime adapters are not yet implemented. 
* **Tanımlama:** | `f:fonksiyon_adi(params)!i32 { ... }` | `fonksiyon_adi(params) { ... }`
* **Tanımlama:** | `f:fonksiyon_adi(a, ...)!i32[] { ... }` | `fonksiyon_adi(a, ...) { ... }` 
* **Zorlama:** | `f:topla(a!i32, b!i32)!i32 { ... }` |  `topla(a, b) { ... }`
* **Varsayılan Parametreler:** | `f:topla(a:10, b:20)!i32 { ... }` | `topla(a:10, b:20) { ... }` 
* **Lambda:** | `f:[value, &borrowed](a, b) > a*b;` | `v:kare = f:[value](a, b) > value*a;`
* **Anonim:** | `f:(a, b){...}` | `open => f:(a, b){...}` Group içinde
* **Extern Tanımlama:** | `exf:fonksiyon_adi(a!i32, ...)!i64 { ... }` | `fonksiyon_adi(a, ...) { ... }`
* **Generic:** | Generic type-parameter grameri henüz normatif değil | Mevcut Parser generic parameter listesi desteklemez 
---

**Parametre ayrımı:** Fonksiyon bildirimindeki `a:10` bir varsayılan parametre değeridir. Çağrıdaki `topla(a:10, b:20)` ise isimli argümanlardır. Bunlar aynı token biçimini kullansa da farklı Parser bağlamlarında farklı AST düğümleri üretir. Fonksiyonlar şu an tek bir dönüş tipi taşır; çoklu dönüş tipi grameri tanımlı değildir.

**Default parametre Semantic kontratı:** Varsayılan initializer'ı olan parametreler, parametre listesinin sonunda kesintisiz bir suffix oluşturmalıdır; zorunlu parametre default parametreden sonra gelemez. Çağrıda bu suffix'ten parametreler atlanabilir, ancak default öncesindeki zorunlu parametreler sağlanmalıdır. Açıkça verilen değerler normal parametre türü kontrolünden geçer. Default ifadelerinin çağrı noktasında üretilmesi OIR/lowering sorumluluğudur.

**Lambda capture sözdizimi ve kapsamı (SEM-008):** Capture listesi `f:` ile parametre listesinin arasında yer alır. Liste yoksa lambda dış kapsamdaki değişkenleri kullanamaz; örtük capture yapılmaz. Liste boşsa `f:[](...)` biçimi aynı açık-kapsam kuralını belirtir.

```nexus
f:main() {
    v:base!i32 = 10;
    v:scale!i32 = 3;

    # Değer capture: lambda oluşturulurken değer kopyalanır.
    v:by_value = f:[base](n!i32) > base * n;

    # Referans capture: doğrudan çağrıda borrow çağrı sonunda biter.
    v:result = (f:[&scale](n!i32) > scale * n)(4);

    # Closure saklama: borrow, closure binding'inin kapsamı sonuna kadar sürer.
    v:stored = f:[&scale]() > scale;

    # Birden fazla referans capture: her iki borrow da closure ömrünce tutulur.
    v:combined = f:[&base, &scale]() > base * scale;

    # Boş liste: dış değişken kullanımı yoktur.
    v:constant = f:[]() > 42;

    {
        # İç scope closure: base/scale borrow'ları bu blok sonunda bırakılır.
        v:short_lived = f:[&base, &scale]() > base + scale;
    }
    # short_lived sona erdi; base ve scale yeniden değiştirilebilir.
    base = 12;
    scale = 4;
}
```

Kurallar:
- `[name]` yalnızca kopyalanabilir normal değerler içindir; lambda kendi yerel binding'ini kullanır ve dış değişkenin sonraki değişikliklerinden etkilenmez.
- `[&name]` salt-okunur ödünç alır. Doğrudan/anında çağrıda kullanılabilir. Ayrıca `v:callback = f:[&name]() > ...;` biçiminde, yakalanan değişkenle aynı veya daha kısa ömürlü bir binding bildiriminin initializer'ında saklanabilir. Bu durumda borrow, `callback` değişkeninin kapsamı bitene kadar sürer. Closure döndürülemez, başka değişkene kopyalanamaz/atanamaz ve fonksiyona argüman olarak geçirilemez. Daha uzun ömürlü veya dolaylı depolama reddedilir. Closure yaşadığı sürece yakalanan değişken değiştirilemez; closure kapsamı bittiğinde borrow serbest bırakılır.
- Bir closure birden fazla `&name` yakalayabilir. Her capture ayrı borrow origin olarak izlenir; closure binding'i sona erdiğinde tüm origin'ler bırakılır. Kaynaklardan herhangi birinin ömrü closure binding'inden kısa ise saklama reddedilir.
- Closure yalnızca doğrudan bir değişken bildiriminin initializer'ında saklanabilir. Tuple/array/struct/Map/başka ifade içine sararak saklamak dolaylı depolamadır ve reddedilir.
- Kontrol akışı birleşiminde closure'ın var olabileceği herhangi bir devam yolunda capture borrow'u aktifse, birleşim sonrasında kaynak üzerinde yazma engellenir. Closure'ın sona erdiği bütün yollar kanıtlanmadan borrow erken bırakılmaz.
- Aynı isim capture listesinde birden fazla yazılamaz. Lambda parametresi dış isimle çakışıyorsa parametre yerel gölgeleme yapar; ayrıca capture listesine eklenmemelidir.
- Allocation handle, sahiplik taşıyan değer ve safe-reference değeri normal value/reference capture ile kopyalanamaz. Sahiplik/move capture ve closure temizliği bu aşamanın kapsamı dışındadır.
- İç içe lambda dış lambda'nın capture'ını otomatik devralmaz; her lambda kendi kullandığı dış isimleri açıkça capture etmelidir.

Geçersiz örnekler:

```nexus
v:implicit = f:() > outer;              # örtük capture
v:copy = stored;                       # referans capture içeren closure kopyalanamaz
ret stored;                             # referans capture içeren closure döndürülemez
v:pair = (stored, 1);                   # tuple/aggregate içine gizlenemez
consume(stored);                        # escape sözleşmesi olmayan çağrıya geçirilemez
v:duplicate = f:[x, x]() > x;           # yinelenen capture
v:resource = f:[buffer_handle]() > 1;   # sahiplik handle'ını kopyalama
```

Bu kurallar Semantic aşamasında doğrulanır. Closure nesnesinin fiziksel yerleşimi, değer kopyalarının runtime temsili ve closure destruction/codegen davranışı henüz uygulanmış sayılmaz. Ayrıca bu aşamada lambda ifadesinin türü hâlâ `any` olarak kaydedilir; saklanan closure'ın callback türüne bağlanması ve değişken üzerinden çağrılması henüz desteklenmez. Doğrudan `(f:[&name](...) > ...)(...)` çağrısı desteklenir.

**Pointer/reference örnekleri:**

```nexus
nt:BytePtr = *u8;
v:buffer!*u8;
f:read(buffer:*u8, size!u32)!*u8 {
    ret buffer;
}
f:inspect(value:&Point)!bool {
    ret true;
}
```

Parser pointer/reference yazımlarını type-name string alanlarında korur. Bu, syntax/AST taşımasını sağlar; güvenli dereference, mutable borrow, lifetime ve ownership doğrulaması anlamına gelmez.

**Adres tabanlı Struct instance kuralı:** Struct instance bir aggregate kopyası değil, adresle tanımlanan depolama nesnesidir. Struct ataması, parametre/return aktarımı ve instance method receiver bağlaması aynı instance adresini korur; alanların otomatik kopyalanması yapılmaz. Object Group metodundaki `self`, çağıran instance'ın adres tabanlı receiver alias'ıdır. Bu kural örtük heap allocation anlamına gelmez; literal hedef storage'a initialize edilir ve storage kaynağı açık Semantic/OIR sözleşmesiyle belirlenir. `*T`, `**T` ve `&T` pointer/reference yazımlarının nullability, mutability, aliasing, dangling ve borrow/lifetime kontrolleri ayrı Semantic işi olarak kalır.

### İfade gövdeli anonim fonksiyonlar

`f:(parametreler) > ifade` biçiminde `>` sonrasındaki ifade fonksiyon gövdesidir ve fonksiyonun dönüş değerini oluşturur. Bu kısa biçimde ayrıca `ret` yazılmaz. Örneğin:

```nexus
v:carp = f:(a, b) > a * b;
v:kare = f:(a) > a * a;
v:topla = f:(a!i32, b:10) > a + b;
```

Lambda parametreleri de isimli fonksiyon parametreleriyle aynı varsayılan değer biçimini kullanır. `b:10` varsayılan initializer'ıdır; default parametreler listenin sonunda kesintisiz bir suffix oluşturur ve zorunlu parametre daha sonra gelemez. Varsayılan ifade yalnızca çağrıda ilgili argüman verilmediğinde değerlendirilir. Lambda parametreleri için Parser AST ve Semantic sıralama kontrolü uygulanır; lambda değerlerinin callback tipine bağlanması ve çağrılabilir değer olarak çalıştırılması ayrı callback/closure sözleşmesine tabidir.

Bu biçim AST içinde `AST_LAMBDA` olarak tutulur; `body_is_expression` işaretlenir ve `body` doğrudan ifade düğümüdür. Parser bu ifade için sentetik `AST_RETURN` üretmez. Blok gövdeli anonim fonksiyon (`f:(a,b) { ... }`) ise `AST_LAMBDA` olarak kalır ve dönüş gerektiğinde blok içinde açık `ret` kullanılır. İfade gövdesinin dönüş tipi Semantic aşamasında çıkarılır/doğrulanır; Parser veya AST varlığı tek başına bu tip kontrolünün tamamlandığı anlamına gelmez.

İfade gövdeli isimli fonksiyon (`f:name(...) > ifade`) bu belgede normatif bir tanımlama biçimi değildir. Mevcut Parser uyumluluk incelemesi tamamlanana kadar bu yazım yeni dil özelliği olarak kullanılmamalıdır.

---

### Generic Fonksiyonlar — Tasarım Açığı

`f:sum(a!t, b!t)!t` biçiminde `t` type-name yazımı AST type-name string alanlarında korunur; ancak Semantic henüz `t` için generic binding, scope, unification ve inference yapmaz. Bu nedenle generic fonksiyonlar uçtan uca desteklenmiş sayılmaz. Açık `<T>` parameter-list syntax'ı normatif değildir; örtük type-variable modeli netleştirilmeden eklenmemelidir.

---


## Bölüm 7. VERİ YAPILARI (DATA STRUCTURES)**

###  VERİ YAPILARI (STRUCTURES)
- struct: Veri gruplama (Varsayılan hizalı)
- !struct: Bellek paketleme (Packed/No-padding)
- enum: Durum ve veri taşıyan seçenekler
- union: Paylaşımlı bellek alanları
- nt:newtype Tip takma adları (Typedef)

####  7.1 `struct` (Veri Paketi)**

NexusFlow'da `struct` varsayılan olarak en verimli hizada (aligned) saklanır. 
Ancak donanım sürücüsü yazarken `!struct` (Hard-Pack) kullanarak hizalamayı (padding) kapatabilirsin.

```
# Standart Struct
struct:Point {
    v:x!i32,
    v:y!i32
}

# Hard-Packed Struct (Donanım/Kernel için)
# Bellekte hiç boşluk bırakmaz, tam 5 byte yer kaplar.
!struct:NetworkPacket {
    v:id!u8,
    v:data!u32
}

```

#### 7.2 `enum` — Varyantlar, payload ve discriminant

Enum, adlandırılmış varyantlardan oluşan bir türdür. Varyant payload taşıyabilir veya yalnızca bir tag olabilir. Enum türü `enum:Name` bildirimiyle tanımlanır; `nt:enum: Name` biçimi de NewType önekli enum bildirimidir.

```nxf
enum:Task {
    Idle,
    Running(pid!u32),
    Failed(code!u16),
    Finished
}

v:current!Task = Task.Running(1024);
```

**Declaration ve payload kuralları:**
- Enum tür adı boş olamaz; görünür scope içinde tür adı benzersiz olmalıdır.
- Variant adları enum içinde boş olamaz ve benzersiz olmalıdır.
- Payload alan adları ilgili variant içinde boş olamaz ve benzersiz olmalıdır; her payload alanı bir tür taşımalıdır.
- Bilinmeyen adlandırılmış türler ve geçersiz recursive type expression'lar reddedilir.
- Constructor çağrısı `EnumType.Variant(...)` biçimindedir. Positional payload alanları bildirim sırasına, named payload alanları alan adına göre eşleştirilir. Bilinmeyen/tekrarlanan alan, eksik alan, fazla argüman veya tür uyuşmazlığı Semantic hatasıdır.

**Enum `scan` kuralları:**
- Constructor pattern, subject ifadesinin enum türüne göre çözülür; bilinmeyen variant veya enum olmayan subject üzerinde enum constructor pattern reddedilir.
- `Variant(a,b)` payload binding'leri alanların bildirim sırasındaki türlerini alır. Yanlış binding sayısı veya payload taşıyan variant'ın payload'sız eşleştirilmesi reddedilir.
- Payload taşımayan variant yalnızca yalın `Variant` biçiminde eşleştirilebilir.
- Aynı unguarded variant arm'ının yinelenmesi hatadır. `when` guard'ı bulunan arm, exhaustive coverage hesabında variant'ı tek başına kapatmaz.
- Bütün variant'lar unguarded biçimde kapsanmalı veya bir `else` arm bulunmalıdır. Eksik variant'lar Semantic tanısıyla bildirilir.

```nxf
enum:Task {
    IO(file!str),
    Compute(a!i32, b!i32),
    Network(url!str),
    Cleanup
}

v:task!Task = Task.Compute(10, 20);

scan task {
    IO(file) -> { echo(file); }
    Compute(a, b) when a > 0 && b > 0 -> { echo(a + b); }
    Compute(a, b) -> { echo(a + b); }
    Network(url) -> { echo(url); }
    Cleanup -> { echo("cleanup"); }
}
```

**Discriminant:** Her variant isteğe bağlı explicit integer discriminant alabilir. İlk implicit değer `0`'dır; sonraki implicit değer önceki çözülmüş değerin bir fazlasıdır. Explicit değer sonraki implicit değer için yeni taban olur.

```nxf
enum:State {
    Idle,                  # 0
    Running(pid!u32) = 4,  # 4
    Paused,                # 5
    Finished = 10,         # 10
    Failed                 # 11
}
```

- Discriminant değerleri enum içinde benzersiz olmalıdır.
- Semantic constant evaluator integer literal ve compile-time unary `+`/`-`, binary `+`, `-`, `*`, `/`, `%` ifadelerini kabul eder; identifier, float ve runtime expression reddedilir.
- Çözümleme aralığı signed 64-bit (`INT64_MIN..INT64_MAX`) değeridir. `INT64_MAX` sonrasındaki implicit increment hatadır; sonraki explicit değer diziyi yeniden başlatabilir.
- AST hem optional expression'ı hem de çözülmüş signed değeri korur. Bu, enum'un fiziksel storage width'ünün 64-bit olduğu anlamına gelmez; layout/representation OIR ve target ABI sorumluluğudur.
- Bu declaration, constructor, payload binding, exhaustiveness ve discriminant Semantic kuralları regression testleriyle doğrulanmıştır. OIR representation ve bağımsız Verifier kuralları sonraki aşamadır.

#### 7.3 `union` — C benzeri ortak bellek

Union üyeleri aynı storage alanını paylaşır. Bu yapı özellikle ABI, sistem, kernel ve driver kodunda düşük seviyeli veri yorumlama için kullanılır.

```nxf
union:Word {
    v:whole!u32,
    v:low!u16
}

v:word!Word;
word.whole = 0x12345678;
v:low_part!u16 = word.low; # aynı storage farklı üye türüyle okunur
```

**Union Semantic sözleşmesi:**
- Union adı ve üye adları boş olamaz; üye adları benzersiz olmalıdır.
- Her üye açık bir tür taşımalıdır; bilinmeyen tür ve geçersiz recursive type expression reddedilir.
- Bütün üyeler aynı storage alanını paylaşır. Bir üyeye yazma ortak storage'ı değiştirir.
- Semantic aktif üye takibi yapmaz. Başka bir üyeyi okumak, son yazılan üyenin türüne göre engellenmez; seçilen üyenin bildirilen türüyle yorumlanır.
- Üyeler arası okuma portable tür dönüşümü değildir. Sonuç object representation, endianness, alignment, padding ve target ABI'ye bağlıdır; her hedefte anlamlı veya güvenli olduğu garanti edilmez.
- Struct'tan farklı olarak Union için her üye ayrı bir instance alanı değildir. Fiziksel boyut, alignment ve OIR layout sonraki aşamaların sorumluluğudur.

Bu C-like shared-storage Semantic sözleşmesi ve geçersiz üye/tür kontrolleri regression testleriyle doğrulanmıştır. Fiziksel layout, ABI ve OIR lowering henüz tamamlanmamıştır.

####  7.4 `nt:` (NewType)(Typedef)**

Karmaşık tipleri kısaltmak veya semantik isimler vermek için kullanılır.

```
nt:Addr = u64;

nt:struct: point {
    v:x!i32,
    v:y!i32
}

v:val!point = {25, 23};

```

**Callback / function type (fonksiyon türü):**

Fonksiyon türü, bir fonksiyonun parametre ve dönüş imzasını ifade eder. İmza biçimi `f:(parametreler)!DönüşTipi` şeklindedir. Bu ifade tek başına fonksiyon gövdesi oluşturmaz; `>` işareti yalnızca lambda/anonim fonksiyon gövdesini başlatır.

**1. Fonksiyon türü alias'ı**

```nexus
nt:Callback = f:(id!u32)!bool;
```

**2. Fonksiyon türünü doğrudan parametre olarak kullanma**

```nexus
f:apply(callback!f:(id!u32)!bool, id!u32)!bool {
    ret callback(id);
}
```

`callback`, belirtilen imzaya sahip fonksiyon adresini taşır. Çağrı sırasında fonksiyon gövdesi değil, bu adres üzerinden çağrılabilir hedef kullanılır. Fonksiyon adresinin ABI/calling-convention temsili ve imza uyumluluğu Semantic/ABI aşamalarında doğrulanacaktır.

- **Callback değerleri:** Bir named function, `f:(...)!R` veya aynı imzalı NewType callback binding'ine atanabilir. Parametre sayısı/sırası, parametre adları (named argument çağrıları için), türleri, optional parametre yapısı, variadic konumu ve dönüş türü eşleşmelidir. Function designator'ın ifade türü dönüş türü olarak raporlandığından, atama kontrolü doğrudan function declaration imzasını karşılaştırır. İmzası eşleşmeyen fonksiyon reddedilir. Lambda/closure assignment henüz desteklenmez ve callback türüne atanması fail-closed reddedilir; bu, lambda gövdesinin bağımsız Semantic kontrolünden ayrıdır. Named function hedefi callback binding'inde saklanır; aynı hedefin callback alias kopyaları üzerinden taşınması ve tüm kontrol akışlarında aynı hedef olarak kalması durumunda safe-reference dönüşünün parametre kökeni doğrulanabilir. Callback farklı fonksiyonlara atanırsa, unknown callback parametresinden gelirse veya dallar hedef üzerinde uzlaşmazsa dönüş kökeni bilinmez kabul edilir ve safe-reference sonucu fail-closed reddedilir. Döngü, select ve scan birleşimlerinde hedef ancak tüm olası yollarda aynıysa korunur.

**3. İç içe callback türü**

Bir callback'in parametresi de fonksiyon türü olabilir:

```nexus
nt:Predicate = f:(value!i32)!bool;
nt:PredicateHandler = f:(test!f:(value!i32)!bool)!bool;

f:run_test(test!Predicate, handler!PredicateHandler)!bool {
    ret handler(test);
}
```

İç içe imzalar aynı fonksiyon türü gramerini tekrar kullanır. Parametre listesi içindeki virgüller, iç içe parantez derinliği dikkate alınarak ayrıştırılır.

- **İç içe callback tür değişkenleri:** Callback parametre ve dönüş imzaları iç içe fonksiyon türü içeriyorsa `t` değişkenleri aynı çağrıdaki tüm katmanlarda ortak bağlanır. Parametre adları ve variadic şekli eşleşmelidir; farklı nested callback şekilleri veya çelişen `t` bağları reddedilir.

**4. Fonksiyon türü ile lambda arasındaki fark**

```nexus
# Yalnızca tür/imza:
nt:Check = f:(value!u32)!bool;

# Lambda/callable gövdesi:
v:check = f:(value!u32)!bool > (value > 0);
```

İlk örnekte yalnızca fonksiyon türü tanımlanır. İkinci örnekte `>` sonrasındaki ifade lambda gövdesidir. Blok gövdeli anonim fonksiyonlarda `f:(value!u32)!bool { ... }` biçimi kullanılır.

**Uyumluluk:** Kanonik dönüş tipi ayıracı `)!ReturnType` biçimidir. Eski `)>!ReturnType` biçimi geriye dönük uyumluluk için kabul edilir ve AST'nin legacy metin alanında kanonik biçime normalize edilir. Fonksiyon türü AST'de `AST_TYPE_FUNCTION` düğümü ve parametre/dönüş alt ağaçlarıyla temsil edilir. Parser/AST temsili, callback'in ABI uyumluluğu, adres geçerliliği ve yaşam süresi denetimlerinin tamamlandığı anlamına gelmez.
---

## Bölüm 8. Nesne Yönelimli Programlama (Struct & Group)

### Group Metodu (Veri Yapıları ilişkisi)
>**KURAL:** 
> Bir `group`, bir `struct`, `enum`, `union` 'a metot ekleyecekse, isimleri **BİREBİR AYNI** olmalıdır.
> (Struct) Yapı Group içerisinde tanımlanır ise dışarıdan erişilemez. Sadece group metotları kullanılarak ulaşılabilir.
> Nesne metodu için implementation fonksiyonunun ilk parametresi `self` olmalıdır. `self` çağrı noktasında örtük receiver olarak aktarılır; kullanıcı argüman listesinde yer almaz ve named argument olarak verilemez. `self` dışındaki parametreler positional veya named argument ile eşleştirilir. İlk parametresi `self` olmayan metot statiktir ve Group/type adı üzerinden çağrılır; instance üzerinden çağrılamaz. Aynı Group içinde public metot adı benzersizdir; aynı adla overload tanımları desteklenmez.


```
group Oyuncu {
    # struct group içerisinde tanımlanır ise dışarıdan direkt olarak erişilemez,
    # sadece group metotları kullanılarak ulaşılabilir 
    nt:struct:Oyuncu {  
        v:ad!str,
        v:puan!i32,
        v:aktif!bool
    };

    # Yapıcı (Constructor) - Statik Fonksiyon
    yeni => f:(isim)!Oyuncu {
                ret Oyuncu { 
                    ad = isim,
                    puan = 0,
                    aktif = true 
                };
            }

    # Tipi (Oyuncu) belirtilmez (infer edilir).
    puan_arttir => f:(self, miktar) { self.puan = self.puan + miktar;}
    
    # Tek satır metot
    isim_getir => f:(self)> self.ad;
    
    # Alt grouplar isimsiz oluşturulur, üst gruba (dal/üye) ismi ile bağlıdır.
    canta => group{
        envanter => { .... }
        silah => { .... }
    }
    # Oyuncu.canta.envanter()  gibi kullanılır.
    
    default { fonksiyon yada blok }
    
}

// Kullanım:
o1 = Oyuncu.yeni("Ahmet");
o1.puan_arttir(10);
echo(o1.isim_getir()); // Ahmet

```
---

## Bölüm 9. Gelişmiş Inline Assembly (`fastexec{asm{}}`)

### Inline Assembly kodları için:
*fastexec, asm kodları için kapsayıcı, değişken geçişlerinin otomatik olarak yapıldığı ve optimize edici bir bloktur.*
> ASM bildirimi, `asmcall`, `asmjmp` ve düşük seviyeli CPU/GPU/NPU ilkel işlemleri yalnızca `fastexec { ... }` kapsamı içinde kullanılabilir; kapsam dışı kullanım derleme hatasıdır.
> `fastexec` normal Nexus Flow değişken ve ifadelerini de içeren ayrı bir AST yürütme kapsamıdır.
> ASM etiketleri aynı FASTEXEC kapsamı içinde `asmcall`/`asmjmp` ile çağrılabilir.
> etiket isimleri ( _, -, $ ) vs.. gibi işaretler ile başlayamaz

-* Derleyici, aşağıdaki fonksiyonları standart kütüphane çağrısı yerine doğrudan assembly veya özel işlem kodlarına dönüştürür:
    -*   `asmcall("ETIKET")`: Tanımlanmış bir `asm` etiketine (`asm: ETIKET { ... }`) fonksiyon çağrısı (call) yapar.
    -*   `asmjmp("ETIKET")`: Tanımlanmış bir `asm` etiketine koşulsuz sıçrama (jmp) yapar.

-* Bu iki fonksiyon ana asm kodunun içerisine yazılan asm kodlarını çağırmak için call yada jmp ekler.
-* `fastexec` blokları içinde kullanılan `asm` yapısı, artık değişkenleri ve yazmaçları (register) doğrudan yönetebilir.
-* Bu geliştirmelerle artık asm bloklarında şunları yapabilirsiniz:
-*   **Değişken Değiştirme (Variable Substitution):** `%degisken` sözdizimi ile NexusFlow değişkenlerinin bellek adreslerine (stack offset) doğrudan erişim.
-*   **Register Eşleme (Register Mapping):** `%degisken:reg` (örn: `%sayac:rcx`) ile değişken değerlerinin otomatik olarak belirtilen register'a yüklenmesi ve işlem sonunda geri yazılması.
-* codegen..  **Clobber Listesi:** `# clobber: rax, rbx` direktifi ile `asm` bloğu tarafından kirletilecek register'ların otomatik korunması (push/pop).
-* Ham ASM gövdesi Lexer tarafından Nexus Flow token'larına ayrıştırılmaz; byte aralığı korunarak tek bir opaque body token olarak taşınır. Dış ASM `{}` çifti gövde sınırıdır; iç içe `{}` dengelenir, tek/çift tırnak içindeki brace karakterleri ve backslash escape'leri delimiter sayılmaz. Target comment biçimleri derleyici tarafından yorumlanmaz; yorumlarda bulunan brace karakterleri de ham delimiter sayımına dahildir.
-* FASTEXEC doğrulaması değişken bağlama, başlatılma/yazılabilirlik, operand genişliği, register ve bellek çakışması, clobber/live-value, label/call/jump, hedef yeteneği ve ABI/hizalama kontrollerini kapsar. Derleyici ham ASM'nin kanıtlayamadığı davranışları güvenli varsaymaz.


```
# agressif optimizasyon uygulanır.
f:main()!i32 {
    fastexec {
        // Standart değişken tanımlama
        v:a!i32 = 10;
        v:b!i32 = 20;
        v:total!i32 = 0;
        
        asm: CRITICAL_ADD { 
            mov rax, %a      # %a -> [rbp - 8] gibi bir adrese dönüşür
            add rax, %b      # %b -> [rbp - 16]
            mov %total, rax  # %total -> [rbp - 24]
        }
        
        asmcall(CRITICAL_ADD); # Aynı FASTEXEC kapsamındaki etiketi çağırır.
        echo(total); # Çıktı: 30
        # asmjmp("MY_ASM_BLOCK"); # FASTEXEC içinde koşulsuz sıçrama; geri dönüş olmayabilir.
    }
    
    ret 0;
}

```

```
# Bir fonksiyon içerisinde tanımlıysa. 
# Fonksiyon içerisinde tanımlarsanız asmcall ve asmjump yapmanıza gerek kalmaz. Normal bir fonksiyon gibi kullanabilirsiniz.
        
f:asm_func(a, b)!i32{
	fastexec {
        v:tot = 0;

        asm: CRITICAL_ADD {
            mov rax, %a
            add rax, %b
            mov %tot, rax
        }
        
		ret tot;
    }
}

f:main()!i32 {
    
	v:a!i32 = 10;
	v:b!i32 = 20;
	v:total!i32 = 0;

	total = asm_func(a, b);
	echo(total);
	
    ret 0;
}

```

#### Inline Assembly (`fastexec{asm{}}`)

* **Optimizer Kararı:**

  * Kullanıcı asm bloğu yazsa bile, optimizer son kararı verir → değişken register mapping, spill, reorder gibi optimizasyonlar uygulanabilir.
  * `%degisken` veya `%degisken:reg` gösterimleri kullanıcıya öneri sağlar, ama gerçek register allocation optimizer tarafından belirlenir.

* **Clobber Listesi:**

  * Kullanıcının kodu sadece öneri verir (`# clobber: rax, rbx`)
  * Gerçek codegen davranışı compiler/optimizer tarafından otomatik korunur → push/pop eklenir veya register yeniden tahsis edilir.

* **Güvenlik Etkisi:**

  * Doğrudan assembly yazmak hâlâ UB riski taşır (yanlış label, jump, veya memory access)
  * Ama codegen optimizer sayesinde register clobber ve spill hataları minimize edilir.

---
---


## Bölüm 10. Yerel Modül Yükleme

- ** Kullanım:
```
use <module>;
use <module> as <yeni_isim>;

Noktalı modül yolları da kabul edilir: `use msvcrt.exf as crt;`. Parser bunu tek bir `AST_USE.module_name` metni olarak saklar; dosya çözümlemesi Module/Resolver aşamasına aittir.

#örnek:
use io, sys, cpu;
use math as m;

# Namespace seçimi ve prefix davranışı:
use db.mysql.sql as connector ns sql; # connector alias + seçilen namespace kökü
use db.mysql ns mysql;               # mysql namespace kökünü seç
use db.mysql.sql ns _;                # otomatik namespace prefix'ini bastırma
use legacy as _;                      # alias "_" (namespace seçimi değildir)

`as _` modül alias'ını "_" yapar; `ns _` ise namespace-prefix seçimini "_" ile bastırır. Bunlar farklı AST alanlarına kaydedilir. Parser/AST codec bunları korur; modülün gerçekten yüklenmesi, alias/namespace sembollerinin bağlanması ve import görünürlüğü Module Resolver + Semantic entegrasyonuna aittir (henüz tamamlanmış değildir).

# Modül dosyalarında dışarı aktarılacak fonksiyon ve grouplar için.
# exp(export) pup(puplic)

exp group file{...}
pup f:myfunction(){...}

```
---
### 11. DLL export ve yükleme — API / target sözleşmesi
** Bu fonksiyon dışarıdan alınan dll ler için geçerli değildir. Kendi yazdığınız dll ler için geçerlidir.

`dllexp:` bu dil sözleşmesinde DLL dışa aktarma bildiriminin ayrılmış yazımıdır; örnekteki `dllexp: run_optimizer(...) { ... }` biçimi DLL'in dışarı sunduğu fonksiyonu tanımlar. EXE tarafında `f:main()` giriş noktası gerekir; DLL tarafında `main` giriş noktası kullanılmaz, dışa aktarılan fonksiyon `dllexp:` ile bildirilir. Bu ayrım normatif tasarım sözleşmesidir; `dllexp:` henüz mevcut C Parser gramerinde uygulanmış değildir. AST export metadata'sı, target/build doğrulaması ve gerçek DLL export tablosu ayrıca tamamlanmalıdır.

`import(path)` örneği özel bir dil anahtar kelimesi veya AST intrinsic'i değildir; sıradan fonksiyon çağrısı biçimindedir. Örnekteki `(Optimizer) <- import(...)` kullanımının dinamik yükleme, sembol tablosu/Module Interface üretimi, hata yolu ve kaynak-release yaşam döngüsü henüz tamamlanmamıştır.

```
#DLL olarak derliyor iseniz f: main(){} yerine aşağıdaki şekilde kullanılır.

dllexp: run_optimizer(*oir_path, *nxir_path, *target) {....}
```

- ** Kullanım:
```
# Dll yi yükle.

(Optimizer) <- import("optimizer.dll") ?-> !!("dll Bulunamadı!");

# 'Optimizer' masası artık içindeki fonksiyonları bir 'group' gibi sunar.
v:sonuc = Optimizer.run_optimizer(oir_path, nxir_path, target_info);

# Yüklenen DLL'yi bırakmak için modülün kaynak-release API'si çağrılır; Halt bunun yerine geçmez.
```

---

### 12. Extern Modül !!

> Extern fonksiyon bildirimi `exf:` ve program kapsamındaki `!!=linkname = "...";` bildirimi Core Parser tarafından desteklenir. `!!=[target ...]` ve genel `!!=link ...` örnekleri Target/Directive katmanı tasarım örnekleridir; bunların prefix grameri tamamlanmış değildir. `buf!*char` pointer parametre yazımı Parser tarafından kabul edilir; pointer güvenliği ve ABI kontrolleri Semantic/Extern aşamasında tamamlanacaktır.

** Extern dll, obj, lib.a dosyaları için..
** Modül Hazırlama
```
# msvcrt.exf  modül olarak hazırlanır. use ile kullanılır.
# modül başında tanımlanır. 
# Dış Kütüphaneleri kullanmanızı sağlar.
# OS Spesifik Extern Tanımlamaları ve Linkleme
!!=[target = "windows"] {
    !!=link name = "msvcrt";
    exf:_write(fd!i32, buf!*char, size!u32)!i32;
}

!!=[target = "linux"] {
    !!=link name = "libc";
    exf:write(fd!i32, buf!*char, size!u32)!i32;
}

# Group Yapısı: Uygulama Arayüzü
group SysIO {
    
    # Her OS için aynı isimli iç metod (Static-like)
    output => f:(msg!str) {
        v:len = len(msg);
        v:ptr = addr(msg);

        !!=[target = "windows"] {
            # Windows stdout: 1
            _write(1, ptr, len);
        }

        !!=[target = "linux"] {
            # Linux stdout: 1
            write(1, ptr, len);
        }

        !!=[target = "bare-metal"] {
            # Hiçbir kütüphane yok, doğrudan VGA belleğine yaz veya UART kullan
            # 0xB8000: Klasik x86 VGA metin tamponu adresi
            loop(i, i < len, i++) {
                poke(0xB8000 + (i * 2), msg[i]);
                poke(0xB8000 + (i * 2) + 1, 7); # Gri renk
            }
        }
    }
}


```

- **Kullanımı:
```
#Projene ekle ve kullan..
use msvcrt.exf; # normal olarak stdlib de bulamaz ise, projedeki lib/ de arar..
# --- KULLANIM (Main Flow) ---
f:main()!i32 {
    # Uygulama geliştiricisi OS detayını görmez.
    SysIO.output("NexusFlow OS Bridge Active.");
    
    ret 0;
}

```
---

## 13. Macro Sistemi — Tasarım / Parser dışı katman

> Aşağıdaki örnekler mevcut C Parser tarafından kabul edilen syntax değildir. Macro expansion/preprocessor grameri, AST metadata'sı ve diagnostic/source-map sözleşmesi henüz tanımlanmamıştır. Bu örnekler normatif dil kodu değil, ileride ayrı Preprocessor katmanında değerlendirilecek tasarım notlarıdır.

```
# Makro programlama
# 1. Makro Tanımı: OS Köprüsü Oluşturucu
:macro! OS_Bridge($name, $win_fn, $lin_fn) {
    group $name {
        run => f:(args) {
            !!=[target = "windows"] {
                $win_fn(args);
            }
            !!=[target = "linux"] {
                $lin_fn(args);
            }
            !!=[target = "bare-metal"] {
                # Bare-metal için varsayılan güvenli döngü
                !!("Unsupported Platform");
            }
        }
    }
}

# 2. Makroyu Tetikleme (Usage)
# Derleyici bu satırı gördüğü an yukarıdaki group yapısını otomatik üretir.
!!=OS_Bridge!(IO, _write, write);
!!=OS_Bridge!(Net, win_send, lin_send);

# 3. Kullanım
f:main() {
    IO.run("Nexus Makro Aktif!");
}
```

```
# Kod bloklarını NexusFlow mantığıyla saran makro
:macro! SafeFlow($target_code!block) {
    # Bloğu çalıştır, eğer içinde bir hata sapması (?->) oluşursa yakala
    $target_code ?-> {
        !!("Kritik Hata: Akış hatası, işlem iptal.");
    }
}

# Kullanım
f:main() {
    !!=SafeFlow! {
        (h) <- load_resource("data.bin"); # Eğer yüklenemezse otomatik ?-> tetiklenir
        process(h);
    }
}
```
```
# Farklı tipler için grup üreten makro
:macro! CreateMath($name!id, $type!type) {
    group $name {
        # Tip makro parametresinden geliyor
        add => f:(a!$type, b!$type)!$type {
            ret (a + b);
        }
    }
}

# 1. Tam sayılar için matematik makinesi üret
!!=CreateMath!(IntMath, i32);

# 2. Ondalıklı sayılar için matematik makinesi üret
!!=CreateMath!(FloatMath, f32);

# --- KULLANIM ---
f:main() {
    v:sonuc1 = IntMath.add(10, 20);      # i32 seviyesinde çalışır
    v:sonuc2 = FloatMath.add(10.5, 5.2); # f32 seviyesinde çalışır
}

```


## Bölüm 14. STANDART MODÜLLER: COREMODULE / OSMODULE

### 14.0.1 Modül rolleri ve varsayılan yükleme

- `coremodule`, işletim sistemi bağımlılığı taşımayan genel fonksiyon kütüphanesidir.
- `osmodule`, dosya işlemleri, standart çıktı/girdi ve benzeri işletim sistemi servislerine bağlı fonksiyonları içerir.
- `osmodule` program için varsayılan olarak otomatik yüklenir.
- `no: osmodule;` yalnızca bu otomatik yüklemeyi kapatır. Genel bir modül devre dışı bırakma sözdizimi değildir; `no: coremodule;` geçersizdir.
- `coremodule` için otomatik yükleme veya açık `use` gereksinimi kararı bu sözleşmede henüz sabitlenmemiştir.

```nxf
f:main() {
    print("Hello World");
    echo("Nexus Flow");
    input();
}
```

Bare-metal / OS'siz hedefte OS modülünün varsayılan yüklemesi kapatılabilir:

```nxf
no: osmodule;

f:main() {
    # Kernel veya bare-metal işlemleri
}
```

Bu bildirim `use` ile yapılan açık import sözdiziminin yerine geçmez. Açık `use osmodule` ile birlikte kullanımın politika sonucu, Module Resolver/host entegrasyonunda ayrıca ele alınmalıdır.

###  CORE ZERO FUNCTIONS (Os Bağımsız)

| Kategori | Fonksiyon | İşlev |
| --- | --- | --- |
| **Donanım** | `write()` `fwrite()` | Donanım bazında girdi/çıktı. |
| **Donanım** | `inb(port)` `outb(port, val)` | Donanım portlarına doğrudan erişim. |
| **Donanım** | `peek(addr)` `poke(addr, val)` | Fiziksel bellek adresini okuma/yazma. |
| **Donanım** | `irq(n, f)` `intr(n)` | Kesme (Interrupt) tanımlama ve çağırma. |
| **İşlemci** | `reg.r(name)` `reg.w(name, v)` | CPU Register (rax, rsp vb.) kontrolü. |
| **Bellek** | `area()` `zone()` `free()` `addr()` | Ham bellek yönetimi. |
| **Sistem** | `panic()` `exit(code)` `defer {}` `swap(a,b)`| Süreç ve güvenlik yönetimi. |
| **Dönüşüm** | `cast()` `typeof()` `sizeof()` | Tip ve yansıma (reflection) işlemleri. |
---

### 14.1 Giriş/Çıkış (I/O)

- `write()`: Bir içeriği alıp bellekte buffer'a  yazar.
- `fwrite()`: Buffer'dan alıp bir dosyaya yazar.

### 14.3 Donanım intrinsic imzaları ve Semantic kısıtları

Donanım erişimi hedef mimariye ve çalışma ayrıcalıklarına bağlıdır; aşağıdaki Semantic kontrolleri yalnızca AST/signature doğrulamasıdır, erişim izni veya güvenli donanım işlemi garantisi değildir.

- `irq(number, handler)`: iki argüman. `number` integer; `handler` tanımlı fonksiyon identifier veya callable expression olmalıdır.
- `reg(r, "register-name")`: register okuma; `reg(w, "register-name", value)`: register yazma. İşlem `r`/`w`, ad boş olmayan string literal, yazma değeri integer/address.
- Register adı ve IRQ numarasının hedef CPU/OS tarafından desteklenmesi, privilege kontrolü ve handler ABI doğrulaması backend/target aşamasında ayrıca yapılır.
- `intr(n)`: bir integer interrupt numarasıyla interrupt çağırma intrinsic'idir; IRQ handler tanımlama (`irq(n, handler)`) ile aynı işlem değildir.

### 14.2 Meta ve Yansıma (Reflection)

- `typeof(v)`: Verinin aktif tipini döndürür.
- `sizeof(v)`: Verinin bellekte kapladığı byte miktarını döndürür.
- `len(v)`: Koleksiyon, string veya buffer uzunluğunu verir.
- `val.is_ok()` / `val.is_err()` : İşlemin başarılı mı başarısız mı olduğunu `bool` olarak söyler.
- `val.is_some()` / `val.is_none()` / `val.is_null()` : Değerin varlığını/null durumunu sorgular.

> Bu noktalı üye çağrıları Parser'da genel member-call AST biçiminde temsil edilir. Global `is_ok(...)` / `is_some(...)` intrinsic tokenları ayrı AST intrinsic düğümlerine gider. Standart `Option` / `Result` türlerinin tanımı ve üreticileri henüz normatif değildir.

### 14.3 Sistem ve Yönetim

- `panic(msg)`: Kritik hata mesajı basar ve programı durdurur.
- `exit(code)`: Belirli bir çıkış koduyla programı sonlandırır.
- `cast(v, type)`: Güvenli/Zorunlu tip dönüşümü yapar.
- `wait(time-ms)`: Belirli bir süre Bekleyemeye alma
- `swap(a,b)`: İki değişkeni yerdeğiştir. xor ile değiştir.
- `defer { block }`: İçinde bulunduğu kapsam kapanırken çalışacak temizlik kodunu mühürler.



#### defer — lexical scope kapanış eylemi

`defer { block }`, bulunduğu lexical scope için bir kapanış eylemi kaydeder. Sözdizimi zaten mevcuttur; bu bölüm davranışını netleştirir.

1. Defer kaydı, yürütme sırasında defer ifadesine ulaşıldığında etkinleşir.
2. Kayıt, bulunduğu lexical scope aktivasyonuna aittir. Aynı scope içindeki basic block geçişleri ve geri jump kayıtları silmez.
3. Scope normal akışla veya `break`, `continue`, `ret` ya da scope dışına çıkan `jump(label)` nedeniyle terk edildiğinde kayıtlı defer blokları çalıştırılır.
4. Aynı scope aktivasyonunda birden fazla defer kaydedilmişse son kaydedilen ilk çalışır (LIFO).
5. Normal scope çıkışında defer blokları, o scope'a ait otomatik kaynak/masa temizliğinden önce çalışır. Global `?;` veya `}?;` Halt durumunda etkin scope'ların defer kayıtları içten dışa scope sırasıyla ve her scope içinde LIFO çalıştırılır; ardından etkin sahiplikler sonlandırılır.
6. Scope aktivasyonu sona erdiğinde o aktivasyona ait defer kayıtları tüketilir. Yeni ve geçerli bir scope aktivasyonu yeni kayıt listesi oluşturur.
7. Defer gövdesi, kendisini kaydeden scope'un dışına `jump`, `ret`, `break` veya `continue` ile kontrol aktaramaz.
8. Bu sürümde defer gövdesi içinde yeni defer kaydı oluşturulması desteklenmez; Analyzer bunu reddeder.
9. Defer gövdesindeki hata/panic ve otomatik cleanup hatalarının tamamlanma, biriktirme ve unwind politikası MR-OIR-020'de tanımlanır; cleanup hatası normal başarı gibi kabul edilemez.

Bu kuralların OIR karşılığı ve testleri MR-OIR-017 içinde tanımlanır.

Defer değişkenleri kayıt anında kopyalamaz. Defer gövdesi çalıştırıldığında, kendisini kaydeden scope activation'ındaki değişkenlerin güncel değerlerini görür; gövde içindeki yazmalar aynı değişkenleri günceller. Defer, kaynaklar için ayrı sahiplik veya handle kopyası oluşturmaz. `->_` ile devredilmiş kaynak eski değişken üzerinden kullanılamaz; sahiplik ve otomatik cleanup tek bir ownership kaydı üzerinden izlenir. Defer tarafından kullanılan değişkenler, defer tamamlanana kadar geçerli tutulur. Ayrıntılı OIR ve test sözleşmesi MR-OIR-019'dadır.
Cleanup hata politikası da sabittir: bir defer veya otomatik kaynak temizliği hata verse bile aynı scope'taki kalan defer'ler ve kaynak cleanup işlemleri tamamlanır. Defer'ler LIFO, otomatik kaynaklar ters edinim sırasıyla temizlenir. Normal çıkışta cleanup hatası normal dönüşü engeller ve hata akışına aktarılır; önceden oluşmuş hata veya panic birincil kalır, cleanup hataları ikincil tanı olarak eklenir. !! ve ?; aktif scope'ları cleanup ederek sonlanır. Defer gövdesinde non-local kontrol aktarımı, ?;, }?;, nested defer ve yeni sahip olunan kaynak edinimi yasaktır. Ayrıntılı kurallar MR-OIR-020'dedir.


### 14.4 Donanım ve Düşük Seviye (Kernel Ready)
- `peek(addr)` / `poke(addr, val)`: Doğrudan bellek manipülasyonu.
- `inb(port)` / `outb(port, val)`: I/O Port iletişimi.
- `irq(n, f)` / `intr(n)`: Donanım ve Yazılım kesme yönetimi.
- `asm:Label { ... }`: Satır içi (Inline) assembly blokları.
- `reg(name)`: İşlemci kayıtçılarına (registers) erişim.

### 14.5 Bellek Tahsis (Primitive Memory)
- `area(size)`: Ham bellek bloğu ayırır.
- `zone(size)`: Paylaşımlı bellek bloğu ayırır.
- `free(ptr)`: Ham bellek bloğunu serbest bırakır.
- `addr(v)`: Bir değişkenin fiziksel adresini döndürür.
- `zone.sync()`: Tüm çekirdeklerdeki cache'leri temizler ve verinin güncel olduğundan emin olur.
- `zone.view()`: Zone içeriğini salt-okunur (read-only) bir `area` olarak kopyalamadan map eder.
- `zone.lock()`: Manuel kritik bölge oluşturur (Sadece çok karmaşık işlemlerde).

> Bu üç biçim mevcut Parser'da genel member-call olarak ayrıştırılır; `AST_ZONE_SYNC`, `AST_ZONE_VIEW` ve `AST_ZONE_LOCK` enum etiketleri henüz Parser tarafından üretilmez. Runtime/target etkileri doğrulanana kadar bu etiketler ayrılmış AST kapasitesi sayılır.

### 14.6 Time
- `time()`:
- `clock()`:

----


## 15. EXF — External Function Declarations ve Linkage

### 15.1 Dış sembollerin kaynakları

Nexus Flow dış sembolleri iki doğrulanabilir kaynaktan alır:

1. **İçe aktarılan modül/kütüphane arayüzü:** `use` ile yüklenen modülün doğrulanmış Module Interface kaydı, yalnızca `PUBLIC` veya `EXPORTED` olarak yayımlanan sembolleri ve gerekli tür arayüzünü Semantic'e sunar. Bu arayüzde bulunan bir sembolü kullanmak için aynı sembolü kaynakta tekrar `exf:` ile bildirmek gerekmez.
2. **Açık EXF bildirimi:** Bir object/library veya başka bir dış ABI kaynağı sembolü modülün Nexus Flow arayüzünde yayımlanmıyorsa, kaynak dosya `exf:` ile sembolün imzasını açıkça bildirir. Bu bildirim çağrıdan önce görünür olmalı ve Semantic tarafından doğrulanmalıdır.

Her iki durumda da yalnızca linker'ın sembolü sonradan bulması yeterli değildir. Çağrıdan önce sembol adı, callable türü, parametreler, dönüş türü ve görünürlük Semantic tarafından biliniyor olmalıdır. Bilinmeyen veya doğrulanmamış sembol çağrısı reddedilir.

### 15.2 Açık EXF bildirimi

```nxf
exf:add(a!i32, b!i32)!i32;
```

- `exf:` dış fonksiyonun Nexus Flow tarafındaki callable imzasını bildirir.
- Parametreler normal fonksiyon parametreleriyle aynı type-expression altyapısını kullanır.
- `!i32` dönüş tipini belirtir.
- EXF bildirimi, aynı isimli yerel fonksiyon veya başka bir import kaydıyla çakışma/ambiguous resolution oluşturamaz; bu durum Semantic tanısıdır.
- Mevcut Semantic davranışında top-level bildirimler sıralı işlendiğinden, EXF bildirimi çağrıdan önce yer almalıdır. İleri bildirim/predeclaration davranışı ayrıca uygulanıp test edilmedikçe varsayılmaz.

### 15.3 Modül arayüzünden gelen semboller

```nxf
use math as m;

f:main() {
    v:total!i32 = m.sum(10, 20);
}
```

Bu örnekte `sum`, `math` modülünün doğrulanmış ve dışarı açılmış interface'inde bulunuyorsa ayrı bir `exf:sum(...);` bildirimi gerekmez. Alias veya namespace seçimi açıkça yazılır; import ortamı ilgili USE kaydına bağlanır. Bir modülün private/internal sembolleri import yoluyla görünür hale gelmez.

- `PUBLIC` / `EXPORTED` erişim kararı Semantic katmanında uygulanır; import index'inin sembolü bulabilmesi tek başına erişim izni değildir.
- Alias ve namespace ayrı selector türleridir. Selector belirtilmişse yalnızca o USE kaydındaki semboller aranır.
- Aynı isim birden fazla görünür import kaydında bulunuyorsa çözümleme sessizce ilk eşleşmeyi seçmez; açık qualification yoksa ambiguity tanısı üretir.
- Yerel bildirim ile import edilen sembolün aynı adla çakışması, dilin açık collision policy'sine göre Semantic tarafından raporlanır; import index sırası öncelik kuralı değildir.
- İçe aktarılan fonksiyonun imzası, parametre sayısı/türleri ve dönüş türü çağrı noktasında normal fonksiyon çağrısı gibi doğrulanır.

**Uygulama durumu:** Module Interface, Import Bundle ve Semantic Import Environment veri katmanları mevcuttur. Ancak mevcut Semantic stage import bundle'ı bağladıktan sonra import environment'i oluşturup Semantic name resolver'a aktarmamaktadır. Bu nedenle modül arayüzünden gelen sembollerin gerçek kaynak çağrılarında çözümlenmesi henüz uygulanmış veya doğrulanmış değildir. Yukarıdaki sözleşme hedeflenen normatif davranıştır; uygulama/test kapanışı değildir.

### 15.4 Linkname ve dış object/library bağlantısı

```nxf
!!=linkname = "math.obj";

exf:add(a!i32, b!i32)!i32;
exf:sub(a!i32, b!i32)!i32;
```

- `linkname`, dış bağlantı kaynağını bildirir ve linker için linkage metadata sağlar.
- Linkname verilmesi kütüphanedeki tüm sembolleri otomatik olarak Semantic görünürlüğüne açmaz.
- Bu kaynaktan kullanılacak arayüzler açık EXF bildirimiyle tanımlanır; doğrulanmış bir Nexus Flow Module Interface üzerinden gelen semboller ise import kurallarına tabidir.
- EXF adı ile gerçek object/library sembol adı farklıysa eşleştirme linker metadata'sıdır.
- Bir linkname kaynağı birden fazla EXF bildirimiyle ilişkilendirilebilir.

**Extern güvenlik sınırı:** `exf` imzaları safe reference (`&T`, `&mut T`) parametre/return türlerini ve safe reference içeren callback imzalarını kabul etmez. Extern çağrısına `any` üzerinden türü silinmiş bir safe reference geçirmek de reddedilir. Değerler ve açık raw pointer'lar kullanılabilir; raw pointer güvenliği çağırana aittir.

### 15.5 Aşama sınırı ve doğrulama

EXF imzasının Parser/AST/Semantic doğrulaması, modül interface sembollerinin Semantic'e aktarılması ve çağrı imzasının kontrolü Semantic sorumluluğudur. Object format çözümleme, gerçek dış sembolün mevcut olup olmadığının kontrolü, ABI/calling-convention uyumu ve nihai symbol binding/link işlemi daha sonraki linker/target aşamasıdır. Linker doğrulaması Semantic isim çözümlemesinin yerine geçmez.

**AST gereksinimi:** EXF parametre/dönüş tipleri, sembol adı ve linkname ilişkisi kayıpsız taşınmalıdır. Import kaynaklı semboller ise import kimliği, kaynak interface kimliği ve yayımlanan sembol kimliğiyle ilişkilendirilmelidir; gereksiz yeni AST node oluşturulmaz.

## 16. Function Types and Callbacks

### 16.1 Function type syntax

Nexus Flow function types describe a callable signature as a type. They do not define a function body or a lambda expression.

```nexus
f:(parameter!Type, other:Type)!ReturnType
```

- `f:(...)` declares the parameter list of the function type.
- `name!Type` marks a hard-typed parameter; `name:Type` uses the regular typed form.
- `!ReturnType` specifies the return type. The legacy `>ReturnType` spelling is normalized to the canonical `!ReturnType` form by the parser.
- An empty parameter list is written `f:()!ReturnType`.
- `...` may be used as the final parameter marker for a variadic signature.

### 16.2 Named callback type

Use `nt:` to give a function type a reusable name:

```nexus
nt:Callback = f:(id!u32)!bool;
nt:CompareCallback = f:(left!i32,right!i32)!i32;
nt:NoArgCallback = f:()!bool;
```

The `nt:` declaration is a type alias (new type declaration in the language syntax); it does not create a runtime callback object.

### 16.3 Callback as a function parameter

A function type can be used directly in a parameter declaration. The callback is invoked with ordinary call syntax:

```nexus
f:apply(callback!f:(id!u32)!bool, id!u32)!bool {
    ret callback(id);
}
```

Or use a named alias to make the declaration shorter:

```nexus
nt:Predicate = f:(item!u32)!bool;
f:filter(test!Predicate, value!u32)!bool {
    ret test(value);
}
```

Callback arguments are passed according to the language's address/reference-oriented parameter model; this syntax alone does not imply copying the callback value.

### 16.4 Nested callback signatures

Function types may themselves contain callback parameters:

```nexus
nt:NestedCallback = f:(test!f:(value!i32)!bool)!bool;
```

Read this from the inside out: `test` accepts a callback taking `value!i32` and returning `bool`; the outer callback returns `bool`.

### 16.5 Arrays in callback signatures (syntax target)

Array dimensions may be attached to callback parameter or return types. The recursive parser type builder currently preserves numeric fixed dimensions and empty dynamic dimensions (`[]`) in callback parameter/return ASTs. These examples are parser-level forms; arbitrary expression dimensions and Semantic callback compatibility remain separate work:

```nexus
nt:BufferCallback = f:(buffer!u8[16])!bool;
nt:MatrixCallback = f:(matrix!f32[4][4])!bool;
nt:DynamicArrayCallback = f:(items!u32[])!u32;
nt:ReturnArrayCallback = f:(value!u32)!u8[8];
nt:CallbackTable = f:(handlers!f:(code!u32)!bool[8])!bool;
nt:CallbackMatrix = f:(callbacks!f:(row!u32)!bool[4][4])!bool;
```

Dimension order follows the normal array declarator rules. An empty `[]` represents an unspecified/dynamic dimension; a numeric dimension is fixed-size syntax. Array shape and callback signature compatibility belong to AST/Semantic validation, not Codegen. Parser tests cover parameter arrays, return arrays, malformed dimension spellings, and AST codec round-trip.

- **Null refinement:** `callback != null` narrows the true branch to non-null; `callback == null` narrows the false branch to non-null. A terminating null-guard branch (for example `if (callback == null) { ret false; }`) leaves the surviving path non-null. Callback arguments and callback returns require non-null values.
- **Callback nullability:** Function-type values and their NewType aliases may hold `null`; a callback parameter is non-null on function entry, while a local callback binding initialized/reassigned to `null` is not callable. Semantic rejects calls through a known nullable callback until a non-null check/refinement is available.
- **Callback çağrıları:** `f:(...)!R` türündeki doğrudan ve NewType alias callback parametreleri çağrılabilir. Semantic, parametre adlarını, sırasını, türlerini, variadic işaretini, argüman sayısını ve dönüş türünü imzadan doğrular. Function-value callback dönüşü safe reference ise imza hangi parametrenin owner/origin olduğunu belirtmediğinden sonuç fail-closed reddedilir; direct named function/Group method için mevcut doğrulanabilir return-origin eşlemesi korunur.
### 16.6 AST and semantic boundary

- AST retains the function type, its ordered parameter list, return type, qualifiers, and any array dimensions without reducing it to a plain named type.
- Semantic analysis is responsible for checking callback argument/return compatibility and applicable type qualifiers.
- Calling convention, ABI lowering, and target-specific function-pointer representation are later backend/linker concerns.
- A function type is not an `AST_LAMBDA` expression and does not carry an executable body.



### Return statement (`ret`) — Semantic scope rule

- `ret` yalnızca bir fonksiyon gövdesi içinde kullanılabilir; modül/kök kapsamındaki `ret` Semantic hatasıdır.
- `ret` değeri, fonksiyonun bildirilmiş dönüş tipiyle uyumlu olmalıdır. Değer verilmeden kullanılan `ret;` yalnızca `void` dönüşlü fonksiyonlarda geçerlidir.
- İç içe tanımlanan fonksiyonlar kendi dönüş tipi ve fonksiyon kapsamı içinde değerlendirilir; dış fonksiyonun dönüş tipi iç fonksiyonun `ret` kontrolüne taşınmaz.


### Semantic AST integrity — functions, labels, defer and thread blocks

- A function declaration must carry a non-empty name; a normal AST_FUNC_DECL must also carry a body. Method implementations may continue to obtain their public name from the enclosing method context.
- Nexus label declarations and jump nodes require non-empty label names. Forward jump target resolution remains a later control-flow validation responsibility.
- defer requires its statement or block body.
- thread_block requires a non-empty name and an AST_BLOCK body. The AST_BLOCK itself owns the lexical scope; Core does not add a redundant wrapper scope or attach scheduler/runtime semantics to the named container. Names are structural labels only unless a future language rule explicitly defines uniqueness.
- These checks validate malformed AST input and do not change the accepted source grammar.


### Reserved AST nodes and Semantic acceptance

- AST_AI_LOGIC is currently a reserved AST tag and is not emitted by the active Parser. Semantic rejects manually supplied AST_AI_LOGIC nodes instead of silently accepting a node whose query semantics are not implemented.
- This does not disable any active Nexus Flow source syntax; Parser has no AST_AI_LOGIC production.


### Semantic AST integrity — capture, pipe and named argument

- Nexus capture nodes require a non-empty handler name and a source expression before registering a handler symbol.
- Nexus pipe nodes require both operands; malformed nodes no longer pass through null child checks silently.
- Named argument AST nodes require a non-empty parameter name and a value expression.
- `AST_LISTEN` is a legacy serialized Thread tag and is rejected by current Semantic validation; Thread listening is expressed through the normal `listen(...)` module call.
- These are malformed-AST guards and module-boundary checks; current source grammar uses ordinary function-call syntax for Thread APIs.


## Runtime modül sınırları: I/O ve Thread

Nexus Flow core AST/Semantic katmanı, işletim sistemi veya thread scheduler API'sini doğrudan çağırmaz. Aşağıdaki ayrım normatiftir:

- `echo(...)` OS module üzerinden sunulan bir I/O kolaylığıdır; dosya/terminal/console varlığı OS adapter'a bağlıdır. Bare-metal hedefte OS module otomatik sağlanmaz ve `echo` kullanılabilirliği garanti edilmez.
- `input(...)` OS module girdisidir; terminal/keyboard gibi bir giriş kaynağı gerektirir. Bare-metal karşılığı target/runtime tarafından tanımlanan input driver veya kullanıcı modülü olmalıdır.
- `spawn(...)`, `listen(...)`, `send(...)`, `receive(...)` ve `done(...)` Thread modülünün normal API çağrılarıdır. Core Parser bunları `AST_FUNC_CALL` + identifier biçiminde temsil eder; core Semantic scheduler, thread yaşam döngüsü veya IPC davranışı/özel intrinsic kimliği uygulamaz. `spawn(worker)` için Core Semantic yalnızca isimli thread payload listesindeki tanımı çözer ve dış değişkenlerin by-value capture metadata'sını çıkarır; payload snapshot/transfer ve yürütme Thread runtime/OIR-Codegen sorumluluğundadır. `listen`/`done` payload ve event sözleşmeleri Thread runtime spec'inde tanımlıdır. Thread modülü kendi API, tip, handle ve lifetime sözleşmesini sağlar. `AST_SPAWN`, `AST_SEND`, `AST_RECEIVE`, `AST_DONE` ve `AST_LISTEN` yalnızca eski AST/codec uyumluluğu için korunur; yeni Parser bunları üretmez. Eski `!(listen): ...` biçimi yerine `listen(...)` API çağrısı kullanılır.
- `prnt` ve `prmt` OS'ye sabitlenmiş terminal işlemleri olarak yorumlanmamalıdır. Bare-metal uyumluluğu için bunları ileride target/runtime tarafından sağlanan output/input sink arayüzlerine bağlamak gerekir (ör. UART, framebuffer console, debug port veya özel host callback). Henüz ortak sink ABI belirlenmediğinden Semantic bu çağrılara donanım/driver garantisi vermez.
- `write` / `fwrite` dosya/stream sağlayıcısına bağlı API'lerdir; dosya sistemi veya stream modülü yoksa bare-metal hedefte otomatik kullanılabilir sayılmaz.

Bu bölüm API sağlayıcısının nerede olduğunu açıklar; fonksiyon imzaları ve modül ABI'si ayrıca ilgili modül sözleşmesinde tanımlanır.


### Enum scan exhaustiveness and guarded arms

For an enum-valued `scan`, every declared variant must be covered by an unguarded arm, unless a final `else` arm is present. Payload-bearing variants use constructor patterns (for example `Ready(value)`); variants without payload use their bare variant name. A `when` guard is conditional and therefore does not count as exhaustive coverage. Repeating the same unguarded variant arm is a Semantic error. The Parser preserves guard presence explicitly in the scan-arm AST so Semantic does not need to infer it from the arm body shape.

Example:

```nexus
scan(result) {
    Ready(value) when value > 0 -> echo(value),
    Ready(value) -> echo(value),
    Empty -> echo("empty"),
    Failed(code) -> echo(code)
}
```

An `else -> ...` arm may replace explicit coverage of remaining enum variants. A guard-only match cannot make an enum scan exhaustive.


### Enum constructor expressions

A payload-bearing enum variant is constructed by calling its qualified variant name. The enum type name is the qualifier; it is not a runtime value:

```nexus
enum:State {
    Ready(value:i32),
    Failed(code:u32, message:string),
    Empty
}

v:state!State = State.Ready(1024);
v:error!State = State.Failed(code:7, message:"device unavailable");
v:empty!State = State.Empty();
```

Semantic resolves the qualifier to an enum declaration and the member to one of its variants. Positional payload arguments follow declaration order; named arguments use payload field names. Argument count, unknown variant/field names, duplicate named fields and argument type compatibility are checked. A no-payload variant is constructed with an empty call. Constructor expression support currently validates declared `type_name` payload fields; recursive payload type-expression compatibility remains part of the remaining enum Semantic work.

### Pointer / reference, ownership ve lifetime sözleşmesi
### Allocation identity and stale-handle safety

- `area(size)` and `zone(size)` create distinct allocation identities. The identity is semantic provenance, not the numeric address returned by the allocator.
- Copying an allocation handle copies its allocation identity. All aliases therefore refer to the same allocation lifetime.
- `addr(handle)` derives an address into the allocation and preserves its allocation identity through pointer copies and address-offset arithmetic. By contrast, unary `&identifier` takes the address of the variable that stores the handle; it is not itself an address into the allocation.
- `free(handle)` ends that identity's lifetime. Every alias carrying that identity becomes invalid immediately; later reads or uses must be rejected by Semantic.
- `free()` accepts only a handle/address whose active allocation identity is known. An arbitrary integer address, a pointer to an ordinary variable, or an unknown-provenance pointer is not sufficient evidence that the address belongs to a releasable allocation.
- `free()` also requires the allocation's base handle/address. Derived interior pointers and non-zero address offsets retain lifetime identity for access checks but cannot be used to release the allocation.
- If the allocator later reuses the same numeric address, the new allocation receives a fresh identity. The new handle is valid, but no old alias is revived by address equality.
- `?;` and `}?;` terminate the current execution context and invalidate its active allocation identities. Code after the terminating Halt is unreachable.
- An allocation identity is never reused during one SemanticContext. Identity-counter exhaustion or metadata-allocation failure must fail closed.
- The active-allocation registry is the authoritative liveness source. Absence from the registry means the identity is not live; diagnostics may later distinguish never-created, released, and Halt-invalidated cases using optional history, but this distinction is not required for safety.
- Control-flow joins use the intersection of active allocation identities from all reachable incoming paths. An identity released on any incoming path is not live after the join. If a binding carries different allocation identities on different paths, Semantic rejects the merge rather than choosing one identity.
- A function's local allocation identities end when its execution context returns normally, as well as when `?;` or `}?;` terminates that context.
- An allocation-derived handle or pointer cannot be stored in a binding whose lexical scope outlives the allocation's owning scope. A function cannot return an allocation-derived handle/address, including one backed by a global or outer-scope allocation, until the call result can preserve its allocation identity and lifetime contract. Ownership transfer requires an explicit verified lifetime/ownership contract.
- The explicit relocation operator `_>` transfers the allocation identity from its source binding to its destination and moves the allocation's lexical owner to the destination scope. The source binding becomes moved. The destination must not already own a different active allocation.
- Ownership relocation requires the allocation's base handle; an interior/offset pointer may be used as an access alias but cannot transfer or release ownership.
- Relocation may not shorten the allocation lifetime below another live alias; every alias that outlives the destination must first be invalidated or moved under a compatible ownership contract.
- Relocation across function execution-frame boundaries is rejected until a verified interprocedural ownership-effect contract exists. Relocation within one execution frame may transfer an allocation from an inner lexical scope to an outer binding.
- Function and Group method declarations are analyzed in an isolated state snapshot. Their hypothetical body effects do not mutate the enclosing declaration-time allocation state; call-site effects require separate verified interprocedural contracts.
- Passing an allocation-derived handle/address through a fixed typed function, callback, or Group-method parameter is rejected until the callee has an explicit allocation-lifetime/escape contract. The same boundary applies to `any`, extern and variadic parameters. A type annotation such as `*T` or a pointer NewType alone does not prove that the callee will not store, return, release, or otherwise outlive the allocation.
- Semantic currently tracks allocation identity through direct handle copies, `addr()` aliases, pointer copies, supported dereference/reborrow forms, member/index projections, pointer `+`/`-` offset expressions, and control-flow joins. Pointer subtraction produces a plain numeric distance; unsupported arithmetic/bitwise transformations that would erase provenance are rejected. These guarantees apply only to expression forms covered by the implementation and regression suite; untested or opaque provenance must not be assumed safe.


**Tür kimliği ve uyumluluk**
- `*T`, `**T` ve `&T` ayrı yapısal tür katmanlarıdır. Atama, parametre ve dönüş uyumluluğunda taban türü ve her katman eşleşmelidir; pointer ile reference birbirine örtük dönüştürülemez.
- İç içe pointer hedefleri recursive çözülür. Bilinmeyen taban türü, birden fazla pointer katmanının altında olsa bile reddedilir.
- Pointer/reference değerleri integer türlerine örtük dönüştürülmez. Düşük seviyeli bellek intrinsic'lerinin integer veya adres kabul etmesi ayrı bir imza kuralıdır.

**Ownership**
- Sahiplik taşıyan her değer/kaynak için tek bir owner bulunur. Aynı kaynak aynı anda iki owner tarafından sahiplenilemez.
- Sahiplik devri kopyalama değildir. Atama, fonksiyon argümanı/dönüşü veya Handler masa transferi sahipliği devrediyorsa kaynak owner'dan çıkar; eski isim üzerinden sonraki kullanım Semantic hatasıdır.
- Açık kopyalama `copy(value)` ile yapılır. Kopyalanabilirliği olmayan kaynaklar örtük kopyalanamaz; tiplerin değer-kopyalama niteliği ayrıca belirlenir.
- `(h)` Handler masaları da aynı tek-sahip ve lexical lifetime modeline tabidir. `(h) _> (hand)` başarılı olduğunda kaynak yalnızca hedef masaya aittir.

**Borrow ve lifetime**
- `&T` paylaşımlı, immutable borrow'dur. Aynı owner üzerinde birden fazla shared borrow bulunabilir.
- `&mut T` exclusive borrow'dur; etkin olduğu sürece aynı owner/projection üzerinde başka shared/mutable borrow bulunamaz. Parser `&mut T` türünü `AST_TYPE_REFERENCE` + `AST_TYPE_FLAG_MUTABLE_REFERENCE`, `&mut value` ifadesini `AST_UNARY_EXPR` + `TOKEN_BORROW_MUT` olarak üretir.
- **Borrow oluşturma:** `&r!T = &owner;` shared, `&mut r!T = &mut owner;` exclusive borrow oluşturur. Borrow operandı mutable storage lvalue olmalıdır; const owner'dan mutable borrow reddedilir. Raw-pointer dereference veya provenance'si bilinmeyen computed lvalue üzerinden güvenli borrow oluşturulmaz. İzlenen mutable reference üzerinden `&mut *parent` ve member projection ile child reborrow oluşturulabilir.
- **Çakışma:** Aynı owner üzerinde shared/shared izinlidir; shared/exclusive ve exclusive/exclusive çakışır. Projection yolu struct alanlarında `.field`, sabit array indeksinde `[N]`, dinamik indekste `[*]` olarak izlenir. Farklı alanlar ve farklı sabit indeksler bağımsız olabilir; kök/ortak üst yol alt yollarla çakışır; dinamik indeks muhafazakâr olarak bütün indekslerle çakışır.
- **Reference binding ve reassignment:** `&r!T = &owner;` ve `r = &other;` geçerlidir. Yeni borrow owner/scope/conflict kontrolünden geçmeden eski borrow bırakılmaz. Shared reference kopyası `&b!T = a;` veya `a = b;` biçiminde owner provenance/count bilgisini taşır. `&mut T` bağımsız alias olarak kopyalanamaz; izlenen child reborrow ayrı bir parent-child ilişkisi kurar. Child aktifken parent binding okunamaz, yazılamaz, yeniden atanamaz, move/relocate edilemez, çağrı argümanı olarak geçirilemez veya yeniden borrow edilemez. Child scope kapanınca parent yeniden etkinleşir. Stored reference'ın member/index/pointer-dereference üzerinden yeniden atanması fail-closed reddedilir.
- **Container/aggregate storage sınırı:** Safe reference elemanları array, inferred array, Map/Vec/any slot, struct/union alanı veya NewType/aggregate alias arkasında saklanamaz. Semantic bu biçimleri açık hata ile reddeder; çünkü element/field düzeyinde owner ve lifetime provenance kaydı henüz yoktur. Safe reference yerel binding'de tutulmalıdır. Raw pointer depolama ayrı ve güvensiz bir sözleşmedir.
- **Control-flow initialization and borrow graph:** `if/els` yalnızca devam edebilen yolları birleştirir; return/break/continue ile sonlanan dal devam eden yolu zayıflatmaz. `select` ve `scan` kolları aynı giriş durumundan analiz edilir. Mutable parent/child origin, identity ve projection path join noktasında aynı olmalıdır; farklı mutable graph'lar union edilmez ve reddedilir. Loop-local child her scope çıkışında bırakılır; loop back-edge üzerinde kalıcı child graph değişikliği reddedilir.
- **Kesin başlatma:** Yerel safe reference (`&T` / `&mutT`) ilk tanımlandığında henüz atanmadıysa okunamaz, dereference edilemez, argüman olarak geçirilemez veya return edilemez. Daha sonra `r = &owner;` ya da desteklenen bir shared-reference kopyasıyla başlatılabilir. Atama ancak tür, borrow, owner ve lifetime kontrolleri başarılıysa binding'i başlatılmış sayar. `if/els` sonrasında referans yalnızca her iki dalda da başlatılmışsa kesin başlatılmıştır; `if` içinde tek dalda veya yalnızca döngü gövdesinde yapılan atama dışarıya kesin başlatma olarak taşınmaz. Fonksiyon parametreleri çağrı girişinde başlatılmıştır. Global safe reference tanımları geçerli bir initializer gerektirir. Tanı, ilk geçersiz kullanım konumunu ve düzeltme önerisini verir.
- **Lifetime extension:** Nexus Flow currently has no explicit lifetime-extension annotation or escape hatch. Safe references remain bounded by their owner/parameter/global origin; an attempted extension to a longer-lived binding is rejected. `&T`/`&mut T` do not become static merely by copying or returning through an unverified alias.
- **Lexical lifetime:** Reference owner'dan daha uzun yaşayamaz. İç scope owner'ına dış scope binding'inden referans verilmesi reddedilir. Scope kapanışında o scope'un borrow bağlantıları bütün owner Slot'ları serbest bırakılmadan çözülür; declaration sırası cleanup güvenliğini değiştirmez.
- **Call temporary borrows:** `f(&owner)` and `f(&mut owner)` create call-scoped shared/exclusive borrows when the parameter expects the corresponding reference type. These temporary borrows remain active across argument validation and the call boundary, then are released even if another argument produces a Semantic diagnostic. Multiple shared borrows of one owner in a call are allowed; shared/exclusive or exclusive/exclusive overlap within the same call is rejected. Passing an already-bound reference identifier reuses its existing binding/provenance and does not create an additional direct-owner temporary borrow; however, a parent suspended by an active mutable child cannot be passed. Borrow mutability must match the reference parameter.
- **Return origin:** Local owner'a doğrudan borrow veya local reference binding döndürmek reddedilir. Bir local shared-reference alias, doğrudan reference parameter'dan initializer ile kurulmuşsa ve alias zinciri yeniden atanmadıysa aynı parameter origin'iyle döndürülebilir; farklı parametrelerden gelen dallar birleştirilmez. Direct named-function ve Group instance-method call'larında, desteklenen tüm return yolları aynı reference parametresini döndürüyorsa çağrı argümanının owner/borrow kökeni yeni binding'e aktarılır. Bu eşleme positional ve named argümanları destekler; `&owner`, `&mut owner` ve önceden izlenen reference identifier argümanları için shared/exclusive durum korunur. Farklı parametrelerden dönüş, computed/opaque origin veya doğrulanamayan kaynak reddedilir. Global/static storage kökeni doğrudan return'de kabul edilir. Group static method/function-pointer ve aggregate-contained reference origin kapsamı henüz tamamlanmamıştır.
- İlk sürümde explicit lifetime annotation yoktur; Semantic lifetime'ı lexical scope ve kanıtlanabilir owner/provenance ilişkilerinden çıkarır.
- `*T` raw pointer'dır; otomatik borrow/lifetime güvenliği sağlamaz. Raw pointer aliasing, nullability ve target ABI ayrı açık işlerdir.

Bu sözleşmenin Semantic uygulaması, AST/Parser'ın gerçekten desteklediği biçimlerden başlayarak yapılır. SemanticResult ownership/borrow ilişkilerini ve scope bilgilerini OIR'a aktarır; bağımsız OIR Verifier bu kayıtların tutarlılığını doğrular. Bu tasarım kaydı, Semantic, OIR lowering veya Verifier uygulamasının tamamlandığı anlamına gelmez. Nullability, target ABI ve kaynak türlerinin özel destructor protokolü ayrıca tanımlanacaktır.

### Group method Semantic integrity

- Every AST_METHOD requires a non-empty public method name and an implementation node. Both a missing name and an empty-string name are invalid, including externally constructed AST input.
- Ordinary methods must use an AST_FUNC_DECL or AST_EXTERN_DECL implementation. The special `default` handler may also use an AST_BLOCK body.
- A malformed implementation node is rejected before receiver inference or method-body checking. This is an AST/Semantic integrity rule; it does not alter valid method call syntax.
- For an object method, the implementation's first parameter must be named `self`. Semantic infers its type from the Group-bound Struct when omitted, or verifies an explicit type against that Struct. A Group without its same-name Struct cannot declare an object receiver.
- The `self` parameter is an implicit receiver at an instance call site: callers do not supply it positionally or by name. Positional and named arguments are matched only against the remaining declared parameters. Unknown, duplicate, or positionally conflicting named arguments are rejected.
- A method whose implementation does not begin with `self` is static and must be called through the Group/type name. Instance calls to static methods and type-qualified calls to object methods are rejected.
- Public Group member names are unique within a Group. Method overloading by repeating a public method name is not supported; duplicate names are rejected during Semantic validation. The implementation function symbol must also be unique: aliases cannot share one implementation symbol, and a method implementation cannot collide with a direct Group function.
- Group-owned nominal types are visible within their owning Group (including its methods), but are not visible to sibling Groups or enclosing/outside scopes. Nested Groups own separate nominal-type scopes; parent Group types do not implicitly leak into a nested Group.

- **Map key contract:** Map keys are limited to numeric scalar types, `str`, `char`, `bool`, enum values and NewType aliases whose underlying type is in that set. Aggregate, raw/safe pointer, reference, `null` and `any` keys are rejected because they do not have a stable hash/equality contract. Map values remain heterogeneous (`any`); generic `map<K,V>` is not currently a Nexus Flow type.

- **SIMD vector indexing:** `Vec2`, `Vec3` and `Vec4` are fixed-width vectors with `f64` scalar components. Indexing requires an integer expression; a constant index is checked against the vector dimension at Semantic time, while a dynamic index remains subject to runtime bounds checking.

- **128-bit numeric types:** `i128`/`u128` are integer and bitwise-capable primitives with 128-bit width; `f128`/`d128` are numeric floating/decimal primitives and are not bitwise-capable. They participate in the same type compatibility and arithmetic validation as the corresponding narrower families. Literal overflow and target-specific lowering remain separate checks.

- **`any` provenance boundary:** Safe references cannot be stored, returned, passed, or embedded through `any`, arrays, tuples, aggregate initializers or Map values. Casting `any` or a raw pointer into `&T`/`&mut T` is rejected because no owner/lifetime origin can be reconstructed. An explicit cast from a safe reference to a raw pointer is permitted as an unsafe escape hatch.


**İsteğe bağlı metin kodlama modülü (gelecek tasarım):** `str` çekirdekte daima UTF-8 kalır. `str16`, `str32`, `to_utf16`, `to_utf32`, `from_utf16` ve `from_utf32` yalnızca ileride opsiyonel String modülü için ayrılmış öneri adlarıdır; mevcut Nexus Flow sözdizimi/API'si değildir. Bunları OCC core tiplerine eklemeyin. Ayrıntılı sınırlar için [String / Char / Rune contract](STRING-CHAR-RUNE.md) belgesine bakın.
