# Speed

`run.py` builds and times Intel's library, this one, and the decimal128-c engine
alone, each in its own program, on the numbers in decimal128-resources `swept`.

"raw" calls decimal128-c directly, through its functions that report flags. For
ties-to-even they are slower than the kernels this library now uses, so "ours" can be
faster than "raw".

## Apple M3 Pro, macOS 26.6.2, Apple clang 21, 2026-12-02, without conversion

Add, subtract, multiply, divide, FMA, compares and integer conversions work on the
stored BID words (Phase 9).
Configuration `000`, all three with `-O3 -march=native`, no link-time optimization.
c-libbid d5bd252 plus the compares and integer conversions, decimal128-c e9803e7, resources a8e0e7d. "spread" is
as below.

```
Nanoseconds per call, median of 7 runs. raw is decimal128-c alone.
                 intel      ours       raw  ours/intel    spread
add_SQ_ss         8.11      3.35      1.39        0.41     15.2%
sub_SQ_ss         9.40      4.37      1.38        0.46     20.3%
add_NQ_ss         8.11      5.98      3.76        0.74      7.6%
sub_NQ_ss         9.38      6.24      4.25        0.67      8.1%
add_MQ_ss         8.35      5.75      5.05        0.69      7.9%
sub_MQ_ss         9.60      5.86     14.92        0.61     12.1%
add_OQ_ss        12.83     13.19     17.70        1.03      5.2%
sub_OQ_ss        16.07     13.48     26.14        0.84      5.1%
less              6.30      4.87      5.69        0.77      4.7%
add_FQ_ss         8.43      9.79     11.87        1.16      7.8%
sub_FQ_ss        10.17     10.83     17.77        1.06      7.4%
mul_CP           22.72      2.76      1.41        0.12      5.4%
mul_WP           33.10     13.99     27.45        0.42      5.1%
mul_XP           42.35     13.85     30.88        0.33      6.0%
div_CD           36.25     11.07     36.38        0.31      4.9%
div_WD           37.68     13.83     42.37        0.37     12.3%
div_XD           38.49     21.98     46.09        0.57      8.0%
div_ET           10.89      9.84      9.11        0.90      6.3%
div_PT           10.75      3.45      4.48        0.32      7.2%
fma_FN           81.79     25.24     44.98        0.31      5.3%
fma_FF           58.02     22.53     46.21        0.39      6.4%
add_money         8.81      1.96      1.68        0.22      8.4%
sub_money        10.13      3.10      2.04        0.31      7.4%
to_int64          6.10      5.05      7.38        0.83     11.6%
to_string        18.03     24.15         -        1.34      5.3%
from_string      32.59     58.03         -        1.78      5.2%
sqrt             70.68    162.17    158.52        2.29      2.2%
log             200.44   1970.46   1952.88        9.83      7.8%
exp             206.05   1799.32   1796.39        8.73      7.7%
```

## Apple M3 Pro, macOS 26.6.2, Apple clang 21, 2026-12-02, after the kernels

Configuration `000`, all three with `-O3 -march=native`, no link-time optimization.
c-libbid 845c0c8 plus the flag-reporting ties-to-even kernels, decimal128-c e9803e7, resources a8e0e7d. "spread" is the widest of
the three libraries' ranges over the seven runs, divided by the median.

```
Nanoseconds per call, median of 7 runs. raw is decimal128-c alone.
                 intel      ours       raw  ours/intel    spread
add_SQ_ss         8.32      9.78      1.38        1.18     21.8%
sub_SQ_ss         8.80     10.04      1.37        1.14     27.4%
add_NQ_ss         8.04     11.19      3.68        1.39      9.5%
sub_NQ_ss         9.37     11.22      4.25        1.20     16.5%
add_MQ_ss         8.21     10.58      5.00        1.29      6.9%
sub_MQ_ss         9.58     10.63     14.23        1.11      3.7%
add_OQ_ss        12.66     18.93     17.71        1.50      7.4%
sub_OQ_ss        16.00     19.25     26.03        1.20      6.9%
less              6.31     11.71      5.69        1.86      4.8%
add_FQ_ss         8.40     17.52     11.76        2.09      7.7%
sub_FQ_ss        10.17     17.95     17.37        1.76      7.6%
mul_CP           22.64      7.64      1.41        0.34      8.5%
mul_WP           32.87     17.96     27.38        0.55      7.0%
mul_XP           42.24     18.55     30.53        0.44      6.8%
div_CD           36.31     18.13     36.20        0.50     11.5%
div_WD           37.74     19.56     42.33        0.52      8.0%
div_XD           38.49     32.76     45.97        0.85      7.2%
div_ET           10.88     15.36      8.58        1.41      9.1%
div_PT           10.75     10.68      4.51        0.99      4.9%
fma_FN           81.45     31.62     43.98        0.39      7.2%
fma_FF           56.77     30.08     46.37        0.53      9.5%
add_money         8.80      8.73      1.66        0.99      9.0%
sub_money        10.09      8.44      1.92        0.84      8.9%
to_int64          5.93     10.06      7.24        1.70      8.1%
to_string        17.97     22.22         -        1.24      6.2%
from_string      32.70     57.18         -        1.75      6.4%
sqrt             70.69    162.73    158.62        2.30      1.3%
log             200.68   1966.19   1967.77        9.80      7.4%
exp             205.93   1810.91   1823.36        8.79      7.3%
```

## Apple M3 Pro, macOS 26.6.2, Apple clang 21, 2026-12-02, before the kernels (845c0c8)

Configuration `000`, all three with `-O3 -march=native`, no link-time optimization.
c-libbid 845c0c8, decimal128-c e9803e7, resources a8e0e7d. "spread" is the widest of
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
