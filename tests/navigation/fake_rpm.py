#!/usr/bin/python3
# Navigation1 testleri için sahte "rpm -q": yalnız installed-only kurulu sayılır.
import sys

package = sys.argv[-1]
if package == "installed-only":
    print(package)
    sys.exit(0)
print(f"package {package} is not installed")
sys.exit(1)
