# decimal128-c-libbid

A drop-in replacement for the decimal128 (`bid128_*`) part of Intel's libbid
(IntelRDFPMathLib20U4): same function names, same linker symbols, same
`libbid.a`.

**Status: every planned function is in,** in all eight configurations. Speed is in
`bench/RESULTS.md`.

## What is included

- The `bid128_*` functions, plus conversions between decimal128 and decimal32/64
  and binary32/64.
- Results and status flags identical to libbid's, including most of libbid's bugs
  (`LIBBID_QUIRKS.md`).
- Exceptions: five libbid bugs, in `fma`, `div`, `scalbn` and its relatives, and `lrint` and `lround`,
  are not copied (`LIBBID_QUIRKS.md`, D1 to D3, D6 and D7).
- Another: the exponents of some exact results follow IEEE 754-2019 (`LIBBID_QUIRKS.md`, D5).
- Another: transcendental functions (`exp`, `log`, `pow`, `sin`, ...) use this library's
  own methods, which are more accurate than libbid's (`LIBBID_QUIRKS.md`, D4).

## What is left out

Using any of these gives a link error.

- **binary80 and binary128 conversions, not provided (4):** `binary{80,128}_to_bid128` and
  `bid128_to_binary{80,128}`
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

Needs Python 3, and gcc or clang, on a 64-bit machine of either byte order (tested big-endian
on an IBM z17, linux/s390x). No Windows support yet.

    cmake -S . -B build
    cmake --build build
    ctest --test-dir build

## Engine

`engine/` began as a copy of the `core` and `primitive` sources and headers of
decimal128-c at commit `e9803e71a208c4b26f2faf7807b39b6ac6a59147`. Fixes made in
decimal128-c after that commit have to be copied here by hand.

Every function works on BID values; none converts to another decimal128 format. Of the
engine, only its integer and rounding code is used. The rest has been deleted.

The build gives its global names a prefix (`src/engine_names.h`), so they cannot
clash with a program's own.

## Intel's tests

`tests/intel/` holds Intel's test program and test data, unchanged.
`tests/intel_functions.txt` lists the functions tested, and
`tests/intel_planned.txt` the functions planned. To run the planned tests
on Intel's own library, add `-DINTEL_LIBBID=/path/to/libbid.a`.

On ARM, Intel's own library fails the lines in `tests/intel_skip_arm64.txt`, so they
are skipped when testing it. They are not skipped for this library.

## Rosetta tests

`tests/rosetta/` runs decTest, IBM's fptest and Cairo University's vectors, about 9 million cases.
They need the `resources` submodule (about 1 GB, plus its history); the library itself does not:

    git submodule update --init resources

They run in configuration `000`. Where libbid's answer differs from a test's,
`tests/rosetta/libbid_rules.c` says exactly what it must be (Q23 to Q26 in `LIBBID_QUIRKS.md`).

## License

MIT (`LICENSE`). `src/bid128_formats.c`, `src/bid128_from_string.c`, `src/bid128_strtod.c` and the headers in
`include/` are derived from Intel's, and the files in `tests/intel/` are Intel's. All are under Intel's
BSD-3 license (`LICENSE.intel`).
