// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128POW_H
#define DECIMAL128C_CORE_D128POW_H

// IEEE 754-2019 Section 9.2 pow(x, y): x raised to a decimal power. Integer exponents
// in int32_t delegate to d128_pown; a larger integer y keeps x's sign iff y is odd
// (powHugeIntegerY). The finite-nonzero transcendental core computes
// x^y = exp10(y * log10(x)) entirely in the 48-digit D48 intermediate (a single final
// round), with an integer exactness test for results that are exact decimals; an exact
// result takes the GDAS preferred exponent floor(y * Q(x)), an inexact one keeps all 34
// digits (IEEE 754-2019 Section 5.2). Correctly rounded except in the documented 1-ulp
// gap for results very close to 1 in directed modes (CrossPlatformArchitecture.md
// Section 12, "Transcendental Accuracy").

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 pow(x, y): x raised to a decimal power. An integer
// y delegates to pown (or, beyond 32 bits, to powHugeIntegerY); the
// finite-nonzero core computes x^y = 10^(y * log10(x)) in D48 with one final
// rounding, then applies the GDAS preferred exponent floor(y * Q(x)).
// Correctly rounded, except within the documented 1-ulp gap
// (CrossPlatformArchitecture.md, "Transcendental accuracy").
D128 d128_pow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_pow_tte(D128 x, D128 y);
D128 d128_pow_rnd(D128 x, D128 y, Round rnd);
D128 d128_pow_ctx(D128 x, D128 y, Context *ctx);

// True iff x is an exact integer (a finite value with no fractional part).
bool d128_isExactIntegral(D128 x);

// x^y when it is exactly a decimal128 value, for finite x > 0 and y not an integer; false otherwise.
bool d128_powExact_ctx(D128 x, D128 y, Context *ctx, D128 *out);

#endif
