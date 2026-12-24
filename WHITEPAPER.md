# decimal128-c-libbid: a faster drop-in replacement for Intel's decimal128 library

*Draft.*

## 1. Summary

Computers usually store numbers in binary, which cannot hold 0.10 exactly. Programs that
handle money should use decimal instead. The standard format for decimal numbers is
**decimal128**, which holds 34 decimal digits of precision. A widely known C library 
for it is Intel's **libbid**.

**decimal128-c-libbid** replaces the decimal128 part of libbid. A program that uses only
that part can switch by linking to a different file. Its source code does not change.

- **It is faster in most cases, including all five financial applications we tested.**
  Intel's library takes 1.2 to 2.9 times as long in those applications, on an Apple M3 Pro
  and an Intel Core i9. Of 198 isolated operator/function cases,
  this library is faster in 155 and slower in 24 on the M3 Pro. On the Core i9, it is faster
  in 166 and slower in 25.
- **It works in a large real program.** The MongoDB database passed all its decimal tests
  with this library in place of Intel's, on macOS and on Linux. Queries that do decimal
  arithmetic ran 1.1 to 3.0 times as fast. Sorting and indexing were unchanged or slightly
  faster, and a query using `sin` took 28 to 29 times as long (see `MONGODB_CASE_STUDY.md`).
- **It gives the right answer more often.** In about 9 million published tests, none was
  failed by this library and passed by Intel's. Intel's fails 16 that this library passes.
  In another 260, both libraries give the same answer, but not the one the test expects
  (section 4).
- **It is open source,** under the MIT license. A few files come from Intel's library and
  keep Intel's BSD license.

It is not faster at everything. Section 5 lists every case where it is slower. The main limits are:

- Trigonometric functions take 52 to 147 times as long as Intel's, and hyperbolic functions
  10 to 35 times. Ordinary financial programs do not use them. They are here for
  completeness, and we chose accuracy and small size over speed.
- `add` takes 16% to 40% longer in the four rounding modes other than the default,
  roundTiesToEven.
- Division with an exact answer takes 24% longer on the Core i9, though not on the M3 Pro.
- It covers decimal128 only, and does not yet run on Windows.

## 2. Why replace libbid?

Intel's library covers a lot: three decimal sizes, all the IEEE 754 operations, and many
math functions. We replaced its decimal128 part for two reasons.

**Speed.** Multiplying two numbers whose product fits in 34 digits takes libbid 23
nanoseconds on the M3 Pro. This library takes 2.8. Adding two prices takes libbid 13
nanoseconds, and this library 2.1. The Core i9 is slower for both libraries, and the gains
are similar (section 5).

**Accuracy.** Some libbid math functions get the last digit wrong, and `pow` can be much
further off. To raise a number to a whole power, libbid multiplies repeatedly and rounds
each time, so the errors build up. For 10 years of daily compound interest, its median (middle)
error in our test was 1,370 units in the last (34th) digit. This library's worst was 0.49,
where 0.50 is the best any library can promise.

Few money calculations would show that error. In the same test, rounding to cents hid it
for amounts up to 10^20. It matters to programs that need all 34 digits, or that must give
the same answer as another correct library.

## 3. What "drop-in" means

| | |
|---|---|
| **Names** | The same function names and linker symbols, such as `bid128_add` and `__bid128_add` |
| **Headers** | Intel's own, changed as little as possible |
| **File** | The same name, `libbid.a` |
| **Settings** | All eight of libbid's build configurations |
| **Results** | The same values and status flags, apart from the differences listed below |

Where libbid does something odd, this library usually does the same, because programs may
depend on it. `LIBBID_QUIRKS.md` lists those cases.

### What is provided

Intel's header declares 680 functions. This library provides 240: the decimal128
operations, and conversions to and from other formats.

It leaves out:

- nearly all decimal32 and decimal64 functions: arithmetic, comparisons, math, and
  conversion to and from text. What is provided is conversion to and from decimal128, and
  the functions below that take decimal64 inputs
- conversions to and from 80-bit and 128-bit binary numbers
- four internal helper functions that Intel's header declares

A program that needs one of those gets a link error. It cannot get a wrong answer by accident.

Adding Intel's library to the link to supply the missing functions can fail, because both
libraries define some of the same names. Programs that also call `bid32_*` or `bid64_*`
functions are not supported yet.

### Programs that use decimal64

decimal64 is the half-size format. It holds 16 digits, against 34 for decimal128. Because
it takes half the memory, a program may want to use it for large tables of numbers.

Such a program can **store numbers in decimal64 and calculate in decimal128:**

