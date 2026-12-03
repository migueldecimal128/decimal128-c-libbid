# Speed

All times are nanoseconds per call. Lower is better.

- **Intel:** Intel's libbid, IntelRDFPMathLib20U4.
- **ours:** this library.
- **ours / Intel:** 0.50 means we take half as long. 2.00 means we take twice as long.
- **drift:** how far the result moved from one session to another, for whichever library
  moved more. Where drift is large, do not trust small differences.

## Summary

**Measured at 88fa515.** Since then these have become faster, and are not measured again here:
`to_dpd128`, `pow` with whole powers from 3 to 1000, `bid64_to_bid128`, and the functions that
take decimal64 inputs. The sizes are from just before those changes, which add about 2 KB of tables.

There are 198 cases. We are faster in 148, slower in 31, and within 3% of Intel in 19.
In the middle case we take 0.70 of Intel's time.

Where we are more than 10% slower:

| | ours / Intel |
|---|--:|
| `sin`, `cos`, `tan` and their inverses | 52 to 74 |
| `sinh`, `cosh`, `tanh` and their inverses | 10 to 18 |
| `div`, other rounding modes | 1.6 to 1.7 |
| `pow`, power 3 | 1.45 |
| `to_dpd128` | 1.30 |
| `add`, other rounding modes | 1.1 to 1.3 |
| `to_int32_rnint` | 1.13 |
| `bid64_to_bid128` | 1.12 |
| `add`, opposite signs, one number too small to matter (FQ_os) | 1.12 |

Both kinds of trig function are slow on purpose: they aim for the correctly rounded
result (`LIBBID_QUIRKS.md`, D4).

### Size

This library supports decimal128 only. For other formats it generally only converts:

| format | here |
|---|---|
| decimal32, binary32, binary64 | conversions to and from decimal128 |
| decimal64 | conversions to and from decimal128, and libbid's `add`, `sub`, `mul`, `div`, `fma` and `sqrt` that take decimal64 inputs and give a decimal128 result |
| binary80, binary128 | nothing, not even conversions |

Intel's library also has full arithmetic and math for decimal32 and decimal64, and the
binary80 and binary128 conversions, so the whole `libbid.a` files cannot be compared.
The tables below count only the 240 functions that are in both. Intel's binary128
tables are still counted, because its decimal128 math functions use them.

How much each library adds to a program that uses these functions, with everything the
program does not need left out by the linker. Both are the builds timed here (`-O3`, arm64).
1 KB is 1,024 bytes. `size.py` makes these tables.

Code and tables together:

| functions | Intel | ours | ours / Intel |
|---|--:|--:|--:|
| all 240 functions in both | 2,127 KB | 336 KB | 0.16 |
| all but trig and hyperbolic | 1,246 KB | 313 KB | 0.25 |
| also without exp, log, pow, roots, erf and gamma | 360 KB | 119 KB | 0.33 |
| `add` `sub` `mul` `div` `from_string` `to_string` `quiet_less` `quiet_equal` | 113 KB | 39 KB | 0.35 |

Tables and other data only:

| functions | Intel | ours | ours / Intel |
|---|--:|--:|--:|
| all 240 functions in both | 1,850 KB | 46 KB | 0.02 |
| all but trig and hyperbolic | 984 KB | 43 KB | 0.04 |
| also without exp, log, pow, roots, erf and gamma | 143 KB | 31 KB | 0.21 |
| `add` `sub` `mul` `div` `from_string` `to_string` `quiet_less` `quiet_equal` | 52 KB | 12 KB | 0.22 |

Code only:

| functions | Intel | ours | ours / Intel |
|---|--:|--:|--:|
| all 240 functions in both | 278 KB | 290 KB | 1.05 |
| all but trig and hyperbolic | 262 KB | 270 KB | 1.03 |
| also without exp, log, pow, roots, erf and gamma | 217 KB | 89 KB | 0.41 |
| `add` `sub` `mul` `div` `from_string` `to_string` `quiet_less` `quiet_equal` | 61 KB | 27 KB | 0.45 |

