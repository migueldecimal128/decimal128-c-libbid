// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128EXP_H
#define DECIMAL128C_CORE_D128EXP_H

// exp(x) = e^x and exp10(x) = 10^x. The finite non-zero magnitude is computed in the
// 48-digit D48 domain (D128ExpD48: range reduction, a [12/12] Pade approximation,
// three squarings), then rounded once into D128 with the caller's rounding. A
// non-special exp/exp10 result is irrational, hence always INEXACT. Correctly rounded
// except in the documented 1-ulp gap for arguments very close to 0 in directed modes
// (CrossPlatformArchitecture.md Section 12, "Transcendental Accuracy").

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 exp(x) = e^x. The finite nonzero magnitude is
// computed in the 48-digit D48 domain (range reduction, a [12/12] Pade
// approximant, three squarings), then rounded once with the caller's rounding.
// A non-special result is irrational, hence always inexact. Correctly rounded,
// except within the documented 1-ulp gap (CrossPlatformArchitecture.md,
// "Transcendental accuracy").
D128 d128_exp_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp_tte(D128 x);
D128 d128_exp_rnd(D128 x, Round rnd);
D128 d128_exp_ctx(D128 x, Context *ctx);

D128 d128_exp10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_exp10_tte(D128 x);
D128 d128_exp10_rnd(D128 x, Round rnd);
D128 d128_exp10_ctx(D128 x, Context *ctx);

#endif