- **Inputs:** `add`, `sub`, `mul`, `div`, `fma` and `sqrt` have versions that take decimal64
  numbers and give a decimal128 result. For example, `bid128dd_add` adds two decimal64
  numbers. The program does not have to convert them first.
- **Results:** `bid128_to_bid64` turns a decimal128 result into decimal64, for storing.
- **Text:** there is no `bid64_from_string` or `bid64_to_string`. To read a number, use
  `bid128_from_string` and then `bid128_to_bid64`. To print one, use `bid64_to_bid128` and
  then `bid128_to_string`. Reading a number with more than 34 digits this way rounds twice.

Keeping 34 digits until the end avoids rounding to 16 digits at every step.

### What is different on purpose

1. **Math functions** use new methods meant to give the correctly rounded result. Their
   answers, and sometimes their flags, can differ from libbid's (D4).
2. **The cohort member of some exact results** follows IEEE 754-2019. A cohort is all the
   ways to write one value with different exponents, such as 1, 1.0 and 1.00. Where
   libbid's choice differs from the one IEEE 754-2019 prefers, this library gives the
   preferred one. The value is the same (D5).
3. **Five libbid bugs are not copied:** wrong underflow flags in `fma` and in `div`, a wrong
   `fma` result on overflow, `scalbn` and its relatives giving infinity for some finite
   results, and `lrint` and `lround` treating `long` as 32 bits on 64-bit ARM (D1 to D3, D6
   and D7).

The codes in parentheses refer to `LIBBID_QUIRKS.md`.

## 4. How we know it is compatible

We checked it in five ways.

### Intel's own tests

Intel supplies a test program with its library. We run it unchanged on the 225
functions listed in `tests/intel_functions.txt`, and every test passes. Intel's program has
no tests for the other 15. They handle flags and the rounding mode, and two report which
version of the IEEE 754 standard is followed.

### Five applications

We took five financial programs that can use libbid: phone billing (telco), banking, currency
conversion, income tax, and investment risk. Telco is by Mike Cowlishaw. The other four
are from the University of Wisconsin-Madison.

- **Each program was compiled once.** The same compiled code was linked to Intel's library
  and then to this one, so the library is the only difference.
- **The headers are interchangeable too.** Compiling with this library's headers gave
  files identical to those compiled with Intel's, byte for byte.

| Application | Intel's output | This library's output |
|---|---|---|
| Telco | correct | correct |
| Banking | correct | correct |
| Currency conversion | correct | correct |
| Income tax (three forms) | correct | correct |
| Investment risk (20 stocks) | 15/20 correct | 20/20 correct |

"Correct" means identical to the expected output, byte for byte. The five risk results that
Intel's library misses are wrong in the last digit, because of `pow`. The table is the same on the
M3 Pro and the Core i9.

These applications use only part of the library. They use no trigonometry, for example,
and were tested in one configuration.

### MongoDB

We built the MongoDB database with this library in place of its copy of Intel's, and changed
no MongoDB code. Its 163 decimal tests pass on the M3 Pro under macOS and on an Intel Core
i7 laptop under Linux, as do 42 tests of libmongocrypt, its encryption library (run on the
M3 Pro). On running servers on both machines, 20 queries over 1 million documents gave the
same answers as with Intel's library. Details are in `MONGODB_CASE_STUDY.md`.

### Nine million published tests

In addition to Intel, three other groups have published tests for decimal arithmetic. None
of them is connected with this project.

| Tests | Made by | Run | Expected answer differs from libbid's | Failed, this library | Failed, Intel's |
|---|---|--:|--:|--:|--:|
| Cairo vectors | Cairo University | 8,945,188 | 16 | 0 | 0 |
| fptest | IBM Haifa | 24,602 | 0 | 0 | 0 |
| decTest | Mike Cowlishaw and IBM | 10,741 | 244 | 0 | 16 |

