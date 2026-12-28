# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Prints the size table of RESULTS.md (macOS only).
#   size.py <Intel's libbid.a> <our libbid.a>
# For each set of functions, links a program that only refers to them, with everything
# it does not need left out, and takes away the size of an empty program.
import os, re, subprocess, sys, tempfile

intel, ours = map(os.path.abspath, sys.argv[1:3])
work = tempfile.mkdtemp()

def defined(library):
    out = subprocess.run(["nm", "-gU", library], check=True, capture_output=True, text=True).stdout
    return set(re.findall(r" T _(__bi(?:d|nary)\w+)", out))

def linked(library, names):
    with open(work + "/p.c", "w") as f:
        for n in names:
            f.write("extern void %s(void);\n" % n)
        f.write("void *volatile keep;\nint main(void) {\n")
        for n in names:
            f.write("    keep = (void *)%s;\n" % n)
        f.write("    return 0;\n}\n")
    subprocess.run(["cc", "-O2", "-w", work + "/p.c", library, "-lm", "-Wl,-dead_strip,-map," + work + "/map", "-o", work + "/p"], check=True)
    out = subprocess.run(["size", "-m", work + "/p"], check=True, capture_output=True, text=True).stdout
    code = data = 0
    for section, size in re.findall(r"Section (\w+): (\d+)", out):
        if section == "__text":
            code += int(size)
        elif section not in ("__unwind_info", "__eh_frame", "__stubs", "__got"):
            data += int(size)
    return code, data

def measure(names):
    sizes = []
    for library in (intel, ours):
        empty, full = linked(library, []), linked(library, names)
        sizes.append((full[0] - empty[0], full[1] - empty[1]))
    return sizes

def table(rows, part):
    print("| functions | Intel | ours | ours / Intel |\n|---|--:|--:|--:|")
    for label, sizes in rows:
        i, o = (sum(x) if part is None else x[part] for x in sizes)
        print("| %s | %s | %s | %.2f |" % (label, kb(i), kb(o), o / i))

def kb(n):
    return "{:,.0f} KB".format(n / 1024)

# The data in the last linked program, by name, from the linker's map.
def largest(library, names, count=8):
    linked(library, names)
    text = open(work + "/map").read().split("# Dead Stripped")[0]
    sections = [(int(a, 16), int(n, 16)) for a, n, s in re.findall(r"^(0x\w+)\t(0x\w+)\t__\w+\t(__\w+)", text, re.M)
                if s in ("__const", "__data")]
    total = {}
    for a, n, name in re.findall(r"^(0x\w+)\t(0x\w+)\t\[ *\d+\] _(\w+)$", text, re.M):
        if any(start <= int(a, 16) < start + size for start, size in sections):
            x = total.setdefault(name.replace("d128bid_engine_", ""), [0, 0])
            x[0] += int(n, 16)
            x[1] += 1
    best = sorted(total.items(), key=lambda t: -t[1][0])[:count]
    return ["`%s`%s %s" % (n, " (%d copies)" % c if c > 1 else "", "%.1f KB" % (z / 1024)) for n, (z, c) in best]

common = sorted(defined(intel) & defined(ours))
trig = re.compile(r"__bid128_a?(sin|cos|tan)h?2?$|__bid128_atan2$")
math = re.compile(r"__bid128_(exp|exp2|exp10|expm1|log|log2|log10|log1p|pow|cbrt|hypot|erf|erfc|lgamma|tgamma)$")
basic = ["__bid128_" + n for n in "add sub mul div from_string to_string quiet_less quiet_equal".split()]
rows = [
    ("all %d functions in both" % len(common), measure(common)),
    ("all but trig and hyperbolic", measure([n for n in common if not trig.match(n)])),
    ("also without exp, log, pow, roots, erf and gamma",
     measure([n for n in common if not trig.match(n) and not math.match(n)])),
    (" ".join("`%s`" % n[9:] for n in basic), measure(basic)),
]
print("Code and tables together:\n")
table(rows, None)
print("\nTables and other data only:\n")
table(rows, 1)
print("\nCode only:\n")
table(rows, 0)
print("\nThe largest tables, with all %d functions:\n\n| Intel | ours |\n|---|---|" % len(common))
for i, o in zip(largest(intel, common), largest(ours, common)):
    print("| %s | %s |" % (i, o))
