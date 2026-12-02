// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128LOGBSCALEB_H
#define DECIMAL128C_CORE_D128LOGBSCALEB_H

#include <stdbool.h>
#include <stdint.h>

#include "Context.h"
#include "D128.h"

// IEEE 754-2019 Section 5.3.3 logB and scaleB, Section 5.7.3 sameQuantum, the
// quantum-exponent query, and Section 5.3.2 quantize. logB(x) returns the adjusted
// (scientific) exponent of x as a D128 and signals divisionByZero on a zero; scaleB(x,
// n) returns x * 10^n. quantize is the one operation here with the _tte / _rnd / _ctx
// / _rnd_ctxnull ladder.

// Returns `logB(x)` -- the adjusted (scientific) exponent as a `D128`,
// following IEEE 754-2019 Section 5.3.3.
//
// | Input           | Result                                    |
// |-----------------|-------------------------------------------|
// | finite non-zero | `D128.from(sciExp)`                 |
// | +/-0              | -inf, signals `divisionByZero`              |
// | +/-inf              | +inf                                        |
// | qNaN            | NaN (propagates, no flag)                 |
// | sNaN            | NaN, signals `invalidOperation`           |
D128 d128_logB_ctxnull(D128 x, Context *ctxnull);

// Returns `x * 10^pow10Delta`, rounded as needed within `ctx`.
//
// Equivalent to IEEE 754-2019 Section 5.3.3 `scaleB`.
//
// Infinities pass through unchanged; sNaNs signal `invalid_operation`.
D128 d128_scaleB_ctxnull(D128 x, int pow10Delta, Context *ctxnull);

// Returns `true` if `x` and `other` share the same *quantum* (same
// encoded exponent `qExp`), per IEEE 754-2019 Section 5.7.3.
//
// Two values have the same quantum when their exponents are identical
// after encoding, regardless of whether their numerical values are
// equal. For non-finite values: two infinities share a quantum; a NaN
// shares a quantum only with another NaN.
bool d128_isSameQuantum(D128 x, D128 other);

// The quantum (encoded exponent) of a finite x. A non-finite x signals
// invalidOperation and returns the minimum integer as a sentinel.
int64_t d128_quantumInt_ctxnull(D128 x, Context *ctxnull);

// quantize(x, y): x rescaled to the quantum (encoded exponent) of y, keeping
// x's sign (IEEE 754-2019 Section 5.3.2). The general body.
D128 d128_quantize_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_quantize_tte(D128 x, D128 y);
D128 d128_quantize_rnd(D128 x, D128 y, Round rnd);
D128 d128_quantize_ctx(D128 x, D128 y, Context *ctx);

#endif
