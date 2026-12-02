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
