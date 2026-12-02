// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128POWN_H
#define DECIMAL128C_CORE_D128POWN_H

// IEEE 754-2019 Section 9.2 pown(x, n): x raised to a signed integer power.
// Left-to-right binary exponentiation in the 48-digit D48 domain with a single final
// round (n >= 3 and n <= -2; n <= -2 first tries the exact 2^a / 5^b rule), exact fast
// paths for n in {0, +-1, 2} and |x| in {1, 10}, plus the special classes (zero /
// infinity / NaN). For |n| > 2^31 the result comes from pown_largeN's log route, whose
// error does not grow with n (PownLargeNWorkOrder.md). Correctly rounded except in the
// documented 1-ulp gap for bases very close to 1 in directed modes
// (CrossPlatformArchitecture.md Section 12, "Transcendental Accuracy").

#include <stdbool.h>
#include <stdint.h>

#include "Context.h"
#include "D128.h"
#include "D48.h"
#include "Round.h"
#include "U128.h"

// IEEE 754-2019 Section 9.2 pown(x, n): x raised to a signed integer power.
// Correctly rounded, except within the documented 1-ulp gap
// (CrossPlatformArchitecture.md, "Transcendental accuracy").
D128 d128_pown_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull);
D128 d128_pown_tte(D128 x, int n);
D128 d128_pown_rnd(D128 x, int n, Round rnd);
D128 d128_pown_ctx(D128 x, int n, Context *ctx);

// pown's D48-base bodies and coefficient-form exact rules, shared with compound
// (CompoundD48OnePlusXWorkOrder.md CX-2; Swift Core/D128Pown.swift).

// Left-to-right binary exponentiation m^n (n >= 1) in the 48-digit D48 domain.
// Stops at the first guard-band crossing and returns that value: the caller
// tests d48_qExp against POWN_QEXP_OVER / POWN_QEXP_UNDER.
D48 pown_d48Ladder(D48 m, int64_t n);

// m^n for n >= 2 over D48, rounded once into decimal128. `exact`: the true power
// is exact in decimal128 (pown_positiveExactCoeff), else Inexact is forced.
D128 pown_d48Positive(D48 m, int64_t n, bool exact, Round rounding, Context *ctxnull);

// 1/m^absPow (absPow >= 1) over D48, rounded once; the caller has already run the
// exact rule, so the result is inexact.
D128 pown_d48Negative(D48 m, int64_t absPow, Round rounding, Context *ctxnull);

// +-1 carrying quantum exponent qExp (in [-33, 0]); coefficient is 10^(-qExp).
// Shared with pow's huge-integer-y branch (PowHugeIntegerExponentWorkOrder.md HY-4).
D128 d128_oneWithQExp(bool sign, int qExp);

// pownPositiveExact on a coefficient: c^n has at most 34 significant digits.
bool pown_positiveExactCoeff(U128 c, int64_t n);

// pownNegativeExact on a value c*10^qExp with sign `xSign` (m >= 1); an exact
// result takes the exponent nearest -m*`preferredBaseQExp` (the base's quantum
// exponent before any trailing zeros were stripped).
bool pown_negativeExactCoeff(bool xSign, U128 c, int qExp, int preferredBaseQExp, int64_t m,
                             Round rounding, Context *ctxnull, D128 *out);

// log1p(eps) by its series in D48, for |eps| < 10^-5 (shared with log1p).
D48 d48_log1pSeries(D48 eps);

#endif
