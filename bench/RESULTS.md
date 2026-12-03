# Speed

All times are nanoseconds per call. Lower is better.

- **Intel:** Intel's libbid, IntelRDFPMathLib20U4.
- **ours:** this library.
- **ours / Intel:** 0.50 means we take half as long. 2.00 means we take twice as long.
- **drift:** how far the result moved from one session to another, for whichever library
  moved more. Where drift is large, do not trust small differences.

## Summary

There are 198 cases. We are faster in 155, slower in 24, and within 3% of Intel in 19.
In the middle case we take 0.65 of Intel's time.

Where we are more than 10% slower:

| | ours / Intel |
|---|--:|
| `sin`, `cos`, `tan` and their inverses | 52 to 74 |
| `sinh`, `cosh`, `tanh` and their inverses | 9.6 to 18 |
| `add`, other rounding modes | 1.2 to 1.3 |
| `to_int32_rnint` | 1.20 |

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
| all 240 functions in both | 2,127 KB | 343 KB | 0.16 |
| all but trig and hyperbolic | 1,246 KB | 320 KB | 0.26 |
| also without exp, log, pow, roots, erf and gamma | 360 KB | 125 KB | 0.35 |
| `add` `sub` `mul` `div` `from_string` `to_string` `quiet_less` `quiet_equal` | 113 KB | 43 KB | 0.38 |

Tables and other data only:

| functions | Intel | ours | ours / Intel |
|---|--:|--:|--:|
| all 240 functions in both | 1,850 KB | 48 KB | 0.03 |
| all but trig and hyperbolic | 984 KB | 45 KB | 0.05 |
| also without exp, log, pow, roots, erf and gamma | 143 KB | 32 KB | 0.23 |
| `add` `sub` `mul` `div` `from_string` `to_string` `quiet_less` `quiet_equal` | 52 KB | 12 KB | 0.22 |

Code only:

| functions | Intel | ours | ours / Intel |
|---|--:|--:|--:|
| all 240 functions in both | 278 KB | 295 KB | 1.06 |
| all but trig and hyperbolic | 262 KB | 275 KB | 1.05 |
| also without exp, log, pow, roots, erf and gamma | 217 KB | 93 KB | 0.43 |
| `add` `sub` `mul` `div` `from_string` `to_string` `quiet_less` `quiet_equal` | 61 KB | 31 KB | 0.51 |

The largest tables, with all 240 functions:

| Intel | ours |
|---|---|
| `bid_decimal128_moduli` (3 copies) 864.4 KB | `BINARY_P10` 16.8 KB |
| `bid_multipliers1_binary128` 310.4 KB | `WIDE_INV_PI` 2.6 KB |
| `bid_multipliers2_binary128` 310.4 KB | `RMP10_256_M` 2.4 KB |
| `bid_breakpoints_binary128` 155.2 KB | `DPD_VALUE` 2.0 KB |
| `bid_exponents_binary128` 38.8 KB | `POW10` 2.0 KB |
| `bid_multipliers1_binary64` 20.9 KB | `RECIP10_128_M` 2.0 KB |
| `bid_multipliers2_binary64` 20.9 KB | `DPD_GROUP` 2.0 KB |
| `bid_breakpoints_binary64` 10.4 KB | `FIXED_INV` (3 copies) 1.8 KB |

## How it was measured

- 2026-12-03, Apple M3 Pro, macOS 26.6.2, Apple clang 21, on wall power. Checked once
  a minute, the Mac was idle apart from a few short bursts of macOS background work.
- All of it comes from `run.py` in one go: 4 sessions of 25 runs, a minute apart. Each
  time is the median of the 100 runs.
- A run times each case fifteen times, at least 5 ms each, and keeps the fastest.
- The three libraries ran in turn, and took turns going first.
- Configuration `000`, `-O3 -march=native`, no link-time optimization, ties to even
  unless the table says otherwise.
