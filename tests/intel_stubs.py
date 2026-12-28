# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Writes a dummy for every function Intel's readtest needs that the library does not
# have. A dummy prints MISSING and stops the program.
#   intel_stubs.py <nm> <symbol prefix> <output.c> <readtest object> <library>...
import re, subprocess, sys

nm, prefix, output, obj = sys.argv[1:5]
libraries = sys.argv[5:]

def symbols(path, undefined):
    out = subprocess.run([nm, path], capture_output=True, text=True, check=True).stdout
    found = set()
    for line in out.splitlines():
        f = line.split()
        if len(f) >= 2 and (f[-2] == "U") == undefined:
            found.add(f[-1][len(prefix):] if f[-1].startswith(prefix) else f[-1])
    return found

defined = set().union(*(symbols(library, False) for library in libraries))
missing = {s for s in symbols(obj, True) - defined
           if re.match(r"_*(bid|binary)", s)}
with open(output, "w") as f:
    f.write("#include <stdio.h>\n#include <stdlib.h>\n")
    for s in sorted(missing):
        f.write('void %s(void);\nvoid %s(void) { puts("MISSING %s"); exit(3); }\n' % (s, s, s))