**"Expected answer differs from libbid's"** counts 260 tests. In each, both libraries give the same
answer, and it is not the one the test expects. All are about NaNs ("not a
number" results) or `min` and `max`:

| Tests | What libbid does differently |
|--:|---|
| 125 | chooses the other of two equal numbers in `min` or `max`, such as 1.0 instead of 1 |
| 88 | gives a different result for `min` or `max` with a NaN |
| 31 | returns a different one of several NaNs |
| 16 | raises no flag for `fma` of zero, infinity and a NaN |

For each kind, a rule taken from Intel's source gives one exact answer, and any other
answer fails.

**Intel's 16 failures** are in `log10` (11), `exp` (4) and `log` (1). In 15 the last
digit is wrong. In the other, the answer is right, but the flag that says it was rounded
is missing.

Four limits:

- Of the 12,864 decTest cases the test harness reads, 2,123 were not run. Most test things
  the harness does not support, such as text conversion.
- The harness does not fully check fptest's underflow flag.
- Besides the basic operations, only `exp`, `log`, `log10` and `sqrt` are tested here.
- The harness makes its own conversions and never uses the library being tested to check
  an answer. But the same people wrote both.

These tests run on every change, on Linux (x86-64 and ARM), in configuration `000`.

### Random comparison of functions that take decimal64

Intel's tests have few lines for some of the 20 functions that take decimal64 inputs and give
a decimal128 result. `bid128dd_mul` has one. We compared all 20 with Intel's on random inputs, in
configuration `000`: 200 million calls on the M3 Pro, and 40 million as x86-64 code emulated
on it. Every answer was the same. The flags differed in 4 calls, all in `bid128qd_div`. We
examined two, and in both Intel's library raises a wrong underflow flag (D6). This comparison
is not in the repository.

## 5. Speed

### Whole applications

Times are nanoseconds per record. Lower is better. "Speedup" is Intel's time divided by
this library's: 2.0× means this library takes half as long.

| Application | M3 Pro: Intel | this | speedup | Core i9: Intel | this | speedup |
|---|--:|--:|--:|--:|--:|--:|
| Investment risk | 15,384 | 5,306 | 2.9× | 31,989 | 12,046 | 2.7× |
| Telco | 121 | 56 | 2.2× | 252 | 94 | 2.7× |
| Banking | 1,125 | 650 | 1.7× | 2,290 | 1,298 | 1.8× |
| Tax, North Carolina | 1,581 | 948 | 1.7× | 3,857 | 2,487 | 1.6× |
| Tax, California | 902 | 548 | 1.6× | 2,237 | 1,457 | 1.5× |
| Tax, federal | 3,899 | 2,797 | 1.4× | 9,450 | 6,528 | 1.4× |
| Currency conversion | 969 | 776 | 1.2× | 1,867 | 1,395 | 1.3× |

This is the whole calculation: the decimal work, the rest of the program's logic, and
turning answers into text. Reading files and starting the program are not counted.

The speedups held steady. From one run to the next, this library's time divided by Intel's
moved by at most 0.04, over 4 runs on the M3 Pro and 8 on the Core i9. In one of the
Core i9's 112 timings (Intel's, in telco), two clocks disagreed. It is included in the table.

### MongoDB server

On a running MongoDB server, queries that do decimal arithmetic on every document ran 1.1 to
3.0 times as fast as with Intel's library on the M3 Pro, and 1.1 to 2.8 times as fast on an
Intel Core i7-8650U laptop under Ubuntu Linux, measured as whole-query time. Sorting and
indexing were unchanged on the M3 Pro and 5% to 8% faster on the Core i7. A query using `sin`
took 29 times as long on the M3 Pro and 28 times on the Core i7. Details are in
`MONGODB_CASE_STUDY.md`.

### Isolated operations

We timed 198 isolated operator/function cases, such as "add two prices" or "divide by a
20-digit number".

| Result | M3 Pro | Core i9 |
|---|--:|--:|
| This library is faster | 155 | 166 |
| About the same (within 3%) | 19 | 7 |
| Intel's is faster | 24 | 25 |
| This library's time in the median (middle) case, with Intel's as 1.00 | 0.65 | 0.61 |

#### Where this library is much faster

Times are in nanoseconds.

| Operation | M3 Pro: Intel | this | speedup | Core i9: Intel | this | speedup |
|---|--:|--:|--:|--:|--:|--:|
| `pow`, to the power 365 | 698 | 63 | 11× | 1,277 | 91 | 14× |
| `mul`, product of up to 34 digits | 23.3 | 2.8 | 8.4× | 44.4 | 6.4 | 7.0× |
| `add`, prices | 12.9 | 2.1 | 6.2× | 27.5 | 5.2 | 5.3× |
| `sub`, prices | 11.9 | 2.8 | 4.2× | 28.3 | 6.9 | 4.1× |
| `mul`, mixed inputs | 39.1 | 10.7 | 3.6× | 71.9 | 20.7 | 3.5× |
| `fma`, mixed inputs | 76.3 | 27.4 | 2.8× | 141 | 48.9 | 2.9× |
| `exp`, -20 to 20 | 218 | 92 | 2.4× | 322 | 125 | 2.6× |
| `add`, mixed inputs | 25.8 | 12.7 | 2.0× | 39.7 | 20.3 | 2.0× |
| `log`, 0.01 to 1000 | 198 | 101 | 2.0× | 281 | 138 | 2.0× |
| `div`, mixed inputs | 29.4 | 18.9 | 1.6× | 62.2 | 42.2 | 1.5× |

