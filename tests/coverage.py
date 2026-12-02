# SPDX-License-Identifier: MIT
# Lists every function in Intel's header that involves decimal128, and whether this
# library has it, from the header and the built library.
#   coverage.py <nm> <symbol prefix> <libbid.a> <bid_functions.h> <COVERAGE.md> [--write]
# Without --write, fails if COVERAGE.md is out of date.
import re, subprocess, sys

nm, prefix, library, header, report = sys.argv[1:6]
text = open(header, encoding="latin-1").read()
text = re.sub(r"//.*", "", re.sub(r"/\*.*?\*/", "", text, flags=re.S))
declared = set(re.findall(r"\b((?:bid|binary)\w*)\s*\(", text))
out = subprocess.run([nm, library], capture_output=True, text=True, check=True).stdout
defined = set()
for line in out.splitlines():
    f = line.split()
    if len(f) == 3 and f[1] == "T" and f[2].startswith(prefix + "__bid"):
        defined.add(f[2][len(prefix) + 2:])

TRIG = {"bid128_" + n for n in "sin cos tan asin acos atan atan2 sinh cosh tanh asinh acosh atanh".split()}
MATH = {"bid128_" + n for n in "exp2 log2 hypot erf erfc lgamma tgamma".split()}
BINARY = {"binary%s_to_bid128" % n for n in (32, 64, 80, 128)} | {"bid128_to_binary%s" % n for n in (32, 64, 80, 128)}

groups = [
    ("Provided", "", defined),
    ("Never provided: trig", "", TRIG),
    ("Not yet provided: math", "", MATH),
    ("Not yet provided: binary floating point", "", BINARY),
    ("Not provided: libbid's internal rounding helpers",
     "Declared in libbid's header, but part of how it works inside.",
     {"bid_round64_2_18", "bid_round128_19_38", "bid_round192_39_57", "bid_round256_58_76"}),
    ("Out of scope: results in decimal32 or decimal64, with decimal128 operands", "",
     {n for n in declared if re.match(r"bid(32|64)[dq]*q[dq]*_", n) or n in ("bid32_nexttoward", "bid64_nexttoward")}),
]
listed = set().union(*(g[2] for g in groups))
other = declared - listed
problems = []
for n in sorted(defined - declared):
    problems.append("not in the header: " + n)
for title, _, names in groups[1:]:
    for n in sorted(names & defined):
        problems.append("provided, but listed under '%s': %s" % (title, n))
    for n in sorted(names - declared):
        problems.append("not in the header: " + n)
for n in sorted(other):
    if not re.match(r"bid(32|64)_|binary\d+_to_bid(32|64)$|bid(32|64)\w*_|bid_\w*(32|64)$", n):
        problems.append("in no group: " + n)

lines = ["# What this library provides", "",
         "Made by `tests/coverage.py`, which also checks it.", "",
         "Intel's header declares %d functions. The %d not listed here work only on decimal32," % (len(declared), len(other)),
         "decimal64 and binary floating point, and are out of scope.", ""]
for title, note, names in groups:
    lines += ["## %s (%d)" % (title, len(names)), ""] + ([note, ""] if note else [])
    row = ""
    for n in sorted(names):
        if len(row) + len(n) + 4 > 92:
            lines.append(row.rstrip())
            row = ""
        row += "`%s` " % n
    lines += [row.rstrip(), ""]
result = "\n".join(lines)
if "--write" in sys.argv:
    open(report, "w").write(result)
elif open(report).read() != result:
    problems.append("COVERAGE.md is out of date")
print("%d provided" % len(defined))
print("\n".join(problems))
sys.exit(bool(problems))