- c-libbid de645be, decimal128-c e9803e7, decimal128-resources a8e0e7d.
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
| add SQ_ss | 10.87 | 3.42 | 0.31 | 5.2% |
| sub SQ_ss | 10.17 | 4.66 | 0.46 | 3.0% |
| add SQ_os | 9.94 | 4.73 | 0.48 | 2.5% |
| sub SQ_os | 10.17 | 3.69 | 0.36 | 7.1% |
| add NQ_ss | 10.61 | 6.35 | 0.60 | 1.8% |
| sub NQ_ss | 13.15 | 6.45 | 0.49 | 3.0% |
| add NQ_os | 10.49 | 6.36 | 0.61 | 1.5% |
| sub NQ_os | 12.97 | 6.45 | 0.50 | 3.4% |
| add MQ_ss | 10.53 | 5.89 | 0.56 | 1.4% |
| sub MQ_ss | 12.94 | 6.01 | 0.46 | 3.1% |
| add MQ_os | 10.52 | 5.90 | 0.56 | 1.1% |
| sub MQ_os | 12.87 | 6.00 | 0.47 | 4.1% |
| add OQ_ss | 14.96 | 14.28 | 0.95 | 0.2% |
| sub OQ_ss | 17.25 | 14.55 | 0.84 | 0.4% |
| add OQ_os | 16.50 | 14.68 | 0.89 | 0.3% |
| sub OQ_os | 15.66 | 14.29 | 0.91 | 0.6% |
| add FQ_ss | 10.59 | 9.43 | 0.89 | 0.3% |
| sub FQ_ss | 10.09 | 10.48 | 1.04 | 0.4% |
| add FQ_os | 10.40 | 10.29 | 0.99 | 4.0% |
| sub FQ_os | 9.93 | 9.46 | 0.95 | 0.9% |
| add money | 12.87 | 2.06 | 0.16 | 1.8% |
| sub money | 11.94 | 2.84 | 0.24 | 6.1% |

## Multiply, divide and FMA

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| mul CP | 23.34 | 2.79 | 0.12 | 2.8% |
| mul WP | 33.71 | 14.26 | 0.42 | 2.8% |
| mul XP | 43.26 | 14.21 | 0.33 | 2.9% |
| div CD | 36.91 | 11.43 | 0.31 | 4.6% |
| div WD | 37.83 | 13.24 | 0.35 | 1.3% |
| div XD | 38.86 | 23.64 | 0.61 | 2.2% |
| div ET | 11.61 | 10.55 | 0.91 | 2.9% |
| div PT | 11.43 | 3.71 | 0.32 | 2.7% |
| fma FN | 86.91 | 27.15 | 0.31 | 3.8% |
| fma FF | 65.40 | 23.68 | 0.36 | 0.3% |

## Mixed inputs

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add | 25.83 | 12.74 | 0.49 | 3.1% |
| sub | 26.14 | 10.79 | 0.41 | 3.7% |
| quiet_less | 7.26 | 5.47 | 0.75 | 1.9% |
| mul | 39.11 | 10.74 | 0.27 | 5.2% |
| div | 29.39 | 18.85 | 0.64 | 6.9% |
| fma | 76.26 | 27.39 | 0.36 | 3.2% |

## Chained

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add | 22.58 | 12.76 | 0.57 | 2.8% |
| mul | 39.41 | 14.38 | 0.36 | 3.1% |
| div | 45.23 | 22.00 | 0.49 | 0.9% |
| fma | 76.59 | 28.09 | 0.37 | 3.4% |
| sqrt | 78.26 | 57.45 | 0.73 | 0.3% |