The largest tables, with all 240 functions:

| Intel | ours |
|---|---|
| `bid_decimal128_moduli` (3 copies) 864.4 KB | `BINARY_P10` 16.8 KB |
| `bid_multipliers1_binary128` 310.4 KB | `WIDE_INV_PI` 2.6 KB |
| `bid_multipliers2_binary128` 310.4 KB | `RMP10_256_M` 2.4 KB |
| `bid_breakpoints_binary128` 155.2 KB | `DPD_VALUE` 2.0 KB |
| `bid_exponents_binary128` 38.8 KB | `POW10` 2.0 KB |
| `bid_multipliers1_binary64` 20.9 KB | `RECIP10_128_M` 2.0 KB |
| `bid_multipliers2_binary64` 20.9 KB | `FIXED_INV` (3 copies) 1.8 KB |
| `bid_breakpoints_binary64` 10.4 KB | `RMP10_192_M` 1.8 KB |


## How it was measured

- 2026-12-03, Apple M3 Pro, macOS 26.6.2, Apple clang 21, on wall power, otherwise idle.
- All of it comes from `run.py` in one go: 4 sessions of 25 runs, a minute apart. Each
  time is the median of the 100 runs.
- A run times each case fifteen times, at least 5 ms each, and keeps the fastest.
- The three libraries ran in turn, and took turns going first.
- Configuration `000`, `-O3 -march=native`, no link-time optimization, ties to even
  unless the table says otherwise.
- c-libbid 88fa515, decimal128-c e9803e7, decimal128-resources a8e0e7d.
- x86-64 has not been measured.

## What the names mean

The inputs come from decimal128-resources `swept`, and from random numbers that are the
same on every run. Math functions get 34-digit numbers unless the name says otherwise.

| | |
|---|---|
| SQ | add and subtract: both numbers have the same exponent |
| NQ, MQ | exponents 1 to 4 apart; more than 4 apart. The result is exact |
| OQ | the result has to be rounded |
| FQ | one number is too small to change the other's digits, except by rounding |
| _ss, _os | add and subtract: the two inputs have the **s**ame **s**ign, or **o**pposite **s**igns. So `add _ss` and `sub _os` add the digits, and `add _os` and `sub _ss` subtract them |
| CP, WP, XP | multiply: a product of up to 34 digits, 35 to 38, or more |
| CD, WD, XD | divide: by a number of 1 to 4 digits, 5 to 19, or 20 to 34 |
| ET, PT | divide: exact result; by a power of ten |
| FN, FF | FMA: the added number is near the product in size, or far above it |
| money | numbers like prices, with up to 19 digits |
| Mixed inputs | all of an operation's files, shuffled, so the CPU cannot learn the pattern |
| Chained | mixed inputs, where each call waits for the result of the one before |
| Other rounding modes | mixed inputs, except for `sqrt` (30 digits) and `quantize` (money) |

## Add and subtract

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add SQ_ss | 10.85 | 3.40 | 0.31 | 3.7% |
| sub SQ_ss | 10.07 | 4.69 | 0.47 | 3.2% |
| add SQ_os | 9.85 | 4.77 | 0.48 | 3.3% |
| sub SQ_os | 11.33 | 3.42 | 0.30 | 22.8% |
| add NQ_ss | 10.63 | 6.31 | 0.59 | 1.8% |
| sub NQ_ss | 13.07 | 6.44 | 0.49 | 4.1% |
| add NQ_os | 10.51 | 6.32 | 0.60 | 0.5% |
| sub NQ_os | 12.87 | 6.44 | 0.50 | 2.1% |
| add MQ_ss | 10.49 | 5.87 | 0.56 | 1.5% |
| sub MQ_ss | 12.76 | 5.99 | 0.47 | 2.5% |
| add MQ_os | 10.48 | 5.87 | 0.56 | 1.1% |
| sub MQ_os | 12.63 | 5.99 | 0.47 | 2.0% |
| add OQ_ss | 14.99 | 14.16 | 0.94 | 0.5% |
| sub OQ_ss | 17.22 | 14.43 | 0.84 | 0.4% |
| add OQ_os | 16.52 | 14.30 | 0.87 | 0.2% |
| sub OQ_os | 15.66 | 14.14 | 0.90 | 0.6% |
| add FQ_ss | 10.59 | 10.69 | 1.01 | 0.7% |
| sub FQ_ss | 10.10 | 10.97 | 1.09 | 0.2% |
| add FQ_os | 10.33 | 11.55 | 1.12 | 2.4% |
| sub FQ_os | 9.89 | 10.16 | 1.03 | 1.5% |
| add money | 12.84 | 2.06 | 0.16 | 1.8% |
| sub money | 11.82 | 2.84 | 0.24 | 2.2% |

