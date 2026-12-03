# decimal128-c-libbid

A drop-in replacement for the decimal128 (`bid128_*`) part of Intel's libbid
(IntelRDFPMathLib20U4): same function names, same linker symbols, same
`libbid.a`.

**Status: every planned function is in,** in all eight configurations. Speed is in
`bench/RESULTS.md`.

## What is included

- The `bid128_*` functions, plus conversions between decimal128 and decimal32/64.
- Results and status flags identical to libbid's, including libbid's bugs
  (`LIBBID_QUIRKS.md`).
- One exception: transcendental functions (`exp`, `log`, `pow`, ...) use this library's
  own methods, which are more accurate than libbid's (`LIBBID_QUIRKS.md`, D4).

## What is left out

Using any of these gives a link error.

- **Trig, never provided (13):** `sin cos tan asin acos atan atan2 sinh cosh tanh
  asinh acosh atanh`
- **Math, deferred (7):** `exp2 log2 hypot erf erfc lgamma tgamma`
- **Binary float conversions, deferred (8):** `binary{32,64,80,128}_to_bid128` and
  `bid128_to_binary{32,64,80,128}`
- The `bid32_*` and `bid64_*` operations, and libgcc's `__bid_*td*` functions.

`COVERAGE.md` lists every function. `LIBBID_QUIRKS.md` lists the odd behaviors that are
copied, and the known differences from libbid.

## The eight configurations

libbid is built in one of eight configurations. The options keep libbid's makefile
names, and all default to 0. Each build makes its own `libbid.a`.

| CMake option | 0 | 1 |
|---|---|---|
| `LIBBID_CALL_BY_REF` | pass values | pass pointers |
| `LIBBID_GLOBAL_RND` | rounding mode is an argument | rounding mode is a global |
| `LIBBID_GLOBAL_FLAGS` | flags are an argument | flags are a global |

"Configuration `010`" lists the three options in that order.

Each build installs `bid_conf.h` and `bid_functions.h` fixed to its configuration. A
program that asks them for another one does not compile. They are Intel's headers,
changed as little as possible, and they work in C and C++. They also declare
functions that this library does not provide.

## Use

Install it, and use its headers and library in place of libbid's:

    cmake --install build --prefix /where/you/like
    cc -I/where/you/like/include program.c -L/where/you/like/lib -lbid -lm

A program that uses its own copy of libbid's headers needs only the library. Build it
in the same configuration as the program.

## Build

Needs Python 3, and gcc or clang, on a little-endian 64-bit machine. No Windows support yet.

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build

## Engine

`engine/` is a copy of the `core` and `primitive` sources and headers of
decimal128-c at commit `e9803e71a208c4b26f2faf7807b39b6ac6a59147`. Fixes made in
decimal128-c after that commit have to be copied here by hand.

Add, subtract, multiply, divide and fused multiply-add do not need it when rounding
ties to even. Comparing and square root do not need it either, and converting to
integers never does.
They work on the stored words directly (`src/bid128_addsub.c` and others).
Everything else converts to the engine's form and back, and so do the arithmetic,
the compares and square root when an operand is an infinity, a NaN or not canonical, and
square root when it is zero or negative.

The build gives its global names a prefix (`src/engine_names.h`), so they cannot
clash with a program's own.

Two changes have been made to the copy. The fast ties-to-even add, subtract,
multiply, divide and fused multiply-add can report flags, and are used whenever the
rounding is ties-to-even. And which NaN an operation returns, and the flags
of a fused multiply-add with a NaN, follow libbid (`ctxNanOperand2_ctxnull` and
`fmaNanOperand_ctxnull`).

## Intel's tests

`tests/intel/` holds Intel's test program and test data, unchanged.
`tests/intel_functions.txt` lists the functions tested, and
`tests/intel_planned.txt` the functions planned. To run the planned tests
on Intel's own library, add `-DINTEL_LIBBID=/path/to/libbid.a`.

On ARM, Intel's own library fails the lines in `tests/intel_skip_arm64.txt`, so they
are skipped when testing it. They are not skipped for this library.

## License

MIT (`LICENSE`). `src/bid128_formats.c`, `src/bid128_from_string.c`, `src/bid128_strtod.c` and the headers in
`include/` are derived from Intel's, and the files in `tests/intel/` are Intel's. All are under Intel's
BSD-3 license (`LICENSE.intel`).