"Mixed inputs" are shuffled, so the processor cannot learn a pattern.

#### Where Intel's is faster

These are all the cases where this library is more than 3% slower on either processor. The
table shows how long this library takes, compared with Intel's.

| Operation | Cases | M3 Pro | Core i9 |
|---|--:|--:|--:|
| `sin`, `cos`, `tan` and their inverses | 9 | 52 to 74 times as long | 97 to 147 times as long |
| `sinh`, `cosh`, `tanh` and their inverses | 6 | 10 to 18 times as long | 13 to 35 times as long |
| `add`, the four modes other than roundTiesToEven | 4 | 16% to 26% longer | 38% to 40% longer |
| `div`, exact answer | 1 | 9% shorter | 24% longer |
| `erf`, above 1 | 2 | 6% shorter to 3% longer | 15% to 29% longer |
| `to_int32_rnint` | 1 | 20% longer | 4% shorter |
| `round_integral_nearest_even` | 1 | 9% longer | 35% shorter |
| `totalOrder` | 1 | 5% longer | 2% longer |
| `sub`, one number too small to matter except in rounding | 1 | 4% longer | 37% shorter |
| `isZero`, `abs`, `copySign` | 3 | about the same | 6% to 15% longer |

The last three take about 1 to 2 nanoseconds, so the difference is under a quarter of one.

Ordinary financial programs have no use for trigonometric or hyperbolic functions, and none
of our five applications calls one. They are here so that the library is complete. We
chose accuracy and small size over speed: they use very high precision on every call, to
aim for the correctly rounded answer. All of them together add 23 KB to a program that uses
the whole library on the M3 Pro, and 36 KB on the Core i9. Intel's add 881 KB and 884 KB.

Programs that rely on trigonometry should normally use binary floating point. Processors
handle it directly, so it is far faster than any decimal library. Those programs seldom
need exact decimal fractions or 34 digits.

Converting between text and numbers is close to a tie for prices. This library takes 95%
to 99% of Intel's time on the M3 Pro, and 82% to 98% on the Core i9.

### Size

How much a program grows when it uses all 240 functions:

| | Intel | this library |
|---|--:|--:|
| M3 Pro | 2,127 KB | 343 KB |
| Core i9 | 2,197 KB | 375 KB |

Nearly all of the difference is tables of numbers: about 1,850 KB against 48 KB.

### How it was measured

- **Machines:** Apple M3 Pro, and Intel Core i9-9880H (a 2.3 GHz laptop processor), both with
  macOS 26. The isolated cases were compiled with Apple clang 21.
- **The same build settings for both libraries:** optimization `-O3`, with no link-time
  optimization. The isolated-operation tests also used `-march=native`.
- **Taking turns:** the libraries took turns, so that heat or background work affected both.
- **Repeats:** the isolated cases ran in 4 sessions of 25 runs. Results moved by at most about 1%
  between sessions on the Core i9. On the M3 Pro they typically moved by 2.5%, and at most by 12%.
- **Versions:** Intel's IntelRDFPMathLib20U4. For this library, commit 41df5e9 in the
  applications and de645be for isolated operations. The code is the same in both.
- **Configuration:** `000`, with roundTiesToEven unless a table says otherwise.

## 6. Accuracy

### What "correctly rounded" means

Most results of functions like `log` have endless digits, and decimal128 keeps 34. The best
possible answer is the 34-digit number nearest the true result. That answer is
**correctly rounded**. In the default mode, roundTiesToEven, it is never off by more than half a unit in the last digit,
written 0.50.

Two libraries that always round correctly always agree. A library that does not can give
answers that are a digit or more off.

### `pow`

To raise a number to a whole power, libbid multiplies repeatedly and rounds each time, so
its error grows with the power. We raised 200 random numbers to each power, and compared
the results with a 160-digit calculation (M3 Pro, 2026-12-03). Errors are in units of the last (34th) digit:

| Power | libbid, median error | libbid, worst error | this library, worst error |
|---|--:|--:|--:|
| 3 | 0.34 | 0.94 | 0.50 |
| 10 | 1.8 | 5.6 | 0.50 |
| 100 | 31 | 182 | 0.50 |
| 1,000 | 318 | 2,240 | 0.50 |
| 1,000,000 | 366,000 | 3,320,000 | 0.50 |
| 10,000,000 | 3,740,000 | 32,100,000 | 0.50 |

An error of 2,240 means that about the last four of the 34 digits are wrong.

