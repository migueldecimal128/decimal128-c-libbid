# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Fails if the library exports a name that is neither libbid's nor prefixed.
#   check_symbols.py <nm> <symbol prefix> <libbid.a>
import re, subprocess, sys

nm, prefix, library = sys.argv[1:]
out = subprocess.run([nm, library], capture_output=True, text=True, check=True).stdout
bad = set()
good = 0
for line in out.splitlines():
    f = line.split()
    if len(f) == 3 and f[1].isupper() and f[1] != "U":
        n = f[2][len(prefix):] if f[2].startswith(prefix) else f[2]
        if re.match(r"__bid|__binary|d128bid_", n):
            good += 1
        else:
            bad.add(n)
print("%d names are fine, %d are not" % (good, len(bad)))
print("\n".join(sorted(bad)[:20]))
sys.exit(bool(bad) or good == 0)
