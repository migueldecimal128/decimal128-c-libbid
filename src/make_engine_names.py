# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Rewrites src/engine_names.h from a built library. Run it when the engine gains a symbol:
#   make_engine_names.py <nm> <symbol prefix> <libbid.a> <engine_names.h>
# It keeps the names already listed, and adds new ones.
import re, subprocess, sys

nm, prefix, library, header = sys.argv[1:]
out = subprocess.run([nm, library], capture_output=True, text=True, check=True).stdout
names = set()
for line in out.splitlines():
    f = line.split()
    if len(f) == 3 and f[1] in "TDSBRCV":
        n = f[2][len(prefix):] if f[2].startswith(prefix) else f[2]
        if not re.match(r"__bid|d128bid_", n):
            names.add(n)
try:
    names |= set(re.findall(r"#define (\w+) d128bid_engine_", open(header).read()))
except FileNotFoundError:
    pass
with open(header, "w") as f:
    f.write("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n"
            "// Made by make_engine_names.py. Gives the engine's global names a prefix, so that they\n"
            "// cannot clash with a program's own.\n")
    for n in sorted(names):
        f.write("#define %s d128bid_engine_%s\n" % (n, n))
print(len(names))
