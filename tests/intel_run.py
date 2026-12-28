# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Runs Intel's readtest on the lines of readtest.in that test the given functions.
#   intel_run.py <readtest> <readtest.in> <functions file> [<skipped lines file>]
# Fails on any failed, skipped, missing or uncounted test.
import os, re, subprocess, sys

readtest, corpus, functions = sys.argv[1:4]

def words(path):
    with open(path) as f:
        return {w for line in f for w in line.split("#")[0].split()}

wanted = words(functions)
skipped = {int(w) for w in words(sys.argv[4])} if len(sys.argv) > 4 else set()
with open(corpus, encoding="latin-1", newline="") as f:
    lines = f.read().split("\n")

# readtest has two blocks for bid128_fmod, so each of its lines runs twice.
with open(os.path.join(os.path.dirname(corpus), "readtest.h"), encoding="latin-1") as f:
    blocks = re.findall(r'strcmp ?\(func, "(\w+)"\)', f.read())

chosen, counts, expected = [], {}, 0
for number, line in enumerate(lines, 1):
    name = line.split(None, 1)[0] if line.strip() else ""
    if name not in wanted or number in skipped:
        continue
    # readtest itself passes over lines for the other size of long.
    size = re.search(r"longintsize=(\d+)", line)
    if size and size[1] != "64":
        continue
    chosen.append(line.rstrip("\r"))
    expected += blocks.count(name)
    counts[name] = counts.get(name, 0) + 1

run = subprocess.run([readtest], input="".join(c + "\n" for c in chosen),
                     capture_output=True, text=True, encoding="latin-1")
failures, bad = {}, [l for l in run.stdout.splitlines() if re.match("MISSING|SKIPPED|Error|Internal|Unknown", l)]
for m in re.finditer(r"^// Full input string: (\S+)", run.stdout, re.M):
    failures[m[1]] = failures.get(m[1], 0) + 1
total = re.search(r"^Total tests: (\d+)", run.stdout, re.M)
ran = int(total[1]) if total else 0

for name in sorted(wanted):
    print("%-32s %6d tests %6d failed" % (name, counts.get(name, 0), failures.get(name, 0)))
print("%d functions, %d tests chosen, %d run, %d failed" % (len(wanted), len(chosen), ran, sum(failures.values())))
for l in bad[:5]:
    print(l)
if failures:
    print(run.stdout[:2000])
untested = wanted - counts.keys()
if untested:
    print("no test lines: " + " ".join(sorted(untested)))
sys.exit(bool(run.returncode or bad or failures or untested or ran != expected))
