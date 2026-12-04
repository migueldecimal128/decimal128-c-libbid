# libbid's odd cases that this library copies

Each one is wrong, or at least surprising, and is copied so that results match libbid.
Sources are in IntelRDFPMathLib20U4, `LIBRARY/src`. The tests are in
`tests/test_strings.c`.

IEEE 754-2019 leaves much of the text format to the implementation. "Expected" below
is what a reader would expect, not always a rule in the standard.

## `bid128_from_string` (`bid128_string.c`, `bid_internal.h`)

| | What libbid does | Expected |
|---|---|---|
| Q1 | Malformed text gives NaN and raises no flag | invalid raised |
| Q2 | Text after the exponent is ignored: `1e5xyz` is 1E+5 | NaN |
| Q3 | `-1x` gives +NaN, but `-x` gives -NaN | the same sign for both |
| Q4 | Anything may follow `snan`; one digit or point may come before it | NaN |
| Q5 | `0e-7000` raises underflow and inexact; rounding away from zero gives 1E-6176 | exact zero, no flags |
| Q6 | If the caller's inexact flag is already set, an exact tiny result raises underflow | no underflow |
| Q7 | `.` is zero | NaN |

`bid_internal.h`: Q5 and Q6 are in `handle_UF_128`.

## `bid128_scalbn`, `ldexp`, `scalbln` (`bid128_scalb.c`, `bid128_ldexp.c`)

The tests are in `tests/test_misc.c`.

| | What libbid does | Expected |
|---|---|---|
| Q9 | As Q6: an inexact flag already set makes an exact tiny result underflow | no underflow |

## `bid_strtod128`, `bid_wcstod128` (`bid_strtod.h`)

Both have the odd cases of `bid128_from_string` too. The tests are in
`tests/test_strtod.c`.

| | What libbid does | Expected |
|---|---|---|
| Q12 | `1e+` is read whole, and gives NaN | standard C `strtod` gives 1, ending before the `e` |
| Q13 | With no number in the text, the end is after the leading spaces | the start of the text |
| Q14 | A sign and a point, such as `-.`, are a zero | no number |

## Math functions, for zeros, infinities and NaNs

The tests are in `tests/test_misc.c`.

| | What libbid does | Expected |
|---|---|---|
| Q16 | `log1p(+0)` is -0 when rounding down | +0 |
| Q18 | 1 to the power of a signaling NaN is 1, with invalid raised | NaN |

## NaNs, and `min` and `max` (`bid128_minmax.c`, `bid128_fma.c`, and others)

IEEE 754-2019 allows Q23, Q24 and Q26; Q25 is as in IEEE 754-2008. "Expected" is what
decTest or Cairo University's vectors give. The tests are in `tests/rosetta/`.

| | What libbid does | Expected |
|---|---|---|
| Q23 | With more than one NaN, the first is returned, quieted, even if another is signaling. `fma(x, y, z)` looks at y, then z, then x | decTest: the first signaling NaN, or else the first NaN |
| Q24 | `fma(0, infinity, NaN)` raises no flag, unless a NaN is signaling | Cairo: invalid |
| Q25 | `minnum`, `maxnum` and their `_mag` forms return a signaling NaN, quieted, when the other operand is a number | decTest, for 2019: the number |
| Q26 | Of two equal numbers, `minnum` and `maxnum` choose by the exponent and sign, but for two zeros both return the first. The `_mag` forms choose by the sign, but for two zeros `minnum_mag` returns the first and `maxnum_mag` the second | decTest: as `totalOrder` would choose |

## Other formats (`bid64_to_bid128.c`, `bid32_to_bid128.c`, `bid_internal.h`)

The tests are in `tests/test_misc.c`.

| | What libbid does | Expected |
|---|---|---|
| Q19 | Widening a NaN from decimal32 or decimal64 multiplies its payload by a power of ten, and narrowing one divides it, so a small payload is lost | the same payload |
| Q20 | As Q6, when converting to decimal32 or decimal64: an inexact flag already set makes an exact tiny result underflow | no underflow |

## Binary floating point (`bid_binarydecimal.c`)

The tests are in `tests/test_binary.c`.

| | What libbid does | Expected |
|---|---|---|
| Q21 | A subnormal binary32 or binary64 input raises the denormal flag (0x02), even if the result is right | no such flag in IEEE 754 |
| Q22 | A NaN's payload is lined up with the top bits of the other format, so a small decimal payload is lost, and a binary one that becomes too large is set to 0 | the same payload |

## With global settings (`bid128_modf.c`, `bid128_noncomp.c`)

The tests are in `tests/test_headers.c`.

| | What libbid does | Expected |
|---|---|---|
| Q10 | With a global rounding mode, `bid128_modf` sets it to nearest-even and leaves it there | the mode is unchanged |
| Q11 | `bid128_nan` reads its tag with the global rounding mode, and raises global flags | no effect on either |

