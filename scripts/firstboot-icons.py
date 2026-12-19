#!/usr/bin/env python3
"""Refresh the icons of the first-boot catalog from Flathub.

The Plasma Setup Preferences page shows apps that are not installed yet, so a theme
icon name does not resolve: every entry ships its own file under
packaging/firstboot/icons/. RPM builds run without network, so the files are kept in
the repository; run this script when the catalog changes and commit the result.

The file name is the Flathub application id (the same id AppStream uses for the RPM
apps), e.g. icons/com.brave.Browser.png -> dl.flathub.org .../128x128/com.brave.Browser.png.
SVG entries (Ro's own apps) are maintained by hand.
"""

import argparse
import json
import pathlib
import sys
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
CATALOG = ROOT / "packaging" / "firstboot" / "catalog-v1.json"
URL = "https://dl.flathub.org/repo/appstream/x86_64/icons/128x128/{}.png"
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="only report missing files, download nothing")
    args = parser.parse_args()

    catalog = json.loads(CATALOG.read_text())
    missing = []
    for category in catalog["categories"]:
        for app in category["apps"]:
            icon = app.get("icon", "")
            if "/" not in icon:
                continue
            path = CATALOG.parent / icon
            if args.check or path.suffix != ".png":
                if not path.is_file():
                    missing.append(icon)
                continue
            request = urllib.request.Request(URL.format(path.stem),
                                             headers={"User-Agent": "Ro-Store icon refresh"})
            with urllib.request.urlopen(request, timeout=30) as reply:
                data = reply.read()
            if not data.startswith(PNG_MAGIC):
                sys.exit(f"{path.stem}: Flathub did not return a PNG")
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            print(f"{icon}: {len(data)} bytes")
    if missing:
        sys.exit("missing icons: " + ", ".join(missing))


if __name__ == "__main__":
    main()
