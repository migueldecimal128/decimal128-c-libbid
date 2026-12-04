# Case study: decimal128-c-libbid in MongoDB

*Draft.*

## 1. Summary

MongoDB, a widely used database, can store decimal128 numbers. For the arithmetic it uses
Intel's libbid, and ships its own copy. We built MongoDB twice, once as it comes and once
with **decimal128-c-libbid** in place of Intel's library, and compared the two. No MongoDB code
was changed. Both were compiled by MongoDB's own build, with the same compiler and settings.

- **The same results.** MongoDB's 163 decimal tests pass with both libraries. So do 42
  tests of libmongocrypt, MongoDB's encryption library, with identical output. On a running
  server, 20 queries over 1 million documents and 2,000 index range counts gave the same
  answers every time.
- **Faster decimal queries.** Queries that do decimal arithmetic on every document ran 1.1
  to 3.0 times as fast. Whole-query times dropped by 7% to 67%.
- **No change elsewhere.** Sorting, building an index and indexed lookups took the same
  time. Queries on binary numbers also took the same time.
- **One loss.** A query using `sin` took 29 times as long.

This was done on one machine, an Apple M3 Pro.

## 2. How MongoDB uses libbid

- **One file.** All of MongoDB's calls to the library are in
  `src/mongo/platform/decimal128.cpp`, behind MongoDB's own `Decimal128` class. It calls 68
  functions, all of them decimal128.
- **Intel's version 2.0 Update 1**, in configuration `000`: arguments are passed by value,
  and every call is given its rounding mode and a place for the status flags.
- **Flags.** Arithmetic throws its flags away. Conversions use them. For example, when
  MongoDB turns a decimal into an index key, it checks whether converting to binary was
  inexact. Index keys are stored on disk, so that flag must be the same as Intel's.
- **No decimal64.** MongoDB calls no decimal64 or decimal32 functions, and its storage
  format (BSON) has no decimal64 type.
- **libmongocrypt** is a separate project. It uses about 33 decimal128 functions for range
  queries on encrypted numbers, and has its own copy of Intel's library (version 2.0 Update 2).

This library provides all of these functions.

## 3. The builds

| | |
|---|---|
| MongoDB | version 9.1.0, development source of 3 December 2026 (commit `aa44ae4`) |
| This library | commit `f737973` |
| Compiler | clang 19, as downloaded by MongoDB's build (Bazel) |
| Settings | MongoDB's optimized build (`--config=opt`, which is `-O2`) |
| Machine | Apple M3 Pro, macOS 26 |

This library's source was added to MongoDB's build as a package, and MongoDB's dependency on
its Intel copy was pointed at it. So both libraries were compiled by the same compiler with
the same settings. We also tried a copy of this library built separately with Apple clang
at `-O3`. It ran at the same speed.

libmongocrypt was built separately with its own CMake build, once with its Intel copy and
once with this library.

Building MongoDB on this Mac needed three changes to the build setup, none to MongoDB's code:
an empty placeholder for a missing release folder; definitions of `INFINITY` and `NAN`,
which clang 19 did not get from the newer Xcode headers; and Apple's linker in place of the
one MongoDB's build provides.

## 4. Correctness

| Test | Intel's | This library |
|---|---|---|
| MongoDB's decimal tests (`Decimal128Test` and `Decimal128BSONTest`) | 163 of 163 pass | 163 of 163 pass |
| libmongocrypt's decimal and range tests | 42 of 42 pass | 42 of 42 pass, output identical byte for byte |
| 20 queries on 1 million documents, and 2,000 index range counts, on a running server (section 5) | | same answers as Intel's, on every run |

## 5. Speed

### MongoDB's index-key benchmark

MongoDB has its own benchmark for the code that turns values into index keys and back.
Times are microseconds for 500 keys, the average of two runs. Lower is better. "Speedup" is
Intel's time divided by this library's.

| Benchmark | Intel | this | speedup |
|---|--:|--:|--:|
| BSONToKeyString, decimal | 23.3 | 18.4 | 1.27× |
| KeyStringToBSON, decimal | 69.7 | 61.0 | 1.14× |
| KeyStringReadValue, decimal | 54.3 | 47.8 | 1.13× |
| HeapBuilderRelease, decimal | 33.6 | 29.2 | 1.15× |
| StackBuilderCopy, decimal | 34.5 | 30.8 | 1.12× |

