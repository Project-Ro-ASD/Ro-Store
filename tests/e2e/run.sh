#!/usr/bin/env bash
# Ro-Store uçtan uca testleri: tek komut. Ana makineye hiçbir şey kurulmaz;
# her şey systemd'li bir Fedora 44 konteynerinde çalışır ve sonunda silinir.
#
# Kullanım:  tests/e2e/run.sh [--online-only|--offline-only] [--keep]
# Ortam:     E2E_RPM, E2E_BIG_RPM, E2E_FLATPAK_APP, E2E_MIN_APPS (bkz. README.md)
#            E2E_ARGS  Qt Test'e geçirilecek ek argümanlar (örn. "a1_rpmInstall")
#            E2E_PODMAN_ARGS  podman run'a ek argümanlar
#            E2E_SKIP_RO_ASD  dolu ise ro-asd-beta tanılama aşaması atlanır
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
OUT="$HERE/out"
BASE_IMG="localhost/ro-store-build:f44"
IMG="localhost/ro-store-e2e:f44"
NAME_ON="ro-store-e2e-online-$$"
NAME_OFF="ro-store-e2e-offline-$$"
MODE=all
KEEP=0
for a in "$@"; do
    case "$a" in
        --online-only) MODE=online ;;
        --offline-only) MODE=offline ;;
        --keep) KEEP=1 ;;
        -h|--help) sed -n 2,9p "$0"; exit 0 ;;
        *) echo "bilinmeyen argüman: $a" >&2; exit 2 ;;
    esac
done

log() { printf '\n== %s ==\n' "$*"; }

# Kaynak anlık görüntüsü: başka biri src/ düzenlerken kararlı derleme sağlar ve
# kullanıcının deposuna SELinux etiketi uygulanmasını önler.
SNAP="$(mktemp -d -t ro-store-e2e-src.XXXXXX)"
chmod 755 "$SNAP"   # test kullanıcısı (konteyner içi) dizine girebilmeli
mkdir -p "$SNAP/tests"
cp -a "$REPO/src" "$SNAP/src"
mkdir -p "$SNAP/tests/e2e"
( cd "$HERE" && tar --exclude=./out -cf - . ) | tar -xf - -C "$SNAP/tests/e2e"

cleanup() {
    rm -rf "$SNAP"
    if [ "$KEEP" = 1 ]; then
        echo "--keep: konteynerler silinmedi ($NAME_ON $NAME_OFF)"; return
    fi
    podman rm -f "$NAME_ON" "$NAME_OFF" "$NAME_ASD" >/dev/null 2>&1 || true
}
trap cleanup EXIT

command -v podman >/dev/null || { echo "podman gerekli" >&2; exit 2; }

# 1) Temel imaj (başka bir süreç hâlâ oluşturuyor olabilir): en çok 25 dk bekle.
log "Temel imaj: $BASE_IMG"
for i in $(seq 1 25); do
    podman image exists "$BASE_IMG" && break
    echo "temel imaj yok, 60 sn sonra yeniden denenecek ($i/25)"
    sleep 60
done
podman image exists "$BASE_IMG" || { echo "temel imaj oluşmadı: $BASE_IMG" >&2; exit 2; }

