# Ro-Store uçtan uca (e2e) testleri

Ro-Store'un C++ arka ucunun (dnf5daemon, Flatpak, AppStream, geçmiş/güncelleme
modelleri) bir uygulama mağazası olarak **gerçekten** çalıştığını, ana makineye
hiçbir şey kurmadan kanıtlar. Her şey `localhost/ro-store-build:f44` imajından
türeyen, **systemd'yi PID 1 olarak çalıştıran** bir Fedora 44 konteynerinde
koşar ve iş bitince konteyner silinir.

Mevcut sahte (`fake_dnf5.py`, `fake_flatpak.py`) testlerden ayrıdır; kök
`CMakeLists.txt`'ye bağlı değildir. QML/arayüz test edilmez, yalnız C++ çekirdeği.

## Çalıştırma

```
tests/e2e/run.sh                 # çevrimiçi + ağsız koşu
tests/e2e/run.sh --online-only   # yalnız çevrimiçi
tests/e2e/run.sh --offline-only  # yalnız ağsız (--network=none)
tests/e2e/run.sh --keep          # konteynerleri silme (hata ayıklama)
E2E_ARGS="a1_rpmInstall" tests/e2e/run.sh --online-only   # tek test
E2E_STRICT=1 tests/e2e/run.sh    # CI için önerilen biçim (bilinen hata kalmadı; XFAIL yok)
```

Gerekenler: `podman` (rootless yeterli), temel imaj `localhost/ro-store-build:f44`
(yoksa `run.sh` en çok 25 dk, 60 sn aralıkla bekler), **internet** (Fedora
depoları + Flathub). Ortam değişkenleri:

| Değişken | Varsayılan | Anlamı |
|---|---|---|
| `E2E_RPM` | `tree` | küçük RPM (kurulum/kaldırma, geçmiş) |
| `E2E_BIG_RPM` | `golang` | ~47 MB indirme (hız/ETA testi) |
| `E2E_FLATPAK_APP` | `org.gnome.Calculator` | Flathub uygulaması |
| `E2E_MIN_APPS` | `20` | katalogda beklenen en az uygulama |
| `E2E_STRICT` | boş | geriye dönük uyum; artık XFAIL yoktur |
| `E2E_SKIP_RO_ASD` | boş | doluysa ro-asd-beta tanılama aşaması atlanır |
| `E2E_PODMAN_ARGS` | boş | `podman run`'a ek argümanlar |

Çıktılar `tests/e2e/out/` altına yazılır: `online.xml` / `offline.xml` (JUnit),
`online.log` / `offline.log` (ayrıntılı günlük), `summary.txt` (özet),
`build.log`, `image-build.log`, `bin/` (derlenen test ikilileri).
Çıkış kodu 0 = tümü geçti.

## Nasıl çalışır

1. `Containerfile` temel imajı genişletir: dbus-broker, polkit, dnf5daemon-server,
   flatpak, appstream-data kurulur; `tester` (uid 1001) kullanıcısı eklenir.
   Üretim `ro-asd` deposu **kapatılır** (yalnız Fedora + Flathub sınanır).
2. Yalnız konteyner içinde `polkit/49-ro-store-e2e.rules` ile `tester`
   kullanıcısına onay penceresi olmadan yetki verilir. Ayrıca rootless podman
   içinde polkitd'nin sandbox yönergeleri başlamayı engellediğinden
   `polkit/polkit-sandbox-relax.conf` ile gevşetilir. **Ana makinede polkit veya
   sistem ayarı değişmez.**
3. Kaynak (`src/` + `tests/e2e/`) geçici bir dizine kopyalanıp konteynere salt
   okunur bağlanır (depoya SELinux etiketi uygulanmaz, başka biri `src/`'yi
   düzenlerken derleme kararlı kalır).
4. Konteynerde Ro-Store çekirdeği (`PackageTransactionManager`, `Dnf5Backend`,
   `FlatpakManager`, `SystemUpdateModel`, `SoftwareHistoryModel`,
   `InstalledRpmModel`, `FedoraPackageModel`, varsa `TransferEstimate`)
   statik kütüphane olarak derlenir ve Qt Test ikilileri `tester` olarak
   (yetkisiz kullanıcı, tıpkı gerçek uygulama gibi) çalıştırılır.
5. `rpm`, `flatpak`, `dnf5` yalnız **sonucu doğrulamak** için çağrılır.

## Ne doğrular

Çevrimiçi (`e2e-online`):

