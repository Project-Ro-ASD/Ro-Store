#!/bin/bash
# YALNIZ e2e: gerçek flatpak'ı çalıştırır; tek fark 'remotes' çıktısında
# seçenek sütunu boşken flatpak'ın sondaki sekmeyi yazmaması (Ro-Store
# ayrıştırıcısı 3 sütun bekliyor). Bu sayede Flatpak kurulum akışı, bilinen
# ayrıştırma hatasından bağımsız olarak uçtan uca sınanabilir.
set -o pipefail
for a in "$@"; do
    if [ "$a" = remotes ]; then
        /usr/bin/flatpak "$@" | awk -F'\t' 'BEGIN{OFS="\t"} NF==2{print $0, ""; next} {print}'
        exit "${PIPESTATUS[0]}"
    fi
done
exec /usr/bin/flatpak "$@"
