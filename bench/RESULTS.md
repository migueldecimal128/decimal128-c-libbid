# Speed, before the engine change (Phase 9)

`run.py` builds and times Intel's library, this one, and the decimal128-c engine
alone, each in its own program, on the numbers in decimal128-resources `swept`.

"raw" calls decimal128-c directly, and the compiler can build its short paths into the
loop. So "ours" minus "raw" is the cost of converting between formats plus the cost of
the calls.

## Apple M3 Pro, macOS 26.6.2, Apple clang 21, 2026-12-02

Configuration `000`, all three with `-O3 -march=native`, no link-time optimization.
c-libbid adbcf95, decimal128-c e9803e7, resources a8e0e7d. "spread" is the widest of
the three libraries' ranges over the seven runs, divided by the median.

```
Nanoseconds per call, median of 7 runs. raw is decimal128-c alone.
                 intel      ours       raw  ours/intel    spread
add_SQ_ss         7.96     10.04      1.38        1.26      9.5%
sub_SQ_ss         9.13      9.19      1.36        1.01     15.6%
add_NQ_ss         8.08     11.06      3.71        1.37      5.8%
sub_NQ_ss         9.23     11.56      4.25        1.25      5.1%
add_MQ_ss         8.18     12.35      4.99        1.51      4.5%
sub_MQ_ss         9.43     20.64     14.44        2.19      7.2%
add_OQ_ss        12.54     27.02     17.71        2.15      6.0%
sub_OQ_ss        15.89     33.37     26.17        2.10      4.5%
less              6.32     11.74      5.69        1.86      5.1%
add_FQ_ss         8.61     20.72     11.78        2.41      7.8%
sub_FQ_ss        10.31     28.60     17.18        2.77      4.8%
mul_CP           22.76      9.37      1.44        0.41      4.2%
mul_WP           32.92     32.03     27.35        0.97      4.9%
mul_XP           42.50     36.58     30.60        0.86      5.2%
div_CD           36.25     43.64     36.21        1.20      3.0%
div_WD           37.74     50.49     42.54        1.34      6.2%
div_XD           38.47     56.60     46.36        1.47      6.0%
div_ET           10.87     14.56      8.98        1.34      6.8%
div_PT           10.73     10.84      4.47        1.01      6.3%
fma_FN           81.57     51.22     44.38        0.63      5.5%
fma_FF           56.64     54.44     46.26        0.96     10.9%
add_money         8.74     10.21      1.63        1.17      7.4%
sub_money        10.05      9.49      1.90        0.94      8.4%
to_int64          5.98     10.26      7.21        1.72      7.4%
to_string        18.33    112.65         -        6.15      7.5%
from_string      32.81     58.45         -        1.78      4.2%
sqrt             70.83    162.34    158.50        2.29      0.4%
log             200.44   2032.84   1962.65       10.14      5.6%
exp             205.93   1805.42   1819.82        8.77      6.1%
```

## x86-64

Not measured yet.