The same benchmarks on binary numbers, which use no decimal code, showed no pattern.

### A running server

**Data.** 1 million documents, each with a price (2 decimal places), a quantity (3 places)
and a rate (6 places), all decimal128, plus a price and quantity in binary for the controls.
For example:

```js
{ _id: 12345, g: 345,
  a: NumberDecimal("48213.07"),   // price
  b: NumberDecimal("61.204"),     // quantity
  r: NumberDecimal("0.031877"),   // rate
  x: 48213.07, y: 61.204 }        // price and quantity in binary
```

**Method.**
- Both servers started from the same data files, with the data already in memory.
- Each query ran once to warm up, then 7 times. The table shows the middle (median) time.
- The servers took turns (Intel, this, Intel, this), and the table averages the two turns.
  The two turns agreed within 3%,
  except `sqrt` with Intel's library (4%).
- The client, written in Python, ran on the same machine.
- Times are wall-clock milliseconds for the whole query: sending it, the server's work, and
  receiving and decoding the answer. Each query reads all 1 million documents on one thread.

| Query (every document) | Intel | this | speedup |
|---|--:|--:|--:|
| `pow(1 + rate, 12)` | 789 | 266 | 3.0× |
| Compound interest, `price × (1 + rate/12)^360` | 995 | 424 | 2.3× |
| `exp(100 × rate)` | 467 | 294 | 1.6× |
| `ln` of price | 433 | 298 | 1.5× |
| `log10` of price | 446 | 305 | 1.5× |
| price / quantity | 254 | 192 | 1.3× |
| `sqrt` of price | 292 | 230 | 1.3× |
| Invoice line, `(price × quantity + price × rate) × (1 − rate)` | 499 | 398 | 1.3× |
| price × quantity + price | 288 | 242 | 1.2× |
| `trunc(price / quantity) + mod(price, quantity)` | 479 | 406 | 1.2× |
| Convert price / quantity to binary (`toDouble`) | 511 | 434 | 1.2× |
| Keep documents where price × quantity > 50,000 | 196 | 169 | 1.2× |
| `round(price × rate, 2)` | 297 | 260 | 1.1× |
| Sum of prices | 113 | 104 | 1.1× |
| Average price, in 1,000 groups | 150 | 140 | 1.1× |
| Convert price × rate to text | 652 | 604 | 1.1× |
| Sort by price, top 10 | 218 | 214 | 1.0× |
| Build an index on price | 676 | 669 | 1.0× |
| 2,000 range counts using that index | 342 | 337 | 1.0× |
| `sin` of rate | 382 | 10,881 | 29 times as long |
| *Control: sum of binary prices* | *91* | *92* | *1.0×* |
| *Control: x × y + x, in binary* | *205* | *206* | *1.0×* |

For example, the sum of prices is this query:

```js
db.t.aggregate([ { $group: { _id: null, v: { $sum: "$a" } } } ])
```

### Reading the results

The times are for whole queries, so MongoDB's own work is included on both sides. The sum
of prices shows how much. Per document, it took 113 nanoseconds with Intel's library and
104 with this one. The same sum on binary numbers took 91, with no decimal code at all. So
the decimal part was about 22 nanoseconds with Intel's library and 13 with this one, and the
rest was MongoDB reading the document and running the query.

The more decimal work a query does per document, the larger the gain. A sum does one
addition per document. The invoice line does five operations, and compound interest raises
a number to the power 360. Sorting and indexes compare numbers but do little arithmetic, so
they gain almost nothing.

`sin` is the one loss. This library's trigonometric functions aim for accuracy and small
size, not speed (see `WHITEPAPER.md`, section 5). Programs that rely on trigonometry should
normally use binary floating point.

## 6. What this does not show

- **One machine.** Everything ran on an Apple M3 Pro under macOS. MongoDB mostly runs on
  Linux, often on x86-64 processors, and those were not tested.
- **Data in memory.** Reading from disk would add the same time to both servers, so the
  percentages would be smaller.
- **A chosen set of queries.** They were written for this test, to cover decimal arithmetic,
  math functions, sorting, conversion and indexes. They are not taken from a real workload.
- **Conversions.** The index-key flag from section 2 matched in every test here. A large
  random comparison of the conversion functions with Intel's version 2.0 Update 1, values
  and flags both, has not been done yet.

## 7. How to repeat it

The scripts that build MongoDB both ways, run the tests and time the server are not yet in
a repository. This repository is private for now.