## Multiply, divide and FMA

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| mul CP | 23.02 | 2.73 | 0.12 | 1.4% |
| mul WP | 33.29 | 13.99 | 0.42 | 1.5% |
| mul XP | 43.08 | 13.86 | 0.32 | 1.3% |
| div CD | 36.90 | 11.31 | 0.31 | 3.4% |
| div WD | 37.80 | 13.40 | 0.35 | 2.6% |
| div XD | 38.86 | 23.42 | 0.60 | 0.5% |
| div ET | 11.38 | 10.26 | 0.90 | 3.1% |
| div PT | 11.31 | 4.01 | 0.35 | 3.5% |
| fma FN | 85.21 | 27.12 | 0.32 | 2.9% |
| fma FF | 65.33 | 23.68 | 0.36 | 0.9% |

## Mixed inputs

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add | 25.79 | 12.53 | 0.49 | 1.7% |
| sub | 26.10 | 10.10 | 0.39 | 2.5% |
| quiet_less | 7.26 | 5.18 | 0.71 | 0.7% |
| mul | 38.50 | 10.32 | 0.27 | 2.3% |
| div | 28.56 | 19.05 | 0.67 | 1.7% |
| fma | 75.71 | 27.07 | 0.36 | 4.3% |

## Chained

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add | 22.37 | 12.54 | 0.56 | 1.8% |
| mul | 38.83 | 14.29 | 0.37 | 1.3% |
| div | 45.24 | 22.54 | 0.50 | 0.2% |
| fma | 76.61 | 27.60 | 0.36 | 1.6% |
| sqrt | 78.21 | 57.42 | 0.73 | 0.3% |

## Other rounding modes

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add, down | 26.04 | 29.91 | 1.15 | 7.0% |
| add, up | 24.02 | 29.97 | 1.25 | 14.0% |
| add, to zero | 26.24 | 29.95 | 1.14 | 7.0% |
| add, ties away | 23.62 | 29.97 | 1.27 | 10.4% |
| mul, down | 43.92 | 19.18 | 0.44 | 1.0% |
| mul, up | 43.79 | 19.18 | 0.44 | 1.1% |
| mul, to zero | 40.10 | 19.18 | 0.48 | 1.5% |
| mul, ties away | 40.18 | 19.19 | 0.48 | 0.9% |
| div, down | 29.95 | 48.90 | 1.63 | 1.6% |
| div, up | 29.17 | 48.93 | 1.68 | 3.9% |
| div, to zero | 28.67 | 48.94 | 1.71 | 1.4% |
| div, ties away | 30.36 | 48.93 | 1.61 | 1.4% |
| fma, down | 83.04 | 58.45 | 0.70 | 1.4% |
| fma, up | 82.95 | 58.48 | 0.70 | 1.4% |
| fma, to zero | 83.24 | 58.43 | 0.70 | 1.5% |
| fma, ties away | 83.45 | 58.46 | 0.70 | 1.4% |
| sqrt, down | 74.32 | 41.00 | 0.55 | 0.6% |
| sqrt, up | 74.07 | 40.87 | 0.55 | 0.4% |
| sqrt, to zero | 73.93 | 40.86 | 0.55 | 0.3% |
| sqrt, ties away | 72.33 | 40.85 | 0.56 | 0.4% |
| quantize, down | 5.16 | 4.54 | 0.88 | 0.7% |
| quantize, up | 5.75 | 4.26 | 0.74 | 0.7% |
| quantize, to zero | 5.50 | 4.16 | 0.76 | 1.8% |
| quantize, ties away | 6.00 | 4.19 | 0.70 | 0.3% |

