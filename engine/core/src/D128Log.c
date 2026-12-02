// SPDX-License-Identifier: MIT
#include "D128Log.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h" // d128_digitLen
#include "D128LogD48.h"         // d48_fromD128, d48_logMagnitude
#include "D48Decide.h"          // finalizeD48_ctxnull, d48_forceInexact
#include "PrimitiveTables.h"    // cmp_int_128x128_pow10
#include "Verify.h"
#include "Round05Up.h"

static D128 logDispatch(D128 x, bool isLog10, Round rounding, Context *ctxnull);
static D128 logImplFNZ(D128 x, bool isLog10, Round rounding, Context *ctxnull);

// Natural log and base-10 log. The finite non-zero magnitude is computed in the
// 48-digit D48 domain (D128LogD48.c), then rounded once into D128 with the
// caller's rounding. Correctly rounded except in the documented 1-ulp gap for
// arguments very close to 1 in directed modes (CrossPlatformArchitecture.md
// §12, "Transcendental Accuracy").

D128 d128_ln_tte(D128 x) { return d128_ln_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_ln_rnd(D128 x, Round rnd) { return d128_ln_rnd_ctxnull(x, rnd, NULL); }
D128 d128_ln_ctx(D128 x, Context *ctx) { return d128_ln_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_ln_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_ln_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logDispatch(x, false, rounding, ctxnull);
}
D128 d128_log10_tte(D128 x) { return d128_log10_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log10_rnd(D128 x, Round rnd) { return d128_log10_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log10_ctx(D128 x, Context *ctx) { return d128_log10_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log10_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logDispatch(x, true, rounding, ctxnull);
}

// The IEEE 754-2019 Section 9.2 special cases of log and log10 (zero,
// negative, NaN, infinity, and log10 of an exact power of ten); any other
// finite x goes to logImplFNZ.
static D128 logDispatch(D128 x, bool isLog10, Round rounding, Context *ctxnull) {
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) {
            return ctxSignalDivByZero_ctxnull(ctxnull, true); // log(+-0) = -inf
        }
        if (d128_signFlag(x)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0);
        }
        if (isLog10 && isExactPowerOf10(x)) {
            return d128_fromInt64(d128_sciExp(x)); // log10(10^n) = n exactly
        }
        return logImplFNZ(x, isLog10, rounding, ctxnull);
    }
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0);
    }
    return D128_POS_INFINITY; // log(+inf) = +inf
}

// The D48 magnitude (D128LogD48), rounded once into D128.
static D128 logImplFNZ(D128 x, bool isLog10, Round rounding, Context *ctxnull) {
    D48 r = d48_logMagnitude(d48_fromD128(x, false), isLog10);
    D128 result = finalizeD48_ctxnull(r, rounding, ctxnull);

    // A non-zero ln/log10 of a finite value is irrational -- always INEXACT. The
    // final round usually sets it, but when the 48-digit value lands on an
    // exact-looking value the round sees no residue, so force the flag. (r == 0
    // is the lone exact case, ln(1) = 0; log10 exacts are power-of-10
    // fast-pathed in logDispatch.) ln / log10 have no exact rule beyond those,
    // so they don't run the boundary test: a result near a rounding boundary is
    // rounded as is (the documented 1-ulp gap near 1).
    if (d48_isZero(r)) {
        return result;
    }
    return d48_forceInexact(result, ctxnull);
}

// True iff x is exactly an integer power of ten (1 * 10^n) -- the log10 fast path.
bool isExactPowerOf10(D128 x) {
    int digitLen = d128_digitLen(x);
    U128 c = d128_u128(x);
    return cmp_int_128x128_pow10(c.dw0, c.dw1, digitLen - 1) == 0;
}
