// SPDX-License-Identifier: MIT
#include "D128ExpD48.h"

#include "D128LogD48.h"         // d48_fromD128, d48_padeEval
#include "D48AddSub.h"          // d48_subtract
#include "D48Div.h"             // d48_divide
#include "D48ExpConstants.h"    // padeExp/Exp10 weights, D48_EIGHT, U320_LN10_WIDE_COEFF, LN10_WIDE_QEXP
#include "D48Fma.h"             // d48_addWide
#include "D48LogConstants.h"    // D48_LN10
#include "D48Decide.h"          // d48_ambiguous, d48_forceInexact, d48_onePlusTiny, TINY_SCI_EXP
#include "D48RoundToIntegral.h" // d48_roundToIntegralTiesToAway, d48_toLongOrMin
#include "Finalize.h"           // finalize_128/256_ctxnull, finalizeOverflow/UnderflowFullySwamped
#include "U320Mul.h"            // mul_320_320x64

Scaled expScaled_d48(D128 x) {
    D48 xd = d48_fromD128(x, d128_signFlag(x));

    // Range reduction: n = round(x/ln10), r = x - n*ln10 (ln10 at 90 digits).
    D48 nDec = d48_roundToIntegralTiesToAway(d48_divide(xd, D48_LN10));
    int n = (int)d48_toLongOrMin(nDec);
    D48 r = xd;
    if (n != 0) {
        // n*ln10 < 10^96 for |n| <= 4.4e5; r = x - n*ln10 via the wide signed add.
        int64_t nMag = (n < 0) ? -(int64_t)n : (int64_t)n;
        U320 nLn10 = mul_320_320x64(U320_LN10_WIDE_COEFF, nMag);
        r = d48_addWide(d48_signFlag(xd), d48_qExp(xd), d48_u320(xd), n > 0, LN10_WIDE_QEXP, nLn10);
    }

    // exp(r) = exp(r/8)^8 -- three squarings.
    D48 rPrime = d48_divide(r, D48_EIGHT);
    D48 e = d48_padeEval(rPrime, padeExpPWeights, PADE_EXP_COUNT, padeExpQWeights, PADE_EXP_COUNT);
    e = d48_square(e);
    e = d48_square(e);
    e = d48_square(e);
    Scaled out = {.z = e, .n = n};
    return out;
}

Scaled exp10Scaled_d48(D48 xd) {
    D48 nDec = d48_roundToIntegralTiesToAway(xd);
    int nLong = (int)d48_toLongOrMin(nDec);
    D48 r = d48_subtract(xd, nDec);
    D48 rPrime = d48_divide(r, D48_EIGHT);
    D48 z = d48_padeEval(rPrime, padeExp10PWeights, PADE_EXP_COUNT, padeExp10QWeights, PADE_EXP_COUNT);
    z = d48_square(z);
    z = d48_square(z);
    z = d48_square(z);
    Scaled out = {.z = z, .n = nLong};
    return out;
}

// MARK: - Rounding into D128

const U320 E_EXP_D48 = {.dw0 = 10000, .dw1 = 0, .dw2 = 0, .dw3 = 0, .dw4 = 0};

D128 finalizeScaled(bool sign, D48 e, int n, Round rounding, Context *ctxnull) {
    U256 c = {.dw0 = e.coeffDw0, .dw1 = e.coeffDw1, .dw2 = e.coeffDw2, .dw3 = 0};
    D128 result = finalize_256_ctxnull(sign, d48_qExp(e) + n, c, RESIDUE_EXACT, rounding, ctxnull);
    return d48_forceInexact(result, ctxnull);
}

bool ambiguousScaled(Scaled s, U320 e) { return d48_ambiguous(d48_u320(s.z), d48_qExp(s.z) + s.n, e); }

bool exp10Trivial(bool sign, D48 xd, Round rounding, Context *ctxnull, D128 *out) {
    int64_t l = d48_toLongOrMin(xd);
    if (l != INT64_MIN) {
        if (l > 6144) { *out = finalizeOverflow_ctxnull(sign, rounding, ctxnull); return true; }
        if (l < -6176) { *out = finalizeUnderflowFullySwamped(sign, rounding, ctxnull); return true; }
        *out = finalize_128_ctxnull(sign, (int)l, fromLoHi_128_64x64(1, 0), RESIDUE_EXACT, rounding, ctxnull);
        return true;
    }
    int64_t nLong = d48_toLongOrMin(d48_roundToIntegralTiesToAway(xd));
    if (nLong == INT64_MIN) {
        if (d48_signFlag(xd)) { *out = finalizeUnderflowFullySwamped(sign, rounding, ctxnull); return true; }
        *out = finalizeOverflow_ctxnull(sign, rounding, ctxnull);
        return true;
    }
    if (nLong > 6200) {
        *out = finalizeOverflow_ctxnull(sign, rounding, ctxnull);
        return true;
    }
    if (nLong < -6200) {
        *out = finalizeUnderflowFullySwamped(sign, rounding, ctxnull);
        return true;
    }
    return false;
}

D128 expImplFNZ_d48(D128 x, Round rounding, Context *ctxnull) {
    // |x| >= 10^6: exp certainly overflows (x > 0) or underflows to 0 (x < 0).
    if (d128_sciExp(x) >= 6) {
        return (d128_signFlag(x)) ? finalizeUnderflowFullySwamped(false, rounding, ctxnull)
                                  : finalizeOverflow_ctxnull(false, rounding, ctxnull);
    }
    Scaled s = expScaled_d48(x);
    if (ambiguousScaled(s, E_EXP_D48) && (d128_sciExp(x) < TINY_SCI_EXP)) {
        return d48_forceInexact(d48_onePlusTiny(!d128_signFlag(x), rounding, ctxnull), ctxnull);
    }
    return finalizeScaled(false, s.z, s.n, rounding, ctxnull);
}

D128 d128_exp10_from_d48(D48 xd, Round rounding, Context *ctxnull) {
    D128 t;
    if (exp10Trivial(false, xd, rounding, ctxnull, &t)) { return t; }
    Scaled s = exp10Scaled_d48(xd);
    return finalizeScaled(false, s.z, s.n, rounding, ctxnull);
}

// exp10(x) for a finite non-zero x; the tiny rule as for exp, on u = x*ln10.
D128 exp10ImplFNZ_d48(D128 x, Round rounding, Context *ctxnull) {
    D48 xd = d48_fromD128(x, d128_signFlag(x));
    D128 t;
    if (exp10Trivial(false, xd, rounding, ctxnull, &t)) { return t; }
    Scaled s = exp10Scaled_d48(xd);
    if (ambiguousScaled(s, E_EXP_D48) && (d128_sciExp(x) < TINY_SCI_EXP - 1)) {
        return d48_forceInexact(d48_onePlusTiny(!d128_signFlag(x), rounding, ctxnull), ctxnull);
    }
    return finalizeScaled(false, s.z, s.n, rounding, ctxnull);
}