## Integers

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| to_int64_rnint | 5.72 | 4.50 | 0.79 | 18.1% |
| to_int32_rnint | 4.75 | 5.36 | 1.13 | 1.3% |
| to_int32_xint | 5.08 | 4.82 | 0.95 | 0.4% |
| to_int64_int | 5.20 | 4.86 | 0.93 | 1.1% |
| to_int64_xfloor | 6.03 | 4.89 | 0.81 | 2.5% |
| to_uint32_int | 4.92 | 4.72 | 0.96 | 0.6% |
| to_uint64_int | 5.33 | 4.50 | 0.85 | 0.6% |
| llrint | 6.40 | 5.23 | 0.82 | 1.0% |
| llround | 7.59 | 4.91 | 0.65 | 7.2% |
| from_int32 | 0.74 | 0.74 | 1.00 | 0.0% |
| from_int64 | 0.74 | 0.74 | 1.00 | 0.0% |
| from_uint64 | 0.74 | 0.74 | 1.00 | 0.0% |
| round_integral_exact | 6.85 | 4.78 | 0.70 | 2.8% |
| round_integral_nearest_even | 5.21 | 4.15 | 0.80 | 0.8% |
| round_integral_nearest_away | 5.66 | 5.23 | 0.93 | 1.8% |
| round_integral_negative | 4.92 | 4.55 | 0.92 | 2.1% |
| round_integral_zero | 4.62 | 3.77 | 0.82 | 4.9% |
| nearbyint | 6.59 | 4.09 | 0.62 | 3.5% |

## Roots

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| sqrt, 30 digits | 73.41 | 40.72 | 0.55 | 1.7% |
| sqrt, numbers like 123.45 | 75.93 | 44.82 | 0.59 | 0.1% |
| cbrt, numbers like 123.45 | 119 | 57.53 | 0.48 | 0.0% |
| cbrt, 0.01 to 1000 | 121 | 57.81 | 0.48 | 0.1% |
| hypot, 0.01 to 1000 | 110 | 74.37 | 0.67 | 1.5% |

## exp, log and pow

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| log, 30 digits, wide range | 202 | 101 | 0.50 | 0.7% |
| exp, numbers like 12.3456789 | 208 | 91.93 | 0.44 | 1.9% |
| exp, -20 to 20 | 213 | 92.59 | 0.43 | 1.4% |
| exp, -0.01 to 0.01 | 153 | 93.21 | 0.61 | 1.1% |
| exp2, -60 to 60 | 212 | 108 | 0.51 | 1.4% |
| exp10, -10 to 10 | 191 | 100 | 0.53 | 0.2% |
| expm1, -2 to 2 | 199 | 122 | 0.61 | 1.2% |
| expm1, -0.01 to 0.01 | 128 | 117 | 0.91 | 1.5% |
| log, 0.01 to 1000 | 196 | 100 | 0.51 | 1.1% |
| log, 1 to 1.01 | 260 | 100.00 | 0.38 | 1.1% |
| log2, 0.01 to 1000 | 193 | 108 | 0.56 | 1.4% |
| log10, 0.01 to 1000 | 213 | 107 | 0.50 | 1.2% |
| log1p, -0.5 to 2 | 189 | 107 | 0.57 | 0.1% |
| log1p, -0.01 to 0.01 | 153 | 108 | 0.71 | 0.1% |
| exp, numbers like 12.34 | 207 | 90.58 | 0.44 | 1.7% |
| exp10, numbers like 12.34 | 172 | 98.30 | 0.57 | 0.1% |
| log, numbers like 123.45 | 194 | 99.31 | 0.51 | 1.2% |
| log10, numbers like 123.45 | 211 | 106 | 0.50 | 1.0% |
| pow, power not whole | 619 | 186 | 0.30 | 1.8% |
| pow, power 2 | 78.60 | 12.09 | 0.15 | 3.0% |
| pow, power 3 | 121 | 175 | 1.45 | 1.0% |
| pow, power 10 | 221 | 175 | 0.79 | 0.3% |
| pow, power 100 | 438 | 176 | 0.40 | 0.4% |
| pow, power 365 | 695 | 175 | 0.25 | 1.2% |
| pow, power 10950 | 1,009 | 175 | 0.17 | 0.4% |
| pow, numbers like 1.0525, power 30 | 233 | 174 | 0.75 | 0.6% |

