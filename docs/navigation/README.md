# Ro-Store Navigation1 (oturum D-Bus, sözleşme sürümü 1)

Başka Ro-ASD uygulamaları (ilk istemci: ro-Control) Ro-Store'da bir paketin
ayrıntı sayfasını ya da aramayı açtırabilir. Arayüz **yalnız gezinme** sağlar:
kurulum, kaldırma, güncelleme ya da ayrıcalıklı hiçbir işlem başlatamaz. İşlemi
kullanıcı, açılan sayfadaki düğmeyle ve Ro-Store'un mevcut onay/Polkit akışıyla
başlatır.

Sözleşme, ro-Control deposundaki `docs/ROC-INT-001-RO-STORE.md` önerisine
(`main`) göre uygulanmıştır.

| Alan | Değer |
| --- | --- |
| Veriyolu | Oturum (session) |
| Servis | `org.projectro.RoStore` |
| Nesne | `/org/projectro/RoStore/Navigation` |
| Arayüz | `org.projectro.RoStore.Navigation1` |
| Introspection | [org.projectro.RoStore.Navigation1.xml](org.projectro.RoStore.Navigation1.xml) |
| Etkinleştirme | `/usr/share/dbus-1/services/org.projectro.RoStore.service` |

## Metotlar

| Metot | İmza | Davranış |
| --- | --- | --- |
| `GetCapabilities()` | `() → (u, as)` | `1` ve `["open_package", "open_search", "repository_hint"]` |
| `OpenPackage(s packageId, s repositoryId)` | `(ss) → ()` | Paketin ayrıntı sayfasını açar. Başarı, sayfa açıldıktan sonra döner. |
| `OpenSearch(s packageId, s repositoryId)` | `(ss) → ()` | Arama sayfasını paket adıyla açar. Başarı, sayfa açıldıktan sonra döner. |

`repositoryId` isteğe bağlıdır; boş dize "depo ipucu yok" demektir.

### Paket çözümleme

- Paket, `dnf5 repoquery --available` ile etkin depolarda (yerel mimari ve
  `noarch`) aranır; kurulu paketler `rpm -q` ile de kabul edilir. Sorgu salt
  okunurdur, ayrıcalık istemez.
- Depo ipucu verilirse paket **o depodan** sunulmalıdır. Paket başka depolarda
  olsa bile ipucu eşleşmezse `NotFound` döner; başka depoya sessizce geçilmez.
  Açılan sayfada kurulum yalnız o depoyla sınırlıdır.
- Paket birleşik katalogda bir uygulamaysa zengin uygulama sayfası, değilse
  (sürücü, firmware, `kernel-devel` vb.) yalın RPM sayfası açılır.
- `OpenSearch` depo ipucu olmadan paket sorgusu yapmaz. İpucu verilirse paketin o
  depoda olduğu doğrulanır; arama sonuçları yine tüm kaynakları gösterir.

### Girdi kuralları

ro-Control `RoStoreClient` ile aynıdır; sunucu yeniden doğrular.

- Paket kimliği: `\A[A-Za-z0-9][A-Za-z0-9._+-]{0,127}\z`, `..` içermez,
  `unknown` (büyük/küçük harf duyarsız) değildir.
- Depo kimliği: `\A[A-Za-z0-9][A-Za-z0-9._:-]{0,127}\z`, `..` içermez.

## Hatalar

Ön ek: `org.projectro.RoStore.Navigation1.Error.`

| Son ek | Ne zaman |
| --- | --- |
| `InvalidArgument` | Paket ya da depo kimliği kurallara uymuyor. |
| `NotFound` | Paket etkin depolarda yok ya da verilen depodan sunulmuyor. |
| `TemporarilyUnavailable` | 20 saniyede tamamlanamadı (soğuk başlangıç dahil), paket metadata'sı geçici olarak okunamadı ya da bekleyen istek sayısı 8'i aştı. |
| `Failed` | Sorgu aracı başlatılamadı ya da görünüm açılamadı. |
| `Unsupported` | Ayrılmış; bu sürüm üretmez. |

Ro-Store yanıt vermeden kapanırsa istemci D-Bus'ın kendi hatalarını
(`NoReply`, `ServiceUnknown`, `Disconnected`) alır. ro-Control bunları
`temporarily_unavailable` olarak gösterir.

## Soğuk ve sıcak başlangıç

