# Speed, before the engine change (Phase 9)

`run.py` builds and times Intel's library, this one, and the decimal128-c engine
alone, each in its own program, on the numbers in decimal128-resources `swept`.

"raw" calls decimal128-c directly, and the compiler can build its short paths into the
loop. So "ours" minus "raw" is the cost of converting between formats plus the cost of
the calls.

## Apple M3 Pro, macOS 26.6.2, Apple clang 21, 2026-12-02

Configuration `000`, all three with `-O3 -march=native`, no link-time optimization.
c-libbid b3b95a2 plus the faster `to_string`
(112.65 ns before it), decimal128-c e9803e7, resources a8e0e7d. "spread" is the widest of
the three libraries' ranges over the seven runs, divided by the median.

```
Nanoseconds per call, median of 7 runs. raw is decimal128-c alone.
                 intel      ours       raw  ours/intel    spread
add_SQ_ss         7.89      9.20      1.38        1.17     16.1%
sub_SQ_ss         8.89      9.27      1.36        1.04     18.9%
add_NQ_ss         7.95     10.75      3.71        1.35      9.6%
sub_NQ_ss         9.30     11.75      4.24        1.26     15.7%
add_MQ_ss         8.10     11.95      5.00        1.48      4.5%
sub_MQ_ss         9.46     20.51     14.38        2.17      7.4%
add_OQ_ss        12.63     27.02     17.69        2.14      3.9%
sub_OQ_ss        15.89     33.39     25.97        2.10      3.5%
less              6.30     11.80      5.70        1.87      2.6%
add_FQ_ss         8.44     20.03     11.73        2.37      5.6%
sub_FQ_ss        10.16     28.75     17.00        2.83      6.2%
mul_CP           22.68      9.37      1.40        0.41      5.0%
mul_WP           32.81     31.62     27.41        0.96      3.4%
mul_XP           42.11     36.83     30.60        0.87      3.9%
div_CD           36.25     43.65     36.25        1.20      2.1%
div_WD           37.67     49.15     42.33        1.30      4.6%
div_XD           38.48     54.74     45.92        1.42      5.1%
div_ET           10.86     14.56      8.64        1.34      7.5%
div_PT           10.71     10.84      4.47        1.01      4.5%
fma_FN           81.46     51.61     44.32        0.63      4.8%
fma_FF           55.88     54.39     46.18        0.97      3.3%
add_money         8.61      9.37      1.60        1.09      7.5%
sub_money        10.08      9.46      1.91        0.94      7.3%
to_int64          5.97     10.07      7.21        1.69      4.7%
to_string        17.92     24.06         -        1.34      4.2%
from_string      32.67     57.35         -        1.76      2.7%
sqrt             70.67    162.50    158.63        2.30      0.4%
log             200.56   1977.29   1951.78        9.86      4.9%
exp             205.81   1811.65   1795.41        8.80      5.6%
```

## x86-64

Not measured yet.