## Comparisons and simple functions

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| quiet_equal | 4.03 | 2.12 | 0.53 | 0.0% |
| quiet_less | 6.32 | 5.57 | 0.88 | 0.4% |
| quiet_greater_equal | 7.35 | 5.42 | 0.74 | 1.4% |
| quiet_unordered | 0.80 | 0.80 | 1.00 | 0.0% |
| signaling_less | 6.32 | 5.36 | 0.85 | 2.6% |
| totalOrder | 7.30 | 7.59 | 1.04 | 1.4% |
| sameQuantum | 1.10 | 1.06 | 0.97 | 0.1% |
| isNaN | 0.74 | 0.74 | 1.00 | 0.0% |
| isZero | 1.06 | 1.06 | 1.00 | 0.0% |
| isNormal | 2.42 | 1.23 | 0.51 | 2.0% |
| class | 1.73 | 1.55 | 0.89 | 1.9% |
| minnum | 9.18 | 5.05 | 0.55 | 2.3% |
| maxnum | 8.43 | 4.98 | 0.59 | 0.9% |
| maxnum_mag | 7.99 | 4.47 | 0.56 | 1.4% |
| negate | 0.74 | 0.74 | 1.00 | 0.0% |
| abs | 0.74 | 0.74 | 1.00 | 0.0% |
| copySign | 0.77 | 0.78 | 1.01 | 1.6% |

## Exponents and remainders

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| quantize, money | 6.39 | 4.76 | 0.75 | 1.0% |
| rem, money | 10.17 | 5.68 | 0.56 | 0.4% |
| fmod, money | 9.53 | 4.55 | 0.48 | 0.1% |
| fdim, money | 10.03 | 5.91 | 0.59 | 0.5% |
| modf | 17.63 | 9.05 | 0.51 | 0.5% |
| frexp | 5.29 | 2.38 | 0.45 | 0.5% |
| scalbn | 1.32 | 1.06 | 0.80 | 0.0% |
| ldexp | 1.32 | 1.06 | 0.80 | 0.0% |
| ilogb | 2.04 | 1.85 | 0.91 | 0.1% |
| logb | 3.09 | 2.65 | 0.86 | 0.0% |
| quantexp | 1.05 | 1.04 | 0.99 | 2.1% |
| quantum | 1.06 | 1.06 | 1.00 | 0.0% |
| nextup | 6.18 | 3.83 | 0.62 | 1.6% |
| nextafter | 30.89 | 11.60 | 0.38 | 6.5% |
| quantize, 30 digits | 6.23 | 4.85 | 0.78 | 1.0% |
| rem, 30 digits | 14.03 | 11.41 | 0.81 | 1.3% |
| fmod, 30 digits | 13.23 | 10.16 | 0.77 | 1.4% |