# Known differences: libbid bugs not copied

## `bid128_fma` (`bid128_fma.c`)

Found on 2026-12-02 by comparing with libbid on macOS arm64. Which inputs trigger
each one is not known beyond these examples. readtest has no line for either.

- **D1, wrong underflow flag.** libbid raises underflow and inexact, in every rounding
  mode, although the exact result is at least 1E-6143. This library raises only
  inexact. The results are the same.
  - 369229998781608334145703841640976E-6176 × -15E-34 + 1E-6142, and the same with the
    addend written 1000000000000000000000000000000000E-6175
  - -15E-6176 × 369229998781608334145703841640976E-34 + the same two addends
- **D2, wrong result for an overflow.** The exact result is
  -9.999999999999999999999999999999995E+6177. Ties-to-even should give -Infinity with
  overflow and inexact; libbid gives a finite number and no flags. libbid is wrong in
  the other rounding modes too.
  - -1000000000000000000000000000000000E+34 × 1E+6111 +
    5000000000000000000000000000000000E+6111
  - -1E+6111 × 1000000000000000000000000000000000E+34 + the same addend

## `bid128_lrint`, `bid128_lround` (`bid_conf.h`, `BID_SIZE_LONG`)

- **D3, `long` taken as 32 bits on 64-bit ARM.** libbid's default there gives
  -2147483648 and invalid outside the 32-bit range. This library uses the real size
  of `long` everywhere. readtest's 64-bit lines pass here on ARM; on macOS arm64,
  2,075 of them fail in libbid. A libbid built with `-DBID_SIZE_LONG=8` should agree.

## `bid128_div` (`bid128_div.c`)

Found on 2026-12-03 by comparing with libbid on random inputs, on macOS arm64 and emulated
x86-64. Seen in `bid128qd_div` and `bid128_div`.

- **D6, wrong underflow flag.** libbid can raise underflow for an exact answer that is nonzero
  and smaller than 1E-6143, if the inexact flag was already on before the call. This library
  does not. The results are the same. Exactly which inputs trigger it is not known beyond two
  examples. In both, libbid raises nothing if inexact was off before the call.
  - 500000000000000000000000000E-5906 / 1000000000E+283 = 50000E-6176, rounding up
  - 2504411707476000000000000000E-6158 / 8E+20 = 3130514634345000000000000E-6176, ties-to-even

## `bid128_scalbn`, `ldexp`, `scalbln` (`bid128_scalb.c`)

Fixed here on 2026-12-03. It was Q8 until then, and was copied.

- **D7, infinity instead of a finite number.** To make a large exponent fit, these functions
  multiply the coefficient by 10 and lower the exponent by 1, as often as needed. That works
  while the coefficient has fewer than 34 digits, so is below 10^33. libbid checks only the
  top 64 bits of the coefficient. If they equal those of 10^33, it stops one digit early, and
  gives infinity with overflow and inexact. This happens
  when the coefficient, at the start or after some of the multiplying, is from
  314DC6448D930000000000000000 (hex), which is 10^33 - 4089650035136921600, up to 10^33 - 1,
  and the exponent is still too large.
  For example, 999999999999999999999999999999999 scaled by 6112 should give
  9999999999999999999999999999999990E+6111 with no flags. libbid gives infinity.

  The bug is in Intel's 2.0 Update 4, the newest update (December 2026). Checked on 2026-12-03 by
  building Intel's original file, `IntelRDFPMathLib20U4.tar.gz` (SHA-256
  `1df86132e7a31fd74d784fee1c679b21a088f73a8ec979cfaf784c200392e125`), on macOS arm64: the example
  above gives infinity. The test that stops too early is on lines 73 and 85 of `bid128_scalb.c`.

  It is also in 2.0 Update 1 (2011) and in GCC's libgcc. Bloomberg fixed the copy of Update 1 that
  comes with its BDE library on 2017-09-15 (commit 32946d67), by also comparing the low 64 bits,
  and added tests. Update 4 fails one of those test cases. Whether Bloomberg reported it to
  Intel is not known.

## Exponents of exact results (decided 2026-12-03)

- **D5.** Where libbid's exponent for an exact result differs from IEEE 754-2019 (5.2 and 9.2.2),
  this library follows IEEE. The values and flags are the same. Q(x) is the exponent of x. If 34 digits
  do not allow the preferred exponent, the nearest one is used.