## Other rounding modes

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| add, down | 26.10 | 30.47 | 1.17 | 7.2% |
| add, up | 24.80 | 30.51 | 1.23 | 8.5% |
| add, to zero | 26.28 | 30.52 | 1.16 | 7.4% |
| add, ties away | 24.30 | 30.52 | 1.26 | 4.7% |
| mul, down | 44.53 | 18.99 | 0.43 | 3.0% |
| mul, up | 44.45 | 19.00 | 0.43 | 3.1% |
| mul, to zero | 40.77 | 18.99 | 0.47 | 3.4% |
| mul, ties away | 41.03 | 18.99 | 0.46 | 3.1% |
| div, down | 30.24 | 16.49 | 0.55 | 3.1% |
| div, up | 30.45 | 16.28 | 0.53 | 6.1% |
| div, to zero | 29.19 | 16.28 | 0.56 | 3.0% |
| div, ties away | 30.35 | 16.28 | 0.54 | 2.6% |
| fma, down | 83.04 | 59.47 | 0.72 | 2.8% |
| fma, up | 82.95 | 59.46 | 0.72 | 2.5% |
| fma, to zero | 83.27 | 59.48 | 0.71 | 2.7% |
| fma, ties away | 83.44 | 59.50 | 0.71 | 2.6% |
| sqrt, down | 74.34 | 40.79 | 0.55 | 1.8% |
| sqrt, up | 74.21 | 40.72 | 0.55 | 1.7% |
| sqrt, to zero | 74.00 | 40.71 | 0.55 | 1.8% |
| sqrt, ties away | 72.51 | 40.73 | 0.56 | 1.7% |
| quantize, down | 5.16 | 4.68 | 0.91 | 11.9% |
| quantize, up | 5.75 | 5.00 | 0.87 | 3.9% |
| quantize, to zero | 5.44 | 4.51 | 0.83 | 2.6% |
| quantize, ties away | 5.98 | 4.61 | 0.77 | 6.4% |

## Integers

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| to_int64_rnint | 5.75 | 5.02 | 0.87 | 1.4% |
| to_int32_rnint | 4.77 | 5.72 | 1.20 | 1.8% |
| to_int32_xint | 5.08 | 4.79 | 0.94 | 0.3% |
| to_int64_int | 5.26 | 5.05 | 0.96 | 6.3% |
| to_int64_xfloor | 6.00 | 4.89 | 0.82 | 4.6% |
| to_uint32_int | 4.92 | 4.75 | 0.97 | 0.1% |
| to_uint64_int | 5.29 | 4.51 | 0.85 | 2.1% |
| llrint | 6.42 | 5.69 | 0.89 | 1.5% |
| llround | 7.29 | 4.96 | 0.68 | 2.8% |
| from_int32 | 0.74 | 0.74 | 1.00 | 1.1% |
| from_int64 | 0.74 | 0.74 | 1.00 | 0.3% |
| from_uint64 | 0.74 | 0.74 | 1.00 | 0.0% |
| round_integral_exact | 6.96 | 4.03 | 0.58 | 3.0% |
| round_integral_nearest_even | 5.21 | 5.70 | 1.09 | 2.4% |
| round_integral_nearest_away | 5.67 | 4.52 | 0.80 | 2.4% |
| round_integral_negative | 4.93 | 5.07 | 1.03 | 3.4% |
| round_integral_zero | 4.62 | 4.44 | 0.96 | 3.9% |
| nearbyint | 6.69 | 4.52 | 0.68 | 3.6% |

## Roots

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| sqrt, 30 digits | 73.43 | 41.03 | 0.56 | 2.0% |
| sqrt, numbers like 123.45 | 75.94 | 44.83 | 0.59 | 0.1% |
| cbrt, numbers like 123.45 | 119 | 57.53 | 0.48 | 0.1% |
| cbrt, 0.01 to 1000 | 121 | 57.78 | 0.48 | 0.0% |
| hypot, 0.01 to 1000 | 112 | 73.83 | 0.66 | 3.2% |