## Text and other formats

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| to_string, money | 7.45 | 7.58 | 1.02 | 0.4% |
| from_string, money | 17.97 | 17.98 | 1.00 | 6.0% |
| strtod128, money | 49.99 | 48.57 | 0.97 | 1.4% |
| to_string, 30 digits | 19.41 | 13.43 | 0.69 | 0.1% |
| from_string, 30 digits | 33.50 | 34.48 | 1.03 | 6.8% |
| strtod128, 30 digits | 69.71 | 69.90 | 1.00 | 3.3% |
| to_dpd128 | 40.44 | 52.57 | 1.30 | 1.8% |
| dpd_to_bid128 | 4.55 | 3.74 | 0.82 | 1.0% |
| to_bid64 | 4.24 | 2.47 | 0.58 | 0.4% |
| bid64_to_bid128 | 1.32 | 1.48 | 1.12 | 0.1% |
| bid128dd_add | 14.69 | 4.98 | 0.34 | 1.0% |
| bid128dd_mul | 22.86 | 3.00 | 0.13 | 0.7% |
| to_binary64, money | 12.58 | 10.62 | 0.84 | 0.6% |
| to_binary32, money | 13.25 | 10.45 | 0.79 | 0.8% |
| to_binary64, 34 digits | 14.67 | 9.58 | 0.65 | 1.5% |
| to_binary32, 34 digits | 12.95 | 9.66 | 0.75 | 1.7% |
| binary64_to_bid128 | 14.76 | 7.10 | 0.48 | 0.6% |
| binary32_to_bid128 | 2.82 | 2.72 | 0.96 | 0.0% |

## Trigonometry

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| sin, -3 to 3 | 143 | 7,554 | 52.70 | 0.1% |
| cos, -3 to 3 | 144 | 7,557 | 52.53 | 0.1% |
| tan, -3 to 3 | 201 | 14,961 | 74.29 | 0.1% |
| sin, 100 to 1000 | 142 | 7,498 | 52.65 | 0.1% |
| sin, 1e20 to 1e21 | 142 | 7,350 | 51.61 | 0.1% |
| asin, -1 to 1 | 272 | 16,062 | 59.03 | 0.1% |
| acos, -1 to 1 | 279 | 16,092 | 57.62 | 0.2% |
| atan, -10 to 10 | 237 | 15,549 | 65.70 | 0.1% |
| atan2, -10 to 10 | 298 | 15,742 | 52.87 | 0.1% |
| sinh, -5 to 5 | 359 | 3,440 | 9.57 | 2.0% |
| cosh, -5 to 5 | 358 | 3,440 | 9.62 | 2.1% |
| tanh, -5 to 5 | 219 | 3,679 | 16.80 | 1.6% |
| asinh, -100 to 100 | 235 | 4,209 | 17.94 | 1.5% |
| acosh, 1 to 100 | 242 | 4,210 | 17.39 | 1.4% |
| atanh, -0.99 to 0.99 | 299 | 4,164 | 13.94 | 1.3% |

## erf and gamma

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| erf, 0 to 1 | 185 | 188 | 1.02 | 0.1% |
| erf, 1 to 3 | 639 | 666 | 1.04 | 0.4% |
| erf, 3 to 8 | 620 | 585 | 0.94 | 1.0% |
| erfc, 0 to 1 | 374 | 186 | 0.50 | 1.9% |
| erfc, 1 to 3 | 846 | 656 | 0.78 | 1.2% |
| erfc, 3 to 8 | 831 | 653 | 0.79 | 1.5% |
| erfc, 8 to 100 | 560 | 514 | 0.92 | 1.1% |
| tgamma, 1 to 3 | 870 | 224 | 0.26 | 1.7% |
| tgamma, 3 to 40 | 1,025 | 335 | 0.33 | 1.6% |
| tgamma, 40 to 2000 | 946 | 423 | 0.45 | 1.3% |
| tgamma, -20 to 0 | 1,486 | 281 | 0.19 | 2.0% |
| lgamma, 1 to 3 | 681 | 313 | 0.46 | 3.3% |
| lgamma, 3 to 40 | 805 | 352 | 0.44 | 1.2% |
| lgamma, 40 to 20000 | 683 | 348 | 0.51 | 0.3% |
| lgamma, -20 to 0 | 1,236 | 363 | 0.29 | 1.4% |