| | libbid | Preferred, in IEEE 754-2019 |
|---|---|---|
| a zero from `sin`, `tan`, `asin`, `acos`, `atan`, `atan2`, `sinh`, `tanh`, `asinh`, `atanh`, `expm1`, `log1p` | many different exponents | 0 |
| `exp10` of a whole number, or of -Infinity | 1 with the exponent x; 0E-6176 | 0 |
| `cbrt` of a zero | -6176 | floor(Q(x) / 3), as for `rootn` |
| `pow` of a zero, or with an exact result | often 0 | floor(y * Q(x)) |
| `hypot` with a zero | that of the other operand; -6176 if both are zeros | the smaller of Q(x) and Q(y) |

  In `pow`, 0 times an infinite Q(x) or y is not defined, and is taken as 0. `erf` and `fdim` are not in
  IEEE 754-2019, and are as libbid.

## Math functions (decided 2026-12-02)

- **D4.** `exp`, `exp2`, `exp10`, `expm1`, `log`, `log2`, `log10`, `log1p`, `pow`, `cbrt`,
  `hypot`, `erf`, `erfc`, `lgamma`, `tgamma` and the trig functions are computed by this library's own methods.
  They are meant to be correctly rounded. `cbrt` is always right. The others (2026-12-02) had no wrong result
  in their tests; the error limits of `erf`, `erfc`, `lgamma`, `tgamma` and the trig functions are estimates,
  not proofs. For inputs that are not
  a zero, infinity or NaN, these can differ from libbid:
  - **the value.** Often by a digit or two in the last place. Sometimes by a lot: libbid's
    `pow(10, -1E+34)`, rounding up, is -843641E-6176, and it should be 1E-6176.
  - **the flags.** libbid marks `log10(0.001)` = -3 as inexact, and marks `exp(1E-35)`
    as exact. It can raise divide-by-zero in `pow`, and does not raise it for `log1p(-1)`.
  - **the exponent, for the same value.** libbid's `exp(1E-35)` is 1E+0; this library's
    is 1 written with 34 digits.
  - **`erfc(Infinity)`.** libbid gives 0E-6176 and raises underflow and inexact on macOS
    arm64, but its readtest expects an exact 0. This library gives 0 and no flags.
  - **`cos(0)` and `cosh(0)`.** libbid on macOS arm64 gives an inexact 1 with 34 digits, or the next number
    above it when rounding up, but its readtest expects an exact 1. This library gives an exact 1.
  - **Multiples of pi/4 from `atan` and `atan2`,** as for infinities. libbid's `atan2` uses constants:
    it ignores the rounding mode, sets no inexact flag, and has pi/4 with 33 digits. Its
    `atan(Infinity)` can be off by one in the last digit. This library rounds these like any other result.
  - **`atanh(1)`, `atanh(-1)` and `acosh(1)`, rounding down.** libbid's are NaN with invalid for both
    `atanh`, and -0 for `acosh`. This library gives an infinity with divide-by-zero, and 0, as in the
    other rounding modes.

### `pow` with a whole-number power

libbid multiplies 34-digit decimals by repeated squaring, and rounds after each
multiply, so the error grows about as fast as the power. The error in the last digit, for
200 random x from 1 to 1.1 with 34 digits, rounded to nearest, against a 120-digit
reference (macOS arm64, 2026-12-02):

| Power | libbid, median | libbid, worst | This library, worst |
|---|---|---|---|
| 3 | 0.33 | 1.0 | 0.50 |
| 10 | 1.9 | 6.3 | 0.49 |
| 100 | 33 | 215 | 0.50 |
| 1,000 | 291 | 3,310 | 0.50 |
| 10,000 | 2,960 | 22,100 | 0.50 |
| 100,000 | 32,500 | 227,000 | 0.49 |
| 1,000,000 | 349,000 | 2,610,000 | 0.50 |
| 10,000,000 | 4,500,000 | 31,700,000 | 0.50 |

From the power 10,000 up, x is closer to 1 (at most 1 + 100 / power), so that the result
does not overflow.

### `pow` for daily compounding

(1 + rate / 365) to the power of the number of days, for 93 yearly rates from 1% to 24%
in steps of 0.25%. The base was rounded to 34 digits first, and the result compared with
a 120-digit power of that base. The error in the last digit (macOS arm64, 2026-12-02):

| Years | Days | libbid, median | libbid, worst | This library, worst |
|---|---|---|---|---|
| 1 | 365 | 57 | 167 | 0.50 |
| 2 | 730 | 128 | 370 | 0.50 |
| 5 | 1,825 | 453 | 1,627 | 0.47 |
| 10 | 3,650 | 1,370 | 9,179 | 0.49 |
| 15 | 5,475 | 1,712 | 11,395 | 0.50 |
| 20 | 7,300 | 2,729 | 19,608 | 0.49 |
| 30 | 10,950 | 3,715 | 38,543 | 0.49 |

libbid's result, times a principal of 10^6, 10^12, 10^15 or 10^20 and rounded to cents,
was right in all 651 cases. For 10^25 it was wrong in 26. This library's was right in
all of them.