## exp, log and pow

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| log, 30 digits, wide range | 206 | 103 | 0.50 | 3.5% |
| exp, numbers like 12.3456789 | 211 | 91.86 | 0.43 | 3.1% |
| exp, -20 to 20 | 218 | 92.42 | 0.42 | 3.7% |
| exp, -0.01 to 0.01 | 158 | 93.22 | 0.59 | 5.5% |
| exp2, -60 to 60 | 214 | 108 | 0.51 | 2.4% |
| exp10, -10 to 10 | 191 | 101 | 0.53 | 1.3% |
| expm1, -2 to 2 | 203 | 122 | 0.60 | 2.7% |
| expm1, -0.01 to 0.01 | 130 | 117 | 0.90 | 2.7% |
| log, 0.01 to 1000 | 198 | 101 | 0.51 | 3.1% |
| log, 1 to 1.01 | 263 | 102 | 0.39 | 3.4% |
| log2, 0.01 to 1000 | 196 | 109 | 0.56 | 2.6% |
| log10, 0.01 to 1000 | 216 | 108 | 0.50 | 2.9% |
| log1p, -0.5 to 2 | 189 | 109 | 0.57 | 2.2% |
| log1p, -0.01 to 0.01 | 153 | 110 | 0.72 | 2.1% |
| exp, numbers like 12.34 | 210 | 90.62 | 0.43 | 2.9% |
| exp10, numbers like 12.34 | 173 | 98.12 | 0.57 | 1.5% |
| log, numbers like 123.45 | 197 | 100 | 0.51 | 3.0% |
| log10, numbers like 123.45 | 215 | 107 | 0.50 | 2.9% |
| pow, power not whole | 620 | 187 | 0.30 | 1.3% |
| pow, power 2 | 78.83 | 12.37 | 0.16 | 0.9% |
| pow, power 3 | 121 | 18.28 | 0.15 | 0.7% |
| pow, power 10 | 221 | 26.15 | 0.12 | 1.0% |
| pow, power 100 | 438 | 43.91 | 0.10 | 1.1% |
| pow, power 365 | 698 | 63.00 | 0.09 | 4.9% |
| pow, power 10950 | 1,010 | 175 | 0.17 | 0.8% |
| pow, numbers like 1.0525, power 30 | 233 | 39.47 | 0.17 | 1.9% |

## Comparisons and simple functions

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| quiet_equal | 4.03 | 2.12 | 0.53 | 0.0% |
| quiet_less | 6.34 | 5.44 | 0.86 | 1.1% |
| quiet_greater_equal | 7.36 | 5.35 | 0.73 | 1.8% |
| quiet_unordered | 0.80 | 0.80 | 1.00 | 0.0% |
| signaling_less | 6.33 | 5.47 | 0.86 | 1.6% |
| totalOrder | 7.24 | 7.59 | 1.05 | 2.1% |
| sameQuantum | 1.10 | 1.06 | 0.97 | 0.0% |
| isNaN | 0.74 | 0.74 | 1.00 | 1.2% |
| isZero | 1.06 | 1.06 | 1.00 | 0.0% |
| isNormal | 2.43 | 1.23 | 0.51 | 3.2% |
| class | 1.73 | 1.73 | 1.00 | 1.0% |
| minnum | 9.25 | 4.75 | 0.51 | 1.1% |
| maxnum | 8.43 | 4.60 | 0.55 | 0.2% |
| maxnum_mag | 8.03 | 4.53 | 0.56 | 3.3% |
| negate | 0.74 | 0.74 | 1.00 | 0.0% |
| abs | 0.74 | 0.74 | 1.00 | 0.0% |
| copySign | 0.79 | 0.79 | 1.01 | 3.6% |

## Exponents and remainders

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| quantize, money | 6.40 | 5.12 | 0.80 | 0.8% |
| rem, money | 10.10 | 5.68 | 0.56 | 1.3% |
| fmod, money | 9.53 | 4.54 | 0.48 | 0.2% |
| fdim, money | 10.03 | 6.23 | 0.62 | 1.2% |
| modf | 17.61 | 9.05 | 0.51 | 0.3% |
| frexp | 5.29 | 2.38 | 0.45 | 0.3% |
| scalbn | 1.32 | 1.06 | 0.80 | 0.0% |
| ldexp | 1.32 | 1.06 | 0.80 | 0.0% |
| ilogb | 2.04 | 1.85 | 0.91 | 0.1% |
| logb | 3.09 | 2.38 | 0.77 | 0.0% |
| quantexp | 1.06 | 1.06 | 1.00 | 2.0% |
| quantum | 1.06 | 1.06 | 1.00 | 0.0% |
| nextup | 6.22 | 3.83 | 0.62 | 4.2% |
| nextafter | 31.53 | 11.59 | 0.37 | 5.9% |
| quantize, 30 digits | 6.24 | 5.07 | 0.81 | 0.8% |
| rem, 30 digits | 14.32 | 11.45 | 0.80 | 3.8% |
| fmod, 30 digits | 13.36 | 10.23 | 0.77 | 3.1% |

