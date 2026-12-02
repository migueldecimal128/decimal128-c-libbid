# decimal128-c-libbid

A drop-in replacement for the decimal128 (`bid128_*`) part of Intel's libbid
(IntelRDFPMathLib20U4): same function names, same linker symbols, same
`libbid.a`.

**Status: early.** Only `to_string`, `from_string`, `add`, `sub`, `mul`,
`div`, `fma`, `sqrt`, the 20 comparisons, rounding
to a whole number, conversions to and from integers, the
exponent functions, the checks, sign and ordering functions, minimum and maximum, remainders,
`fdim` and `modf` exist, and only in configuration `000`.
The headers that programs will include are not here yet. Everything below
describes the goal.

## What is included

- The `bid128_*` functions, plus conversions between decimal128 and decimal32/64.
- Results and status flags identical to libbid's, including libbid's bugs
  (`LIBBID_QUIRKS.md`).
- One exception: transcendental functions (`exp`, `log`, `pow`, ...) are correctly
  rounded, where libbid's sometimes are not.

## What is left out

Using any of these gives a link error.

- **Trig, never provided (13):** `sin cos tan asin acos atan atan2 sinh cosh tanh
  asinh acosh atanh`
- **Math, deferred (7):** `exp2 log2 hypot erf erfc lgamma tgamma`
- **Binary float conversions, deferred (8):** `binary{32,64,80,128}_to_bid128` and
  `bid128_to_binary{32,64,80,128}`
- The `bid32_*` and `bid64_*` operations, and libgcc's `__bid_*td*` functions.

## The eight configurations

libbid is built in one of eight configurations. The options keep libbid's makefile
names, and all default to 0. Each build makes its own `libbid.a`.

| CMake option | 0 | 1 |
|---|---|---|
| `LIBBID_CALL_BY_REF` | pass values | pass pointers |
| `LIBBID_GLOBAL_RND` | rounding mode is an argument | rounding mode is a global |
| `LIBBID_GLOBAL_FLAGS` | flags are an argument | flags are a global |

"Configuration `010`" lists the three options in that order.

## Build

Needs Python 3, and gcc or clang, on a little-endian 64-bit machine. No Windows support yet.

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build

## Engine

`engine/` is a copy of the `core` and `primitive` sources and headers of
decimal128-c at commit `e9803e71a208c4b26f2faf7807b39b6ac6a59147`. Fixes made in
decimal128-c after that commit have to be copied here by hand.

One change has been made to the copy: which NaN an operation returns, and the flags
of a fused multiply-add with a NaN, follow libbid (`ctxNanOperand2_ctxnull` and
`fmaNanOperand_ctxnull`).

## Intel's tests

`tests/intel/` holds Intel's test program and test data, unchanged.
`tests/intel_functions.txt` lists the functions tested so far, and
`tests/intel_planned.txt` lists all the functions to come. To run the planned tests
on Intel's own library, add `-DINTEL_LIBBID=/path/to/libbid.a`.

On ARM, Intel's own library fails the lines in `tests/intel_skip_arm64.txt`, so they
are skipped when testing it. They are not skipped for this library.

## License

MIT (`LICENSE`). `src/bid128_from_string.c` is derived from Intel's code, and the
files in `tests/intel/` are Intel's. Both are under Intel's
BSD-3 license (`LICENSE.intel`).
