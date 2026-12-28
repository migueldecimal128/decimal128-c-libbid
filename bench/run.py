# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
# Builds and times Intel's library, this one, and decimal128-c alone.
#   run.py <Intel's libbid.a> <decimal128-c> <decimal128-resources> [<runs> [<sessions> [<file>]]]
# Prints the tables of RESULTS.md. With a file, also saves every time there, as JSON.
# Build Intel's library with the same flags as here:
#   make CC=cc CALL_BY_REF=0 GLOBAL_RND=0 GLOBAL_FLAGS=0 CFLAGS_OPT="-O3 -march=native"
# decimal128-c should be at a85f127 or later (it names log d128_log_ctx, IEEE 754-2019's name).
import glob, json, os, statistics, subprocess, sys, tempfile, time

intel, raw, resources = map(os.path.abspath, sys.argv[1:4])
runs = int(sys.argv[4]) if len(sys.argv) > 4 else 7
sessions = int(sys.argv[5]) if len(sys.argv) > 5 else 1
save = sys.argv[6] if len(sys.argv) > 6 else None
here = os.path.dirname(os.path.abspath(__file__))
cc = os.environ.get("CC", "cc")
work = tempfile.mkdtemp()
opt = ["-O3", "-march=native", "-fwrapv"]
bench = here + "/bench.c"
headers = "-I" + work + "/lib/include"

def sh(*args):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)

sh("cmake", "-S", os.path.dirname(here), "-B", work + "/lib", "-DCMAKE_BUILD_TYPE=Release",
   "-DCMAKE_C_COMPILER=" + cc, "-DCMAKE_C_FLAGS=-march=native")
sh("cmake", "--build", work + "/lib", "--target", "bid", "-j")
sh(cc, *opt, headers, bench, intel, "-lm", "-o", work + "/intel")
sh(cc, *opt, headers, bench, work + "/lib/libbid.a", "-lm", "-o", work + "/ours")
sh(cc, *opt, "-w", "-DRAW", "-DVERIFY_ENABLED=0", "-I" + raw + "/core/include",
   "-I" + raw + "/primitive/include", bench, *glob.glob(raw + "/core/src/*.c"),
   *glob.glob(raw + "/primitive/src/*.c"), "-lm", "-o", work + "/raw")

if sys.platform == "darwin":
    table = subprocess.run([sys.executable, here + "/size.py", intel, work + "/lib/libbid.a"],
                            check=True, capture_output=True, text=True).stdout
    print("\n## Size\n\n" + table, end="")

arms = ["intel", "ours", "raw"]
times = {}  # (group, name) -> arm -> one list of times for each session
for session in range(sessions):
    if session > 0:
        time.sleep(60)
    for run in range(runs):
        for arm in arms[run % 3:] + arms[:run % 3]: # each goes first in turn
            out = subprocess.run([work + "/" + arm, resources + "/swept"], check=True, capture_output=True, text=True)
            for line in out.stdout.splitlines():
                group, name, value = line.split("\t")
                lists = times.setdefault((group, name), {}).setdefault(arm, [[] for _ in range(sessions)])
                lists[session].append(float(value))
        print("session %d, run %d: %s" % (session + 1, run + 1, time.ctime()), file=sys.stderr, flush=True)

if save:
    with open(save, "w") as f:
        json.dump([[g, n, t] for (g, n), t in times.items()], f)

def middle(lists):
    return statistics.median(x for one in lists for x in one)

# How far the middle time moved from one session to another, for the library it moved most in.
def drift(case, names):
    worst = 0
    for arm in names:
        mids = [statistics.median(one) for one in case[arm]]
        worst = max(worst, (max(mids) - min(mids)) / middle(case[arm]))
    return "%.1f%%" % (100 * worst)

def ns(x):
    return "%.2f" % x if x < 100 else "{:,.0f}".format(x)

for wanted in dict.fromkeys(group for group, _ in times):
    print("\n## %s\n\n| | Intel | ours | ours / Intel | drift |\n|---|--:|--:|--:|--:|" % wanted)
    for (group, name), case in times.items():
        if group == wanted:
            i, o = middle(case["intel"]), middle(case["ours"])
            print("| %s | %s | %s | %.2f | %s |" % (name, ns(i), ns(o), o / i, drift(case, ["intel", "ours"])))
print("\n## decimal128-c alone\n\n| | decimal128-c | ours | ours / decimal128-c | drift |\n|---|--:|--:|--:|--:|")
for (group, name), case in times.items():
    if "raw" in case:
        r, o = middle(case["raw"]), middle(case["ours"])
        label = name + ", mixed" if group == "Mixed inputs" else name
        print("| %s | %s | %s | %.2f | %s |" % (label, ns(r), ns(o), o / r, drift(case, ["raw", "ours"])))
