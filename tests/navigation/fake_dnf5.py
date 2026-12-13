#!/usr/bin/python3
# Navigation1 testleri için sahte "dnf5 repoquery": yalnız son argümandaki paket adına bakar.
import sys
import time

REPOS = {
    "kate": ["fedora", "updates"],
    "ro-control": ["ro-asd-beta"],
    # Sağlayıcı eşleşmesi: farklı adlı satır sayılmamalı.
    "virtual-name": [],
}

package = sys.argv[-1]
if package == "slow-package":
    time.sleep(5)
if package == "broken-metadata":
    print("Failed to download metadata", file=sys.stderr)
    sys.exit(1)
if package == "virtual-name":
    print("real-provider\tfedora")
for repo in REPOS.get(package, []):
    print(f"{package}\t{repo}")
