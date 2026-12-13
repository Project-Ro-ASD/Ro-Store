# Ro-Store

![Ro-Store logo](assets/ro-store.svg)

**Ro-ASD grafiksel uygulama mağazası · The graphical application store for Ro-ASD**

[🇹🇷 Türkçe](#türkçe) | [🇬🇧 English](#english)

---

## Türkçe

## v1.2.4 — Başka uygulamalardan paket açma

ro-Control gibi uygulamalar, oturum D-Bus'ındaki Navigation1 arayüzüyle
Ro-Store'da bir paketin sayfasını ya da aramayı açabilir. Bu arayüz hiçbir
kurulum başlatmaz. Uygulama sayfası artık indirme ilerlemesini, boyutları ve
bağımlılık listesini de gösteriyor.

Sürüm notları: [v1.2.4](docs/releases/v1.2.4.md) · Sözleşme: [Navigation1](docs/navigation/README.md).

## v1.2.3 — Katalog R2'ye taşındı

Mağaza kataloğu artık eski repo.ro-asd.org yerine packages.ro-asd.org'dan,
Ro-ASD Beta kanalının sunduğu snapshot'tan okunur. Mağazada gösterilen sürüm,
Beta kanalından DNF'in kuracağı sürümle aynıdır.

Sürüm notları: [v1.2.3](docs/releases/v1.2.3.md).

## v1.2.2 — Depo doğrulama düzeltmesi

Ro-ASD Beta kaynağı artık packages.ro-asd.org üzerindeki resmi R2 kanalına göre
doğrulanır. Güncel ro-asd-repos paketi kurulu sistemlerde görülen "depo
yapılandırması eşleşmiyor" uyarısı giderildi.

Sürüm notları: [v1.2.2](docs/releases/v1.2.2.md).

## v1.2.1 — Ana sayfa yerleşim düzeltmesi

v1.2.0 modern ana sayfasındaki bölüm yükseklikleri düzeltildi. Üst bar, arama,
yönetim kısayolları ve uygulama listesi amaçlanan ölçülerinde görüntülenir.

Sürüm notları: [v1.2.1](docs/releases/v1.2.1.md).

## v1.2.0 — Modern mağaza ana sayfası

Keşif alanı, uygulama arama ve kategori filtresi, kaynak ve yönetim kısayolları
yenilenen ana sayfada bir araya gelir. Ro-Store logosu uygulama kaynaklarına
paketlenir. Arayüz etkin sistem renk paletini ve yazı ölçeğini izler.

Sürüm ve doğrulama ayrıntıları [v1.2.0 yayın notlarında](docs/releases/v1.2.0.md).

## v1.0.0 — Fedora 44 kararlı sürüm

Ro-Store, Fedora 44 üzerinde RPM ve kullanıcı Flathub uygulamalarını tek
pencereden yönetir. İki mimarili derleme ve Fedora 44 bilgisayarda imzalı beta
paket kurulumunun kanıtları [v1.0 yayın kaydında](docs/testing/v1.0-release-gate.md),
kurulum ve sorun giderme adımları [kullanıcı rehberinde](docs/user-guide-v1.0.md)
yer alır. GitHub sürümündeki RPM'ler imzasız üretici girdileridir; kurulum için
Ro-Repo'nun imzaladığı kanal paketlerini kullanın. Ro-ASD donanımında temiz
kurulum ve yükseltme henüz doğrulanmamıştır.

## v0.9.0 — Performans ve kararlılık

Ro-ASD kataloğu ve Fedora AppStream bilgileri sınırlı disk önbelleğiyle daha
hızlı açılır; katalog ve sistem güncelleme adayları uygulama açıkken arka planda
yenilenir. Yeni ortak arama ekranı Ro-ASD RPM, Fedora RPM ve kullanıcı Flathub
sonuçlarını kaynakları ve sürümleriyle birlikte gösterir. Aynı uygulama başka
bir kaynakta bulunuyorsa işaretlenir. Flathub kurulumundan önce uygulamanın
Flatpak izinleri okunur; kullanıcı dostu özet ve ayrıntılar gösterilir.

Flatpak işlem güvenliği için çalıştırılabilir hata ve kurtarma testleri
eklendi. Sistem güncellemeleri çekirdek, grafik sürücüleri, aygıt yazılımları
ve depo kaynağına göre gruplanır. **Sınırlar:** Flatpak güncellemeleri ve
sistem kapsamındaki Flatpak değişiklikleri doğrulanana kadar kapalıdır.
Güncel test kanıtları [v0.9 doğrulama kaydında](docs/testing/v0.9-release-gate.md)
yer alır. Kararlı sürüm için kalan işler [v1.0 yol haritasında](docs/roadmap-after-v0.9.md)
listelenir.

## v0.8.0 — Gelişmiş uygulama yönetimi (sınırlı kapsam)

Kurulu RPM paketleri ve kullanıcı/sistem kapsamındaki Flatpak uygulamaları tek
ekrandan aranabilir. RPM görünümü AppStream verisi hazır olduğunda masaüstü
uygulamalarını süzer; tüm paketler ayrıca görülebilir. Sürüm, mimari, kaynak ve
kurulu boyut gösterilir. İki kaynakta da kurulu aynı uygulamalar işaretlenir.
DNF5 ve Flatpak işlem geçmişi salt okunur olarak görüntülenir; DNF5 paket ve
durum ayrıntıları açılabilir. Sistem güncelleme adayları çekirdek ve depo
kaynağına göre gruplanır. Kaldırma ekranları bağımlılık ve kullanıcı verisi
etkisini daha açık anlatır.

**Sınırlar:** Kaynak karşılaştırması yalnızca iki kaynakta da kurulu olan
uygulamalar için yapılır. Flatpak geçmişi başarısız işlemleri kaydetmeyebilir.
Önceki sürümde kapalı olan Flatpak güncellemeleri ve sistem kapsamındaki
değişiklikler kapalı kalır. Kesinti, düşük disk ve çökme senaryoları gerçek
bilgisayarda zorlanmamıştır. Test kanıtları ve sonraki işler:
[v0.8 yayın kontrolü](docs/testing/v0.8-release-gate.md),
[v0.8 sonrası yol haritası](docs/roadmap-after-v0.8.md).

## v0.7.0 — Flatpak / Flathub (sınırlı kapsam)

Bu dal Fedora 44 için ayrı bir **Flatpak / Flathub** ekranı ekler: kullanıcı/sistem
kapsamında kaynakları, kurulmuş uygulamaları ve güncelleme adaylarını gösterir;
uygulama keşfi, simge, açıklama, ekran görüntüleri ve uygulama detayları bulunur.
Kullanıcı onayıyla Flathub kullanıcı kaynağını ekleme, uygulama kurma,
kaldırma ve çalıştırma akışları desteklenir.

**Doğrulananlar:** Fedora 44 x86_64'te Flathub kaynağı ekleme ve Curo
Calculator kurma–kaldırma–yeniden kurma–çalıştırma. Durum düğmeleri sayfadan
çıkmadan yenilenir. Onaylanmış işlemlerde Flatpak güvenlik kaydı otomatik
temizlenir. RPM/DNF5 uygulama yolu bağımsızdır.

**v0.7.0 güvenli kapsam:** Yalnızca kullanıcı kapsamındaki Flathub kaynağı
ekleme, Flathub uygulamalarını kurma, kaldırma ve çalıştırma açıktır. Sistem
kapsamında değiştirme ve bütün Flatpak güncelleme işlemleri kapatılmıştır;
bu öğeler yalnızca görüntülenir. NVIDIA, codec ve Flatpak çalışma ortamları
bu yolla değiştirilemez. Kesinti, yetki reddi, çoklu örnek ve gerçek
güncelleme testleri gelecek sürüm yol haritasına ertelenmiştir. Test planı:
[docs/testing/v0.7-flatpak.md](docs/testing/v0.7-flatpak.md).

### Geliştirme dalını kaynak koddan çalıştırma

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel 4
./build/ro-store
```

Flatpak yüklü değilse Flatpak ekranı bunu açıklar; mevcut RPM işlemleri
ayrıca kullanılabilir. Flatpak ve RPM katalogları henüz tek aramada
birleştirilmemiştir.

## v0.6.0 — Fedora RPM sistem güncellemeleri

Ro-Store v0.6.0, Fedora 44 üzerindeki RPM sistem güncellemelerini DNF5 ile
denetleyip seçilen paketler için tek bir bağımlılık çözümleme planı oluşturur.
Kullanıcı plandaki ekleme, değiştirme ve kaldırma işlemlerini inceleyebilir.
İlk güvenlik sürümünde kaldırma, sürüm düşürme ve tanınmayan işlem içeren
planların hazırlanması engellenir.

Ayrı kullanıcı onayıyla DNF5 çevrimdışı güncelleme dosyaları hazırlanır.
Bu aşama kurulu RPM'leri değiştirmez ve sistemi otomatik yeniden başlatmaz.
Hazırlık iptal edilebilir; uygulama öncesi ayrı yeniden başlatma onayı gerekir.
Belirsiz sonuçlarda güvenlik kaydı korunur ve yeniden başlatma sonrasında
DNF5 geçmişi incelenerek kurtarma kilidi kaldırılır.

**Doğrulama:** Fedora 44 x86_64 üzerinde 7zip ve assimp için 4 işlemlik
plan (0 kaldırma) hazırlanıp başarıyla iptal edildi. Daha sonra aynı
paketler çevrimdışı yeniden başlatmayla güncellendi; DNF5 history 175
`Status: Ok` bildirdi ve kurulu yeni sürümler doğrulandı.
Fedora 44 x86_64/aarch64 RPM derleme, kurulum ve başlatma CI kontrolleri
uygulanır. aarch64 üzerinde gerçek çevrimdışı RPM güncellemesi denenmedi.

**Kapsam:** Fedora 44 RPM güncellemeleri; Flatpak ve Fedora 44→45 dağıtım
sürümü yükseltmesi kapsam dışındadır. Kernel güncelleme adayları gösterilir,
ancak gerçek kernel/NVIDIA çevrimdışı uygulaması bu testte doğrulanmadı.
DNF5 durum ve işlem geçmişi, kurulumu doğrulamak için temel referanstır.

### v0.6.0 kurulum

[Ro-Store sürümlerinden](https://github.com/Project-Ro-ASD/Ro-Store/releases)
mimarinize uygun `ro-store-0.6.0-1.fc44.x86_64.rpm` veya
`ro-store-0.6.0-1.fc44.aarch64.rpm` dosyasını indirin (sürüm yayımlandıktan
sonra). Dosyanın bulunduğu klasörde:

~~~bash
sudo dnf5 install ./ro-store-0.6.0-1.fc44.x86_64.rpm
~~~

ARM64 kullanıyorsanız komuttaki RPM adını `aarch64` paketiyle değiştirin.


## v0.5.0 — AppStream ile Fedora uygulama keşfi

Ro-Store v0.5.0, Ro-ASD uygulama kataloğunu koruyarak Fedora RPM kataloğunu
AppStream uygulama metadatasıyla zenginleştirir. Uygulama adı, açıklama,
kategori, simge ve varsa ekran görüntüleri gösterilir. Ekran görüntüleri
büyütülebilir, yatay kaydırılabilir; görsel sunucusu uygulama içinden erişimi
engellerse bağlantı varsayılan tarayıcıda açılabilir.

Katalog yalnızca örnek paketlere bağlı kalmaz: AppStream'deki masaüstü
uygulamaları, etkin DNF5 depolarındaki gerçek RPM paketleriyle eşleştirilerek
keşfedilir. RPM adına ek olarak uygulamanın görünen adı ve özet açıklamasıyla
arama; kaynak ve kategori filtreleri; 48'lik sayfalama desteklenir. İşlem
yürütme ve paket kimliği DNF5 üzerinden devam eder.

### v0.5.0 doğrulama

1. Fedora 44 üzerinde **Fedora RPM Kataloğu**'na girin. AppStream destekli
   uygulamaların başlangıçta listelendiğini doğrulayın.
2. `firefox`, `krita`, `lazpaint` ve uygulama görünen adlarıyla arama yapın.
3. **Kaynak** ve **Kategori** filtrelerini ayrı ayrı ve birlikte deneyin;
   **Tümü** seçimiyle sonuçların geri geldiğini doğrulayın.
4. **Daha fazla göster** düğmesiyle sayfalama ve uygulama detaylarını kontrol edin.
5. Simgeleri, açıklamaları, ekran görüntüsü önizlemesini ve yatay kaydırmayı
   deneyin. Ulaşılamayan görseller için tarayıcıda açma seçeneğini test edin.
6. 400×500 / 800×600 pencerelerde, açık/koyu KDE temalarında ve klavye ile
   gezinmede kullanılabilirliği kontrol edin.

**Kapsam:** AppStreamQt bulunamazsa önceki RPM katalog davranışına geri
dönülür. Paket yükleme/kaldırma işlemleri DNF5 ile yapılır. Flatpak desteği
bu sürümde yoktur. Ro-ASD uygulamaları kendi kataloğunda kalır.

### Ro-Store nedir?

**Ro-Store**, Ro-ASD için geliştirilen, Qt 6/QML tabanlı bir Linux uygulama mağazasıdır. Ro-ASD deposundaki uygulamaları grafiksel arayüz üzerinden keşfetmeyi, kurmayı, kaldırmayı, güncellemeyi ve çalıştırmayı amaçlar. Paket işlemlerini **DNF5 daemon** ve **D-Bus** üzerinden gerçekleştirir.

### v0.5.0 özellikleri

- Ro-ASD uygulama kataloğu, arama, kategori filtreleri ve uygulama detayları
- Fedora AppStream uygulama keşfi; simge, açıklama, ekran görüntüleri ve önizleme
- Uygulama adına göre arama, Fedora deposu ve AppStream kategori filtreleri
- RPM uygulamalarını DNF5 üzerinden kurma, kaldırma ve güncelleme altyapısı
- Kurulu uygulamaları çalıştırma
- İşlem kuyruğu, indirme ilerlemesi, hız, tahmini kalan süre ve işlem geçmişi
- Ro-ASD deposunu algılama; eksikse ekleme, devre dışıysa etkinleştirme
- Depo yapılandırma işlemleri için **Polkit** üzerinden yönetici yetkilendirmesi
- Depo hazır değilken kurulum/güncelleme işlemlerini engelleme
- KDE/Plasma renk paletine uyum, uygulama açıkken değişen sistem yazı tipi ve simge temasını takip etme
- Küçük pencere ve ölçekleme uyumu, Tab / Shift+Tab / Enter / Esc klavye erişilebilirliği
- Açık ve koyu temalarda okunabilir düğmeler, odak göstergeleri ve kontrastlı simge yüzeyleri

> **v0.5.0 kapsamı:** Bu sürüm Fedora RPM uygulama keşfini AppStream ile zenginleştirdi. Flatpak desteği daha sonraki sürümlerde eklendi.

### Sistem gereksinimleri

- **Fedora 44**
- **x86_64** veya **aarch64** mimarisi
- DNF5 ve Polkit (RPM kurulumu sırasında gerekli paket bağımlılıkları otomatik olarak çözülür)

Mimariyi kontrol etmek için:

~~~bash
uname -m
~~~

### Ro-Store kurulumu

1. [Ro-Store v0.9.0 sürüm sayfasını](https://github.com/Project-Ro-ASD/Ro-Store/releases/tag/v0.9.0) açın.
2. Bilgisayarınızın mimarisine uygun RPM dosyasını indirin.
3. Dosyayı **Home (ev dizini)** klasörüne koyduysanız aşağıdaki komutu kullanın.

**x86_64 (Intel / AMD):**

~~~bash
cd ~
sudo dnf5 install ./ro-store-0.9.0-1.fc44.x86_64.rpm
~~~

**aarch64 (ARM64):**

~~~bash
cd ~
sudo dnf5 install ./ro-store-0.9.0-1.fc44.aarch64.rpm
~~~

> RPM farklı bir klasördeyse komuttaki dosya yolunu değiştirin. Aynı kurulum komutu, daha eski bir Ro-Store sürümü kuruluysa yükseltmek için de kullanılabilir.

Kurulumu doğrulayın:

~~~bash
rpm -q ro-store
~~~

### Ro-Store'u başlatma

Uygulama menüsünden **Ro-Store**'u açın veya terminalde:

~~~bash
ro-store
~~~

Ro-ASD deposu sistemde yoksa uygulama içerisindeki **Ro-ASD Deposunu Ekle** düğmesini kullanın. Gerektiğinde Polkit yetkilendirmesi istenir. Depo devre dışıysa **Depoyu Etkinleştir** düğmesiyle yeniden etkinleştirilebilir.

### Ro-Store'u kaldırma

~~~bash
sudo dnf5 remove ro-store
~~~

> **Önemli:** Ro-Store'un kaldırılması, daha önce Ro-Store üzerinden yüklediğiniz uygulamaları otomatik olarak kaldırmaz. Uygulamanın sonradan eklediği Ro-ASD depo tanımları ve GPG anahtarları da sistemde kalabilir; bunlar Ro-Store RPM paketinin kendisine ait dosyalar değildir.

### Bağlantılar

- [Son sürümler / Releases](https://github.com/Project-Ro-ASD/Ro-Store/releases)
- [Hata bildirimi ve öneriler / Issues](https://github.com/Project-Ro-ASD/Ro-Store/issues)

---

## English

### v1.2.4 — Open packages from other apps

Apps such as ro-Control can open a package page or a search in Ro-Store through
the Navigation1 session D-Bus interface, which never starts an installation. The
app page now also shows download progress, sizes and dependencies. See the
[v1.2.4 release notes](docs/releases/v1.2.4.md) and the
[Navigation1 contract](docs/navigation/README.md).

### v1.2.3 — Catalog moved to R2

The store catalog now comes from packages.ro-asd.org, from the snapshot the
Ro-ASD Beta channel serves, instead of the retired repo.ro-asd.org. See the
[v1.2.3 release notes](docs/releases/v1.2.3.md).

### v1.2.2 — Repository validation fix

Validates the Ro-ASD Beta source against the official packages.ro-asd.org R2
channel, so systems with the current ro-asd-repos package no longer report an
invalid repository configuration. See the
[v1.2.2 release notes](docs/releases/v1.2.2.md).

### v1.2.1 — Home screen layout fix

Corrects content sizing so the refreshed header, search, store shortcuts and
featured apps render at their intended heights. See the
[v1.2.1 release notes](docs/releases/v1.2.1.md).

### v1.2.0 — Modern store home screen

Application discovery, unified search, category filtering, source management
and common store actions now share a refreshed home screen. The Ro-Store logo
is bundled with the app, and interface colors follow the active system palette.
See the [v1.2.0 release notes](docs/releases/v1.2.0.md).

### v1.0.0 Fedora 44 stable release

The [v1.0 release record](docs/testing/v1.0-release-gate.md) tracks Fedora 44
acceptance evidence. Installation, upgrade, troubleshooting and known limits
are in the [user guide](docs/user-guide-v1.0.md). Both architectures passed
CI, and the centrally signed release candidate was installed on a Fedora 44
workstation through the verified beta channel. GitHub release RPMs are
unsigned producer inputs; use Ro-Repo's signed channel packages for
installation. Clean installation and upgrade on Ro-ASD hardware have not
yet been validated.

### v0.9.0 scope

Ro-Store searches Ro-ASD RPM, Fedora RPM and user Flathub catalogs from one
screen and shows their source, version and matching alternatives. Bounded
catalog caches and background refreshes improve daily use. Before a user
Flathub installation, the application shows a readable permission summary
and the underlying Flatpak details. Executable tests cover Flatpak failure,
recovery and concurrent operations, plus Ro-ASD catalog cache fallback.
Flatpak updates and system-scope Flatpak changes remain disabled until their
separate validation is complete. See the [v0.9 verification record](docs/testing/v0.9-release-gate.md).
The remaining stable-release work is in the [v1.0 roadmap](docs/roadmap-after-v0.9.md).

### What is Ro-Store?

**Ro-Store** is a Qt 6/QML-based graphical application store for Ro-ASD. It provides an interface for discovering, installing, removing, updating, and launching applications available from the Ro-ASD repository. Package transactions use the **DNF5 daemon** over **D-Bus**.

### Features in v0.5.0

- Ro-ASD application catalog, search, category filters, and application details
- AppStream-enriched Fedora RPM discovery with icons, descriptions, screenshots and previews
- Search by application display name, repository and category filters, paginated discovery
- RPM installation, removal, and update infrastructure through DNF5
- Launching installed applications
- Transaction queue, download progress, speed, estimated remaining time, and transaction history
- Detection of the Ro-ASD repository, with guided setup and re-enabling when disabled
- Administrator authorization through **Polkit** for repository configuration
- Protection against install/update actions when the repository is not ready
- KDE/Plasma palette integration, live system font and icon-theme updates
- Responsive layouts and keyboard navigation with Tab / Shift+Tab / Enter / Escape
- Accessible action buttons, focus indicators and icon backgrounds across light/dark themes

> At v0.5.0, Fedora RPM discovery was added alongside the Ro-ASD catalog.

### System requirements

- **Fedora 44**
- **x86_64** or **aarch64** architecture
- DNF5 and Polkit (required RPM dependencies are resolved during installation)

Check your system architecture:

~~~bash
uname -m
~~~

### Install Ro-Store

1. Open the [Ro-Store v0.9.0 release page](https://github.com/Project-Ro-ASD/Ro-Store/releases/tag/v0.9.0).
2. Download the RPM matching your system architecture.
3. If the RPM is in your **Home directory**, run the corresponding command below.

**x86_64 (Intel / AMD):**

~~~bash
cd ~
sudo dnf5 install ./ro-store-0.9.0-1.fc44.x86_64.rpm
~~~

**aarch64 (ARM64):**

~~~bash
cd ~
sudo dnf5 install ./ro-store-0.9.0-1.fc44.aarch64.rpm
~~~

> Adjust the file path if you saved the RPM elsewhere. The same install command can also upgrade an older installed Ro-Store version.

Verify the installation:

~~~bash
rpm -q ro-store
~~~

### Launch Ro-Store

Open **Ro-Store** from the application menu or run:

~~~bash
ro-store
~~~

If the Ro-ASD repository is missing, select **Ro-ASD Deposunu Ekle** (Add Ro-ASD Repository) in the application. Polkit authorization is requested when necessary. If the repository is disabled, use **Depoyu Etkinleştir** (Enable Repository).

> The application interface currently uses Turkish labels; this README provides instructions in both Turkish and English.

### Uninstall Ro-Store

~~~bash
sudo dnf5 remove ro-store
~~~

> **Important:** Removing Ro-Store does not automatically remove applications you previously installed through it. Ro-ASD repository configuration and GPG keys added at runtime may also remain on the system because they are not owned by the Ro-Store RPM package.

### Links

- [Releases](https://github.com/Project-Ro-ASD/Ro-Store/releases)
- [Issues and suggestions](https://github.com/Project-Ro-ASD/Ro-Store/issues)
