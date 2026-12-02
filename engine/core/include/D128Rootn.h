// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ROOTN_H
#define DECIMAL128C_CORE_D128ROOTN_H

// IEEE 754-2019 Section 9.2 rootn(x, n) = x^(1/n) for integer n != 0. When |n| is a
// power of two, take sqrt repeatedly (then the reciprocal for n < 0): in D48 with one
// final round when that is two or more steps, as single D128 operations for n = 2 and
// n = +-1. Otherwise 10^(log10|x| / n) in D48, rounded once with the result's sign
// (rootnGeneral_d48). Correctly rounded except in the documented 1-ulp gap near 1 in
// directed modes (CrossPlatformArchitecture.md Section 12, "Transcendental Accuracy").

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 rootn(x, n) = x^(1/n) for integer n != 0.
// Correctly rounded, except within the documented 1-ulp gap
// (CrossPlatformArchitecture.md, "Transcendental accuracy").
D128 d128_rootn_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull);
D128 d128_rootn_tte(D128 x, int n);
D128 d128_rootn_rnd(D128 x, int n, Round rnd);
D128 d128_rootn_ctx(D128 x, int n, Context *ctx);

#endif
