# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Writes direct_names.h from entry.c's table and libbid's names in bid_conf.h.in:
#   make_direct_names.py <entry.c> <bid_conf.h.in> <direct_names.h>
# CMake runs it when configuring 000, and again whenever either input changes. The file
# is rewritten only when its contents change.
import re, sys

entry, conf, header = sys.argv[1:]
src = open(entry).read()
public = dict(re.findall(r"^#define (\w+)[ \t]+(__\w+)[ \t]*$", open(conf).read(), re.M))

# TO_INT(T, type) stands for one line per suffix.
body = re.search(r"#define TO_INT\(T, type\)(.*?)\n\n", src, re.S).group(1)
suffixes = re.findall(r"to_##type##_(\w+),", body)

pairs = []  # (core name, libbid name)
for m in re.finditer(r"^(?:ONE|TWO|THREE)\(\w+, [^,]+, (\w+),", src, re.M):
    pairs.append((m.group(1), "bid128_" + m.group(1)))
for m in re.finditer(r"^(?:ONE|TWO|THREE)_NAMED\(\w+, [^,]+, (\w+), (\w+),", src, re.M):
    pairs.append((m.group(2), m.group(1)))
for m in re.finditer(r"^TO_INT\([^,]+, (\w+)\)", src, re.M):
    for s in suffixes:
        name = "to_%s_%s" % (m.group(1), s)
        pairs.append((name, "bid128_" + name))
pairs.append(("fma", "bid128_fma"))

missing = sorted(name for _, name in pairs if name not in public)
if missing:
    sys.exit("make_direct_names.py: not in bid_conf.h.in: " + " ".join(missing))
text = ("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n"
        "// Made by make_direct_names.py. In configuration 000, each function of entry.c's table\n"
        "// has libbid's own signature, so it takes libbid's name and needs no wrapper.\n"
        "#define D128BID_DIRECT_NAMES 1\n")
for core, name in sorted(pairs):
    text += "#define d128bid_%s %s\n" % (core, public[name])
try:
    old = open(header).read()
except FileNotFoundError:
    old = None
if text != old:
    with open(header, "w") as f:
        f.write(text)
