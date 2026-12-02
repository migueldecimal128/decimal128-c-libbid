# SPDX-License-Identifier: MIT
# Builds and times Intel's library, this one, and the decimal128-c engine alone.
#   run.py <Intel's libbid.a> <decimal128-c> <decimal128-resources> [<runs>]
# Build Intel's library with the same flags as here:
#   make CC=cc CALL_BY_REF=0 GLOBAL_RND=0 GLOBAL_FLAGS=0 CFLAGS_OPT="-O3 -march=native"
# decimal128-c should be at the commit named in README.md.
import glob, os, statistics, subprocess, sys, tempfile

intel, engine, resources = map(os.path.abspath, sys.argv[1:4])
runs = int(sys.argv[4]) if len(sys.argv) > 4 else 7
here = os.path.dirname(os.path.abspath(__file__))
cc = os.environ.get("CC", "cc")
work = tempfile.mkdtemp()
opt = ["-O3", "-march=native", "-fwrapv"]

def sh(*args):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)

sh("cmake", "-S", os.path.dirname(here), "-B", work + "/lib", "-DCMAKE_BUILD_TYPE=Release",
   "-DCMAKE_C_COMPILER=" + cc, "-DCMAKE_C_FLAGS=-march=native")
sh("cmake", "--build", work + "/lib", "--target", "bid", "-j")
bench = here + "/bench.c"
sh(cc, *opt, bench, intel, "-lm", "-o", work + "/intel")
sh(cc, *opt, bench, work + "/lib/libbid.a", "-lm", "-o", work + "/ours")
sh(cc, *opt, "-w", "-DRAW", "-DVERIFY_ENABLED=0", "-I" + engine + "/core/include",
   "-I" + engine + "/primitive/include", bench, *glob.glob(engine + "/core/src/*.c"),
   *glob.glob(engine + "/primitive/src/*.c"), "-lm", "-o", work + "/raw")

times = {}
for _ in range(runs):
    for arm in ("intel", "ours", "raw"):
        out = subprocess.run([work + "/" + arm, resources + "/swept"], check=True, capture_output=True, text=True)
        for line in out.stdout.splitlines():
            name, value = line.split()
            times.setdefault(name, {}).setdefault(arm, []).append(float(value))

print("Nanoseconds per call, median of %d runs. raw is decimal128-c alone." % runs)
print("%-12s %9s %9s %9s %11s %9s" % ("", "intel", "ours", "raw", "ours/intel", "spread"))
for name, arms in times.items():
    mid = {arm: statistics.median(v) for arm, v in arms.items()}
    spread = max((max(v) - min(v)) / mid[arm] for arm, v in arms.items())
    raw = "%9.2f" % mid["raw"] if "raw" in mid else "%9s" % "-"
    print("%-12s %9.2f %9.2f %s %11.2f %8.1f%%" % (name, mid["intel"], mid["ours"], raw, mid["ours"] / mid["intel"], 100 * spread))