| Test | Doğrulanan |
|---|---|
| `a0_coldCacheFirstResolve` | taze önbellekte ilk çözümleme D-Bus zaman aşımına takılmıyor |
| `a1_rpmInstall` | kurulum dnf5daemon ile biter; durum sırası; bayt tutarlılığı (`downloaded <= total`, sonda eşit); hız > 0; `rpm -q` paketi görür |
| `a1b_progressMonotoneAcrossPhases` | `progress` 0→100 aşamalar arası tekdüze (indirme 0-90, kurulum 90-99) |
| `a2_installedRpmModelShowsPackage` | `InstalledRpmModel` yenilenince paket listede |
| `e1_historyShowsInstall` | `SoftwareHistoryModel` dnf geçmişinde kurulumu gösterir (`loadDetails`) |
| `a3_rpmRemove` | kaldırma çalışır; `rpm -q` ve model paketi bulamaz |
| `c1/c2/c3` | ~47 MB indirmede örneklenen hız ile bildirilen hız ±%50; ETA azalan eğilim ve gerçek kalan süreyle uyum (`TransferEstimate` varsa) |
| `d1_systemUpdates` | `SystemUpdateModel` güncellemeleri listeler, ad/yeni+eski sürüm/depo/mimari dolu |
| `f1_catalogCategoriesAndIcons` | `FedoraPackageModel` + AppStream: en az N uygulamada kategori ve ikon, kategori süzgeci |
| `f0_modelsDestroyedDuringAsyncLoadDoNotCrash` | eşzamansız AppStream yüklemesi sürerken modeller yok edilince çökme yok |
| `g1/g2` | var olmayan paket kurma / kurulu olmayan paketi kaldırma: Failed + anlamlı hata, yönetici sonraki işleme hazır |
| `b0_addFlathubWithRealFlatpak` | gerçek flatpak ile Flathub ekleme ve tanınması |
| `b1_flatpakInstallRemove` | Flathub (kullanıcı kapsamı) katalog, kurulum, `flatpak list` doğrulaması, ilerleme, kaldırma |
| `e2_flatpakHistory` | flatpak geçmişinde kurulum |

Ağsız (`e2e-offline`, `podman run --network=none`): RPM kurulumu, güncelleme
sorgusu, katalog sorgusu ve Flathub ekleme çökmeden/askıda kalmadan anlamlı
hata bildirir.

### Ro-ASD deposu (tanılama aşaması)

Üretim `ro-asd-beta` deposu (`skip_if_unavailable=0`, `repo_gpgcheck=1`) yalnız bu
aşamada, ayrı bir konteynerde etkinleştirilir (`e2e-roasd`, iki test):

| Test | Doğrulanan |
|---|---|
| `i1_roAsdBetaWithoutKeyIsReportedClearly` | `/etc/pki/rpm-gpg/*ro-asd` anahtar dosyaları YOKKEN dnf5daemon her işlemde `Cannot load repositories` verir; Ro-Store çökmeden, `ro-asd-repos` yönlendirmesiyle bildirir |
| `i2_roAsdBetaWithKeyWorks` | anahtar dosyaları VARKEN daemon anahtarı kendisi içe aktarır, depo yüklenir, işlemler normal çalışır |

Kök neden Ro-Store'da değil, paketleme/altyapıdadır: anahtar dosyalarını
`ro-asd-repos` paketi sağlamalıdır. Ayrıca `beta` ve `stable` kanal
anlık görüntülerinde `store/catalog.json` 404 verir (yalnız `dev`'de var).

## Süre ve boyut

Tipik (hızlı ağ, imaj önbellekte): derleme ~1 dk, çevrimiçi testler ~3-4 dk
(Flatpak kurulumu 65-95 sn), ağsız testler ~1 sn; toplam ~4-5 dk. İlk soğuk
çözümleme ağa göre 20-50 sn sürer. **Disk/ağ:** `org.gnome.Calculator`, GNOME
çalışma zamanı ve GL/codec eklentileriyle birlikte ~3,5 GiB veri yazar
(konteyner katmanında); toplam indirme birkaç GiB'tır. Daha küçük bir uygulama
için `E2E_FLATPAK_APP` verilebilir. Testler **canlı ağa** bağlıdır;
Fedora/Flathub içeriği değişirse sayılar kayabilir.

## Sınırlamalar

- Yalnız C++ çekirdeği; QML arayüzü, tepsi, çevrimdışı sistem yükseltmesi
  (`SystemOfflineUpgrade`) ve `SourceManager` (pkexec yardımcısı) kapsam dışı.
- Polkit kuralı onay penceresini atlar; gerçek kimlik doğrulama akışı sınanmaz.
- ETA doğruluk eşiği (`c3`) yalnız ağ indirmesi >= 6 sn sürdüğünde uygulanır;
  hızlı ağda indirme hız yükselme evresinde biter ve yalnız eğilim doğrulanır.
  Doğruluk ayrıca `tests/packages/test_transfer_estimate.cpp` içinde gerçek bir
  izle sınanır.
- Hız/ETA karşılaştırması ağ hızına duyarlıdır; çok kısa (<1-2 sn) indirmelerde
  ilgili alt test `SKIP` olur.