## Text and other formats

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| to_string, money | 7.45 | 7.22 | 0.97 | 0.3% |
| from_string, money | 18.24 | 18.04 | 0.99 | 4.4% |
| strtod128, money | 50.82 | 48.52 | 0.95 | 5.1% |
| to_string, 30 digits | 19.41 | 13.34 | 0.69 | 0.1% |
| from_string, 30 digits | 33.71 | 34.53 | 1.02 | 5.4% |
| strtod128, 30 digits | 69.81 | 69.61 | 1.00 | 3.1% |
| to_dpd128 | 40.44 | 9.80 | 0.24 | 2.7% |
| dpd_to_bid128 | 4.55 | 3.74 | 0.82 | 0.7% |
| to_bid64 | 4.24 | 2.46 | 0.58 | 0.2% |
| bid64_to_bid128 | 1.32 | 1.31 | 0.99 | 0.1% |
| bid128dd_add | 14.91 | 4.62 | 0.31 | 3.4% |
| bid128dd_mul | 23.24 | 2.75 | 0.12 | 2.9% |
| to_binary64, money | 12.63 | 10.48 | 0.83 | 1.2% |
| to_binary32, money | 13.25 | 10.78 | 0.81 | 2.9% |
| to_binary64, 34 digits | 14.69 | 9.73 | 0.66 | 3.1% |
| to_binary32, 34 digits | 12.93 | 9.81 | 0.76 | 3.6% |
| binary64_to_bid128 | 14.79 | 7.10 | 0.48 | 0.5% |
| binary32_to_bid128 | 2.82 | 2.72 | 0.96 | 0.0% |

## Trigonometry

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| sin, -3 to 3 | 143 | 7,542 | 52.57 | 1.7% |
| cos, -3 to 3 | 144 | 7,553 | 52.46 | 1.7% |
| tan, -3 to 3 | 201 | 14,971 | 74.33 | 2.1% |
| sin, 100 to 1000 | 142 | 7,491 | 52.58 | 1.8% |
| sin, 1e20 to 1e21 | 143 | 7,345 | 51.54 | 1.8% |
| asin, -1 to 1 | 274 | 16,272 | 59.44 | 2.1% |
| acos, -1 to 1 | 281 | 16,307 | 57.93 | 2.2% |
| atan, -10 to 10 | 237 | 15,722 | 66.41 | 2.0% |
| atan2, -10 to 10 | 298 | 15,919 | 53.49 | 2.1% |
| sinh, -5 to 5 | 365 | 3,507 | 9.61 | 3.2% |
| cosh, -5 to 5 | 365 | 3,502 | 9.61 | 3.1% |
| tanh, -5 to 5 | 222 | 3,753 | 16.90 | 3.1% |
| asinh, -100 to 100 | 234 | 4,286 | 18.30 | 3.2% |
| acosh, 1 to 100 | 243 | 4,286 | 17.64 | 3.1% |
| atanh, -0.99 to 0.99 | 298 | 4,248 | 14.23 | 3.1% |

## erf and gamma

| | Intel | ours | ours / Intel | drift |
|---|--:|--:|--:|--:|
| erf, 0 to 1 | 187 | 188 | 1.01 | 2.4% |
| erf, 1 to 3 | 648 | 668 | 1.03 | 2.5% |
| erf, 3 to 8 | 631 | 594 | 0.94 | 2.5% |
| erfc, 0 to 1 | 379 | 187 | 0.49 | 2.6% |
| erfc, 1 to 3 | 860 | 661 | 0.77 | 2.8% |
| erfc, 3 to 8 | 843 | 657 | 0.78 | 2.6% |
| erfc, 8 to 100 | 570 | 525 | 0.92 | 4.3% |
| tgamma, 1 to 3 | 885 | 226 | 0.26 | 2.7% |
| tgamma, 3 to 40 | 1,042 | 347 | 0.33 | 5.5% |
| tgamma, 40 to 2000 | 965 | 422 | 0.44 | 2.7% |
| tgamma, -20 to 0 | 1,512 | 285 | 0.19 | 2.6% |
| lgamma, 1 to 3 | 693 | 320 | 0.46 | 3.1% |
| lgamma, 3 to 40 | 819 | 352 | 0.43 | 2.9% |
| lgamma, 40 to 20000 | 693 | 347 | 0.50 | 2.5% |
| lgamma, -20 to 0 | 1,252 | 372 | 0.30 | 4.5% |