**Does it matter for money?** Rarely. We calculated daily compound interest for 1 to 30
years, multiplied by an amount, and rounded to cents. With amounts up to 10^20, libbid was
right in all 651 cases. With 10^25, it was wrong in 26 of 651. This library was right every time.

**Can it be seen?** Yes, when all 34 digits are kept. In the investment risk application,
libbid's last digit is wrong for 5 of 20 stocks. One of them is:

| | Prediction for AAPL |
|---|---|
| Correct | 203.014225248678356732398017234442**0** |
| This library | 203.014225248678356732398017234442**0** |
| Intel's | 203.014225248678356732398017234442**1** |

A rare case is far worse. Rounding up, 10 to the power -1E+34 should give 1E-6176. libbid
gives -843641E-6176, a negative number (D4).

### Other math functions

decTest checks three other math functions:

| Function | Tests | Intel's fails | this library fails |
|---|--:|--:|--:|
| `log10` | 50 | 11 | 0 |
| `exp` | 41 | 4 | 0 |
| `log` | 42 | 1 | 0 |

Our own tests compare these and the other math functions with calculations that use far more digits:
160 for `exp` and `log`, 260 for `pow`, and about 6,000 for `sin`, `cos` and
`tan`. They include inputs chosen to be hard, whose true result is extremely close to a
34-digit number or halfway between two. They found no wrong results.

### What we do and do not claim

| Functions | Claim |
|---|---|
| `cbrt` | Always correctly rounded |
| `exp`, `log`, `pow`, `hypot` and their relatives | Meant to be correctly rounded. No wrong result in our tests |
| trigonometric and hyperbolic functions, `erf`, `erfc`, `lgamma`, `tgamma` | The same, but the error limits behind them are estimates, not proofs |

### Flags

libbid's flags are sometimes wrong in math functions too. For example, it marks
`log10(0.001)` as inexact, although the answer is exactly -3. It marks `exp(1E-35)` as
exact, although the answer was rounded. This library gets both right.

## 7. How it works

### Why basic arithmetic is faster

- **Common cases come first.** Most numbers in financial programs are short. Adding two
  prices, for example, takes one quick check and one addition.
- **It avoids slow division.** Rounding means dividing by a power of ten. This library
  multiplies by a stored constant instead, which gives the same exact answer.
- **It works on Intel's number format directly.** Numbers are not converted to another
  decimal128 format and back.

### Why the math functions are more accurate

`exp`, `log` and `pow` follow the same plan:

1. Calculate the answer with far more digits than the 34 needed.
2. Check whether the extra digits settle how to round it. They almost always do.
3. If they don't, calculate again with more digits.

Most errors in other methods come from rounding too early. Here, each result is rounded
once, at the end.

For whole powers up to 1,000, `pow` multiplies repeatedly, as libbid does. It keeps extra
digits while it does so.

### Why trigonometry is slow

Our goals for the trigonometric and hyperbolic functions were accuracy, small size and
completeness. They start at very high precision, and have no faster first step. That step
would need more code and tables, for functions that financial programs rarely call.

## 8. Limits

| Limit | What it means |
|---|---|
| decimal128 only | Nearly all decimal32 and decimal64 functions are left out, and adding Intel's library to supply them can fail to link. Numbers stored in decimal64 can be calculated in decimal128 (section 3) |
| No Windows support | It needs gcc or clang, and a 64-bit machine of either byte order |
| Slow trigonometric and hyperbolic functions | 10 to 147 times as long as Intel's. Ordinary financial programs do not use them |
| Accuracy is tested, not proved | For most math functions, we found no wrong result, but that is not a proof |
| Not identical to Intel's | Section 3 lists the differences |
| Two machines for most timings | MongoDB was also timed on a third, under Linux. Other processors may give different speedups |

## 9. How to repeat our tests

This repository and `decimal128-app-benchmark` are private for now, so outside readers cannot
run these yet.

| Result | Where | Command |
|---|---|---|
| Intel's tests, and 9 million published tests | this repository | `ctest` (see `README.md`) |
| Five applications | `decimal128-app-benchmark` | `python3 runner/libbid_direct.py` |
| 198 isolated operator/function cases | `decimal128-app-benchmark` | `runner/libbid_ops.sh` |
| `pow` accuracy | *to be added* | |
| MongoDB | `MONGODB_CASE_STUDY.md`, section 7 | |

The applications are in a separate repository because most are under the GPL license. This
library contains none of their code.

## 10. License

This library is under the MIT license (`LICENSE`). Some files are Intel's or come from
Intel's. They are under Intel's BSD license (`LICENSE.intel`). Both allow commercial use.

The published test data is not part of this library. It is a separate download.