- **Soğuk:** Ro-Store kapalıysa D-Bus aktivasyon dosyası `ro-store`'u başlatır.
  İstek, arayüz yüklenene kadar bekletilir; sonra aynı gezinme yolu kullanılır.
- **Sıcak:** Çalışan örnek pencereyi öne getirir (simge durumundan ya da sistem
  tepsisinden de) ve görünümü açar.
- **Tek örnek:** Ro-Store çalışırken yeniden başlatılırsa yeni süreç isteğini
  `org.projectro.RoStore.Application1` (nesne `/org/projectro/RoStore`) ile
  çalışan örneğe iletip çıkar. QA çalıştırmaları (`--qa-*`) adı yalnız
  `--qa-navigation` ile alır.

## Application1 (iç arayüz, sürümsüz)

Ro-Store'un kendi süreçleri arasında kullanılır; başka uygulamalar Navigation1'i
kullanmalıdır.

| Metot | İmza | Ne zaman |
| --- | --- | --- |
| `Activate()` | `() → ()` | Argümansız ikinci `ro-store` çağrısı: pencereyi öne getirir. |
| `ActivateSection(s section, s activationToken)` | `(ss) → ()` | `ro-store --section updates` (bildirim, tepsi, Sistem Ayarları girişi, `.desktop` eylemi). |
| `Open(as uris, s activationToken)` | `(ass) → ()` | `ro-store %U`: `appstream://`, `appstream:`, `flatpak+https://`, yerel `.rpm` / `.flatpakref` / `.flatpakrepo`. |

`activationToken`, ikinci sürecin aldığı `XDG_ACTIVATION_TOKEN`'dır (Wayland'de
pencereyi öne getirmek için); boş olabilir. Bağlantılar hiçbir kurulum başlatmaz:
uygulama sayfası ya da bilgi ve onay penceresi açılır.

## Örnek çağrılar

```sh
gdbus call --session --dest org.projectro.RoStore \
  --object-path /org/projectro/RoStore/Navigation \
  --method org.projectro.RoStore.Navigation1.GetCapabilities
# (uint32 1, ['open_package', 'open_search', 'repository_hint'])

gdbus call --session --dest org.projectro.RoStore \
  --object-path /org/projectro/RoStore/Navigation \
  --method org.projectro.RoStore.Navigation1.OpenPackage kate ''
# ()

gdbus call --session --dest org.projectro.RoStore \
  --object-path /org/projectro/RoStore/Navigation \
  --method org.projectro.RoStore.Navigation1.OpenPackage kate ro-asd-beta
# Error: GDBus.Error:org.projectro.RoStore.Navigation1.Error.NotFound:
#   package is not available from repository ro-asd-beta
```

İstemci testleri için yanıt örnekleri [fixtures](fixtures/) klasöründedir:
başarı, sürüm uyuşmazlığı, yanlış depo, bulunamayan paket, geçersiz girdi,
geçici hata ve bağlantı kopması.

## Testler

- `tests/navigation/test_navigation.cpp` (`ctest -R navigation`): özel bir
  oturum veriyolunda (`dbus-run-session`) ayrı istemci bağlantısından gerçek
  D-Bus çağrıları yapar. Kapsam: yetenekler, yayımlanan introspection ile canlı
  nesnenin eşleşmesi, geçerli paket, depo ipucu, yanlış depo, bulunamayan paket,
  geçersiz girdi, yanlış tür, geçici metadata hatası, sorgu aracı yokluğu, zaman
  aşımı, açılamayan görünüm, soğuk başlangıçta bekletme, bekleyen istek sınırı,
  arama.
- Canlı kabul (11 Aralık 2026, Fedora 44 konteyneri, gerçek dnf5 depoları):
  - Kapalı Ro-Store D-Bus ile etkinleşti ve `OpenPackage kate` 4,2 saniyede
    açıldı.
  - Çalışan örnekte arama, katalog dışı sürücü paketi (`mesa-vulkan-drivers`),
    depo ipuçları ve hata durumları doğru yanıt verdi.
  - İkinci başlatma çalışan pencereyi öne getirip 0 koduyla çıktı.
  - rpm veritabanı değişmedi.
  - ro-Control ile iki uygulamalı kabul, ro-Control'ün D-Bus taşıyıcısı
    bağlandığında yapılacaktır.