## decimal128-c alone

decimal128-c is the library that `engine/` came from, called directly. It stores numbers in
its own format, so it is quicker on easy inputs. Its functions here are the ones that
report flags.

| | decimal128-c | ours | ours / decimal128-c | drift |
|---|--:|--:|--:|--:|
| add SQ_ss | 1.48 | 3.42 | 2.32 | 3.9% |
| sub SQ_ss | 1.60 | 4.66 | 2.91 | 2.4% |
| add SQ_os | 2.14 | 4.73 | 2.21 | 2.5% |
| sub SQ_os | 1.59 | 3.69 | 2.32 | 7.1% |
| add NQ_ss | 3.89 | 6.35 | 1.63 | 0.6% |
| sub NQ_ss | 4.28 | 6.45 | 1.51 | 0.4% |
| add NQ_os | 4.31 | 6.36 | 1.48 | 0.2% |
| sub NQ_os | 3.81 | 6.45 | 1.69 | 0.4% |
| add MQ_ss | 5.13 | 5.89 | 1.15 | 0.3% |
| sub MQ_ss | 14.49 | 6.01 | 0.41 | 0.4% |
| add MQ_os | 15.03 | 5.90 | 0.39 | 1.3% |
| sub MQ_os | 5.10 | 6.00 | 1.18 | 0.4% |
| add OQ_ss | 18.12 | 14.28 | 0.79 | 0.2% |
| sub OQ_ss | 26.29 | 14.55 | 0.55 | 0.2% |
| add OQ_os | 26.83 | 14.68 | 0.55 | 0.1% |
| sub OQ_os | 18.11 | 14.29 | 0.79 | 0.6% |
| add FQ_ss | 11.90 | 9.43 | 0.79 | 0.2% |
| sub FQ_ss | 16.53 | 10.48 | 0.63 | 0.5% |
| add FQ_os | 15.72 | 10.29 | 0.65 | 1.8% |
| sub FQ_os | 11.70 | 9.46 | 0.81 | 0.1% |
| add money | 1.63 | 2.06 | 1.26 | 1.8% |
| sub money | 2.04 | 2.84 | 1.39 | 0.5% |
| mul CP | 1.45 | 2.79 | 1.92 | 2.4% |
| mul WP | 27.69 | 14.26 | 0.51 | 2.8% |
| mul XP | 31.31 | 14.21 | 0.45 | 2.9% |
| div CD | 37.45 | 11.43 | 0.31 | 4.6% |
| div WD | 44.70 | 13.24 | 0.30 | 2.8% |
| div XD | 47.68 | 23.64 | 0.50 | 3.2% |
| div ET | 8.91 | 10.55 | 1.18 | 2.9% |
| div PT | 4.52 | 3.71 | 0.82 | 0.0% |
| fma FN | 44.91 | 27.15 | 0.60 | 0.1% |
| fma FF | 45.89 | 23.68 | 0.52 | 0.1% |
| add, mixed | 16.31 | 12.74 | 0.78 | 3.1% |
| sub, mixed | 15.89 | 10.79 | 0.68 | 3.7% |
| quiet_less, mixed | 6.16 | 5.47 | 0.89 | 4.8% |
| mul, mixed | 19.83 | 10.74 | 0.54 | 5.2% |
| div, mixed | 34.86 | 18.85 | 0.54 | 3.0% |
| fma, mixed | 49.69 | 27.39 | 0.55 | 3.2% |
| to_int64_rnint | 7.73 | 5.02 | 0.65 | 1.4% |
| sqrt, 30 digits | 158 | 41.03 | 0.26 | 2.0% |
| log, 30 digits, wide range | 2,086 | 103 | 0.05 | 2.4% |
| exp, numbers like 12.3456789 | 1,906 | 91.86 | 0.05 | 0.1% |