## decimal128-c alone

decimal128-c is the library that `engine/` came from, called directly. It stores numbers in
its own format, so it is quicker on easy inputs. Its functions here are the ones that
report flags.

| | decimal128-c | ours | ours / decimal128-c | drift |
|---|--:|--:|--:|--:|
| add SQ_ss | 1.47 | 3.40 | 2.31 | 3.7% |
| sub SQ_ss | 1.60 | 4.69 | 2.93 | 2.3% |
| add SQ_os | 2.14 | 4.77 | 2.22 | 3.3% |
| sub SQ_os | 1.59 | 3.42 | 2.15 | 3.0% |
| add NQ_ss | 3.89 | 6.31 | 1.62 | 0.7% |
| sub NQ_ss | 4.28 | 6.44 | 1.51 | 0.9% |
| add NQ_os | 4.31 | 6.32 | 1.47 | 0.5% |
| sub NQ_os | 3.81 | 6.44 | 1.69 | 0.5% |
| add MQ_ss | 5.12 | 5.87 | 1.14 | 0.3% |
| sub MQ_ss | 14.48 | 5.99 | 0.41 | 0.9% |
| add MQ_os | 14.88 | 5.87 | 0.39 | 2.3% |
| sub MQ_os | 5.10 | 5.99 | 1.18 | 0.3% |
| add OQ_ss | 18.11 | 14.16 | 0.78 | 0.5% |
| sub OQ_ss | 26.29 | 14.43 | 0.55 | 0.1% |
| add OQ_os | 26.80 | 14.30 | 0.53 | 0.1% |
| sub OQ_os | 18.12 | 14.14 | 0.78 | 0.2% |
| add FQ_ss | 11.89 | 10.69 | 0.90 | 0.2% |
| sub FQ_ss | 16.57 | 10.97 | 0.66 | 0.5% |
| add FQ_os | 15.89 | 11.55 | 0.73 | 1.2% |
| sub FQ_os | 11.71 | 10.16 | 0.87 | 1.5% |
| add money | 1.63 | 2.06 | 1.26 | 1.8% |
| sub money | 2.04 | 2.84 | 1.39 | 0.4% |
| mul CP | 1.45 | 2.73 | 1.89 | 0.7% |
| mul WP | 27.69 | 13.99 | 0.51 | 0.1% |
| mul XP | 31.31 | 13.86 | 0.44 | 0.9% |
| div CD | 36.87 | 11.31 | 0.31 | 3.4% |
| div WD | 44.06 | 13.40 | 0.30 | 2.6% |
| div XD | 47.21 | 23.42 | 0.50 | 3.1% |
| div ET | 8.91 | 10.26 | 1.15 | 3.1% |
| div PT | 4.52 | 4.01 | 0.89 | 0.8% |
| fma FN | 44.93 | 27.12 | 0.60 | 0.2% |
| fma FF | 45.88 | 23.68 | 0.52 | 0.1% |
| add, mixed | 16.30 | 12.53 | 0.77 | 1.7% |
| sub, mixed | 15.61 | 10.10 | 0.65 | 2.5% |
| quiet_less, mixed | 6.04 | 5.18 | 0.86 | 2.7% |
| mul, mixed | 19.83 | 10.32 | 0.52 | 2.3% |
| div, mixed | 34.36 | 19.05 | 0.55 | 1.7% |
| fma, mixed | 49.73 | 27.07 | 0.54 | 4.3% |
| to_int64_rnint | 7.74 | 4.50 | 0.58 | 18.1% |
| sqrt, 30 digits | 158 | 40.72 | 0.26 | 1.7% |
| log, 30 digits, wide range | 2,053 | 101 | 0.05 | 1.2% |
| exp, numbers like 12.3456789 | 1,896 | 91.93 | 0.05 | 0.1% |
