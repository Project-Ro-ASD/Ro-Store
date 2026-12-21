# İlk açılış uygulama seçimi (sözleşme v1)

Ro-Plasma-Setup'ın Tercihler sayfası ile Ro-Store arasındaki sözleşme. Sayfa
kataloğu okur ve kullanıcının seçimini bir dosyaya yazar; kendisi hiçbir şey
kurmaz. Kurulumu Ro-Store'un root servisi yapar.

| Dosya | Yazan | Okuyan |
|---|---|---|
| `/usr/share/ro-store/firstboot/catalog-v1.json` (+ `icons/`) | ro-store paketi | sihirbaz, servis |
| `/var/lib/ro-asd/firstboot/apps/selection-v1.json` | sihirbaz (`plasma-setup` kullanıcısı) | servis |
| `/var/lib/ro-store/firstboot/status-v1.json` | servis (root) | Ro-Store, `ro-store --firstboot` |
| `/var/lib/ro-store/firstboot/finished` | servis | systemd koşulları |

## Katalog

Kaynak dosya `packaging/firstboot/catalog-v1.json`.

- Kategori sırası sayfanın sırasıdır; her kategoride en çok 3 uygulama olur.
- `id` şu desene uyar: `^[a-z0-9][a-z0-9._-]{0,63}$`.
- `icon` içinde `/` varsa kataloğa göre göreli bir dosyadır, yoksa tema adıdır.
- Seçilebilir girdide `rpm` ya da `flatpak` zorunludur. `rpm` yalnız Fedora'nın
  resmi deposundaki ad olabilir.
- `available: false` olan girdi "yakında" diye gösterilir, seçilemez.
- `preinstalled` yalnız `defaultHandler` kategorisinde olabilir, kategoride en
  çok bir tane.
- Sihirbazın kullanmadığı, Ro-Store'a özel iki alan:
  - `remove`: yalnız `preinstalled` girdide. Kaldırılabilecek paketlerin
    desenleridir (ad ya da `ad-*`).
  - `desktop`: `defaultHandler` kategorisinde. Tarayıcıda tek bir `.desktop`
    dosya adıdır. Ofiste `{document, spreadsheet, presentation}` nesnesidir.

`tests/firstboot/test_firstboot.cpp` paketlenen kataloğu bu kurallara göre
denetler. Simgeleri yenilemek için:

```
scripts/firstboot-icons.py
```

## Seçim dosyası

Sihirbaz bu dosyayı her değişiklikte baştan yazar. Kullanıcı hiçbir şeye
dokunmadıysa dosya yoktur ve yapılacak bir iş de yoktur.

Dosya root olmayan bir kullanıcıya ait olduğu için servis şunlara uyar:

- Dosyayı `O_NOFOLLOW` ile açar; yalnız düzenli ve 64 KiB'tan küçük bir
  dosyayı kabul eder.
- Girdilerden yalnız `id` ve `category` alanlarını okur.
  - Kimlik katalogda olmalı ve aynı kategoride bulunmalı.
  - `install` girdisi seçilebilir olmalı ve kurulu gelen uygulama olmamalı.
  - `remove` girdisi kurulu gelen uygulama olmalı. Aynı kategoride kurulacak
    bir uygulama da bulunmalı; yoksa sistem tarayıcısız ya da ofis
    uygulamasız kalırdı.
  - `defaults` içindeki her değer o kategorideki bir uygulama olmalı.

## Servis

`ro-store-firstboot.path`, `/etc/plasma-setup-done` dosyası oluşunca
`ro-store-firstboot.service`'i başlatır. Servis iş bitince `finished`
işaretini bırakır; ondan sonra path birimi de başlamaz. Yarıda kalırsa (ağ
yok, kapatıldı) sonraki açılışta sürer.

Canlı ISO'da birimler çalışmaz (`ConditionKernelCommandLine=!rd.live.image`):
`livesys-kde` orada `/etc/plasma-setup-done` dosyasını sihirbaz olmadan, boş
oluşturur ve ro-Installer canlı sistemin `/var` dizinini diske kopyalar. Seçim
dosyası yoksa `finished` yalnız `/etc/plasma-setup-done` dosyasını sihirbaz
yazdıysa ("Plasma Setup completed …") bırakılır: kullanıcı hiçbir şey
seçmemiştir ve servis bir daha çalışmaz. Dosya boşsa servis iz bırakmadan çıkar.

1. Ağı bekler (`nmcli networking connectivity`).
2. Her uygulamayı kurar:
   - Önce zaten kurulu mu diye bakar.
   - RPM `fedora` ya da `updates` deposunda varsa `dnf5 install` çalıştırır.
   - Yoksa ya da RPM kurulumu başarısızsa
     `flatpak --system install --noninteractive flathub` çalıştırır.
   - Kurulamazsa üç kez dener.
3. Kurulu gelen uygulamayı kaldırır:
   - Yalnız aynı kategoride bir kurulum başarılıysa ve internet varsa.
   - Kaldırılacak paketler, katalogdaki desenlere uyan kurulu paketlerdir.
   - İşlemi `dnf5 remove --store` ile kaydeder; kullanılmayan bağımlılıklar
     silinmez.
   - `transaction.json`'da bu paketlerin kaldırılması dışında bir satır varsa
     kaldırmaz; uygunsa kaydedilen işlemi `dnf5 replay` ile uygular.
4. Varsayılan uygulamayı çözer:
   - Kullanıcının seçtiği uygulama kurulduysa o seçilir.
   - Kurulamadıysa ama eskisi kaldırıldıysa, kategoride kurulan ilk uygulama
     seçilir.
   - Sonucu durum dosyasının `defaults` alanına yazar.

Denemek için kuru çalıştırma (root gerekmez). Sorgular ve dnf çözümü gerçektir,
ama hiçbir paket kurulmaz ya da kaldırılmaz:

```
/usr/libexec/ro-store/ro-store-firstboot --dry-run --selection seçim.json --state-dir /tmp/fb
```

## Kullanıcı tarafı

- **Ro-Store penceresi:** Kenar çubuğunda "İlk kurulum n/m" kartı gösterir.
- **`ro-store-firstboot-notify.service` (kullanıcı birimi, `ro-store --firstboot`):**
  - Her kullanıcı için bir kez çalışır.
  - İlerlemeyi ve sonucu bildirir.
  - Kurulum bitince `defaults` içindeki uygulamaları kullanıcının varsayılanı
    yapar: `~/.config/mimeapps.list` ve tarayıcı için kdeglobals
    `[General] BrowserApplication`.
  - Bunu yalnız uygulamanın `.desktop` dosyası sistemde bulunuyorsa yapar.