mkdir -p "$OUT"
rm -f "$OUT"/*.xml "$OUT"/*.log "$OUT"/summary.txt "$OUT"/bin/* 2>/dev/null || true
mkdir -p "$OUT/bin"

# 2) Test imajı
log "Test imajı oluşturuluyor: $IMG"
podman build -t "$IMG" -f "$HERE/Containerfile" "$HERE" 2>&1 | tee "$OUT/image-build.log" | tail -n 5

# systemd'li konteyner başlat; hazır olana dek bekle.
start_container() {
    local name="$1"; shift
    # shellcheck disable=SC2086
    podman run -d --name "$name" --systemd=always \
        -v "$SNAP:/src:ro,Z" \
        ${E2E_PODMAN_ARGS:-} "$@" "$IMG" >/dev/null
    local ok=0
    for i in $(seq 1 90); do
        if podman exec "$name" systemctl is-active dbus-broker >/dev/null 2>&1 \
            && podman exec "$name" busctl --system status >/dev/null 2>&1 \
            && podman exec "$name" systemctl start polkit >/dev/null 2>&1; then
            ok=1; break
        fi
        sleep 1
    done
    if [ "$ok" != 1 ]; then
        echo "systemd/dbus hazır olmadı ($name)" >&2
        podman exec "$name" systemctl --no-pager --failed 2>&1 | head -20 >&2 || true
        podman logs "$name" 2>&1 | tail -20 >&2 || true
        return 1
    fi
    podman exec "$name" systemctl is-system-running 2>&1 | sed "s/^/$name sistem durumu: /" || true
}

run_suite() {   # run_suite <konteyner> <e2e-online|e2e-offline> <etiket>
    local name="$1" bin="$2" label="$3"
    set +e
    # shellcheck disable=SC2086
    podman exec -u tester -e HOME=/home/tester -e XDG_RUNTIME_DIR=/tmp/xdg-run \
        -e E2E_RPM -e E2E_BIG_RPM -e E2E_FLATPAK_APP -e E2E_MIN_APPS -e E2E_RO_ASD_CASE \
        -e QTEST_FUNCTION_TIMEOUT="${QTEST_FUNCTION_TIMEOUT:-3600000}" \
        -w /home/tester "$name" sh -c \
        "mkdir -p /tmp/xdg-run /tmp/e2e-out && chmod 700 /tmp/xdg-run && \
         /build/$bin -o /tmp/e2e-out/$label.xml,junitxml -o -,txt ${E2E_ARGS:-}" \
        2>&1 | tee "$OUT/$label.log"
    local rc=${PIPESTATUS[0]}
    set -e
    podman cp "$name:/tmp/e2e-out/$label.xml" "$OUT/$label.xml" 2>/dev/null || true
    return "$rc"
}

RC_ON=0; RC_OFF=0; RC_ASD=0
NAME_ASD="ro-store-e2e-roasd-$$"
START=$(date +%s)

if [ "$MODE" != offline ]; then
    log "Çevrimiçi koşu: konteyner başlatılıyor"
    start_container "$NAME_ON"
    log "Ro-Store çekirdeği ve e2e testleri derleniyor"
    podman exec "$NAME_ON" sh -c \
        'cmake -S /src/tests/e2e -B /build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build /build' \
        2>&1 | tee "$OUT/build.log" | tail -n 15
    [ "${PIPESTATUS[0]}" = 0 ] || { echo "DERLEME BAŞARISIZ (bkz. $OUT/build.log)" >&2; exit 3; }
    for b in e2e-online e2e-offline e2e-roasd; do podman cp "$NAME_ON:/build/$b" "$OUT/bin/$b"; done
    log "Çevrimiçi testler (gerçek dnf5daemon + Fedora depoları + Flathub)"
    run_suite "$NAME_ON" e2e-online online || RC_ON=$?
fi

# Üretim ro-asd-beta deposu etkinken daemon davranışı (tanılama): önce anahtar
# dosyaları YOKKEN, sonra VARKEN. Sıra önemli: anahtar bir kez içe aktarılınca
# rpmdb'de kalır. Ayrı konteyner; çevrimiçi derlenen ikili kullanılır.
if [ "$MODE" != offline ] && [ -z "${E2E_SKIP_RO_ASD:-}" ]; then
    log "ro-asd-beta tanılama aşaması"
    start_container "$NAME_ASD"
    podman exec "$NAME_ASD" mkdir -p /build
    podman cp "$OUT/bin/e2e-roasd" "$NAME_ASD:/build/e2e-roasd"
    podman exec "$NAME_ASD" sh -c 'sed -i "/^\[ro-asd-beta\]/,/^$/ s/^enabled=0/enabled=1/" /etc/yum.repos.d/ro-asd.repo
        mkdir -p /root/ro-keys && cp /etc/pki/rpm-gpg/*ro-asd /root/ro-keys/ && rm -f /etc/pki/rpm-gpg/*ro-asd'
    E2E_RO_ASD_CASE=nokey E2E_ARGS="i1_roAsdBetaWithoutKeyIsReportedClearly" \
        run_suite "$NAME_ASD" e2e-roasd roasd-nokey || RC_ASD=$?
    podman exec "$NAME_ASD" sh -c 'cp /root/ro-keys/* /etc/pki/rpm-gpg/'
    E2E_RO_ASD_CASE=key E2E_ARGS="i2_roAsdBetaWithKeyWorks" \
        run_suite "$NAME_ASD" e2e-roasd roasd-key || RC_ASD=$?
fi

if [ "$MODE" != online ]; then
    log "Ağsız koşu: konteyner başlatılıyor (--network=none)"
    start_container "$NAME_OFF" --network=none
    if [ "$MODE" = offline ]; then
        podman exec "$NAME_OFF" sh -c \
            'cmake -S /src/tests/e2e -B /build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build /build' \
            2>&1 | tee "$OUT/build.log" | tail -n 15
        [ "${PIPESTATUS[0]}" = 0 ] || { echo "DERLEME BAŞARISIZ" >&2; exit 3; }
    else
        podman exec "$NAME_OFF" mkdir -p /build
        podman cp "$OUT/bin/e2e-offline" "$NAME_OFF:/build/e2e-offline"
    fi
    log "Ağsız testler"
    run_suite "$NAME_OFF" e2e-offline offline || RC_OFF=$?
fi

END=$(date +%s)

# 3) Özet
python3 - "$OUT" "$((END-START))" <<'PY'
import sys, glob, xml.etree.ElementTree as ET
out, secs = sys.argv[1], int(sys.argv[2])
lines, tot = [], dict(pass_=0, fail=0, skip=0)
for f in sorted(glob.glob(out + "/*.xml")):
    try:
        root = ET.parse(f).getroot()
    except Exception as e:
        lines.append(f"{f}: okunamadı ({e})"); continue
    lines.append(f"[{root.get('name')}]")
    for tc in root.iter("testcase"):
        name = tc.get("name"); t = float(tc.get("time") or 0)
        if name in ("initTestCase", "cleanupTestCase"):
            if tc.find("failure") is None: continue
        if tc.find("failure") is not None:
            st = "KALDI"; tot["fail"] += 1
        elif tc.find("skipped") is not None:
            st = "ATLANDI"; tot["skip"] += 1
        else:
            st = "GEÇTİ"; tot["pass_"] += 1
        msg = ""
        for tag in ("failure", "skipped"):
            e = tc.find(tag)
            if e is not None:
                msg = " - " + (e.get("message") or "")[:200].replace("\n", " ")
        lines.append(f"  {st:8} {name:45} {t:8.1f} sn{msg}")
lines.append(f"TOPLAM: geçti={tot['pass_']} kaldı={tot['fail']} atlandı={tot['skip']}  süre={secs} sn")
open(out + "/summary.txt", "w").write("\n".join(lines) + "\n")
print("\n".join(lines))
PY

if [ "$RC_ON" != 0 ] || [ "$RC_OFF" != 0 ] || [ "$RC_ASD" != 0 ]; then
    echo "BAŞARISIZ: çevrimiçi rc=$RC_ON, ağsız rc=$RC_OFF, ro-asd rc=$RC_ASD" >&2
    exit 1
fi
echo "TÜM TESTLER GEÇTİ"
