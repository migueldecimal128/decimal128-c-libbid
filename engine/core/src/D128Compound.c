// SPDX-License-Identifier: MIT
#include "D128Compound.h"

#include <stddef.h> // NULL

#include "D128ArithAdd.h"         // d128_add_rnd_ctxnull
#include "D128LogD48.h"           // d48_fromD128
#include "D128Pown.h"             // d128_pown_rnd_ctxnull, pown_d48Positive/Negative, pown_*ExactCoeff
#include "D48.h"                  // D48, accessors, d48_fromInt32, D48_DIGITS
#include "D48AddSub.h"            // d48_add, d48_subtract
#include "DivPow10RecipMul320.h"  // divPow10_q320res_320_recipmul_1
#include "InvalidCause.h"
#include "U128Arith.h"            // fromLoHi_128_64x64
#include "U320.h"                 // add/sub_320_320x320, u320_fromDw0
#include "U320Mul.h"              // mulPow10_320
#include "U320Pow10.h"            // digitLen_320
#include "Verify.h"
#include "Round05Up.h"

static const D48 D48_COMPOUND_ONE = {.coeffDw0 = 1, .coeffDw1 = 0, .coeffDw2 = 0, .qExpAndSignBit = 0};

static const D128 D128_COMPOUND_ONE = {.ubdLo64 = 1, .ubdHi64 = 0};

static int64_t imin(int64_t a, int64_t b) { return (a < b) ? a : b; }
static int64_t imax(int64_t a, int64_t b) { return (a > b) ? a : b; }

// IEEE 754-2019 §9.2 compound(x, n) = (1+x)^n, ported from the Swift reference
// (D128Compound.swift): form t = 1+x, reject x < -1, then raise t to the n --
// never from a t rounded to 34 digits, whose error the power multiplies by |n|
// (CompoundD48OnePlusXWorkOrder.md). Three cases by the digit span of 1 + x:
//   - at most 34 digits: t is an exact D128, so the D128 add and pown are already
//     correctly rounded (the fast path, and the common case for rates);
//   - 35..48 digits: t is exact in D48;
//   - more than 48: t is 1 + x rounded to odd at 48 digits, which keeps the side
//     of the dropped part for the final rounding in the directed modes.
// Past the fast path, t^n runs on pown's D48 bodies (n = 2 and n = -1 included,
// CX-3) and is rounded once; n = 1 is the single D128 add. x = -1 (t = 0) and the
// special classes are handled directly; a zero result carries the preferred
// exponent floor(n*min(0, Q(x))).

static D128 compoundFNZ(D128 x, int n, Round rounding, Context *ctxnull);
static D128 compoundMinusOne(D128 x, int n, Context *ctxnull);
static D128 compoundZeroResult(D128 x, int n, D128 result);
static D128 compoundPowerD48(D48 t, bool tExact, int n, Round rounding, Context *ctxnull);
static int compoundOnePlusXSpan(D128 x);
static D48 compoundRoundToOdd(D128 x, D48 t48);
static D48 compoundStripToU128(D48 t);

D128 d128_compound_tte(D128 x, int n) { return d128_compound_rnd_ctxnull(x, n, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_compound_rnd(D128 x, int n, Round rnd) { return d128_compound_rnd_ctxnull(x, n, rnd, NULL); }

D128 d128_compound_ctx(D128 x, int n, Context *ctx) { return d128_compound_rnd_ctxnull(x, n, ctx->round, ctx); }

D128 d128_compound_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_compound_rnd_ctxnull(x, n, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) {
            return d128_fromInt64(1); // (1 +- 0)^n = 1
        }
        return compoundFNZ(x, n, rounding, ctxnull);
    }
    if (d128_isNAN(x)) {
        // compound(x, 0) is 1 for a quiet NaN (IEEE 754-2019 §9.2).
        if (n == 0 && d128_isQNAN(x)) {
            return d128_fromInt64(1);
        }
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_COMPOUND_X_LT_NEG_ONE, D128_QNAN0); // -inf < -1
    }
    if (n > 0) { return D128_POS_INFINITY; } // (1 + inf)^(n>0) = +inf
    if (n == 0) { return d128_fromInt64(1); }  // compound(+inf, 0) = 1
    return d128_zero(false, 0);              // n < 0 -> +0
}

static D128 compoundFNZ(D128 x, int n, Round rounding, Context *ctxnull) {
    int span = compoundOnePlusXSpan(x);
    if (span <= 34) {
        // 1 + x is an exact D128: the add below never rounds.
        D128 t = d128_add_rnd_ctxnull(D128_COMPOUND_ONE, x, rounding, ctxnull);
        if (d128_signFlag(t) && !d128_isZER(t)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_COMPOUND_X_LT_NEG_ONE, D128_QNAN0); // x < -1
        }
        if (n == 0) { return d128_fromInt64(1); }
        if (d128_isZER(t)) { return compoundMinusOne(x, n, ctxnull); }
        return compoundZeroResult(x, n, d128_pown_rnd_ctxnull(t, n, rounding, ctxnull));
    }
    // t = 1 + x in D48. Rounding to 48 digits never changes the sign or makes a
    // non-zero sum zero, so the sign and zero tests below are exact.
    D48 t = d48_add(D48_COMPOUND_ONE, d48_fromD128(x, d128_signFlag(x)));
    if (d48_signFlag(t) && !d48_isZero(t)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_COMPOUND_X_LT_NEG_ONE, D128_QNAN0); // x < -1
    }
    if (n == 0) { return d128_fromInt64(1); }
    if (d48_isZero(t)) { return compoundMinusOne(x, n, ctxnull); }
    if (n == 1) {
        return d128_add_rnd_ctxnull(D128_COMPOUND_ONE, x, rounding, ctxnull); // one rounding already
    }
    if (span > D48_DIGITS) {
        t = compoundRoundToOdd(x, t);
    }
    return compoundZeroResult(x, n, compoundPowerD48(t, span <= D48_DIGITS, n, rounding, ctxnull));
}

// x = -1 exactly (n != 0): +inf with divideByZero for n < 0, else +0 with the
// preferred exponent floor(n*min(0, Q(x))).
static D128 compoundMinusOne(D128 x, int n, Context *ctxnull) {
    if (n < 0) {
        return ctxSignalDivByZero_ctxnull(ctxnull, false); // +inf
    }
    int nCapped = (int)imin(n, 10000); // keep the product inside int
    return d128_zero(false, nCapped * (int)imin(0, d128_qExp(x)));
}

// A zero power takes the preferred exponent floor(|n|*min(0, Q(x))).
static D128 compoundZeroResult(D128 x, int n, D128 result) {
    if (d128_isZER(result)) {
        // |n| capped so the product stays in range; Q(x) <= -1 already gives <= -10^4.
        int64_t absN = imin((n < 0) ? -(int64_t)n : (int64_t)n, 10000);
        int qPreferred = (int)imax(imin(absN * imin(0, d128_qExp(x)), 6111), -6176);
        return d128_zero(false, qPreferred);
    }
    return result;
}

// t^n (n not in {0, 1}) for t = 1 + x > 0 held in D48, rounded once into
// decimal128. `tExact`: t is 1 + x exactly (else it is rounded to odd and the
// result inexact).
static D128 compoundPowerD48(D48 t, bool tExact, int n, Round rounding, Context *ctxnull) {
    // The exact rules need t exact and its stripped coefficient in a U128.
    D48 s = t;
    bool rulesApply = false;
    if (tExact) {
        s = compoundStripToU128(t);
        rulesApply = (s.coeffDw2 == 0);
    }
    if (n > 0) {
        bool exact = rulesApply && pown_positiveExactCoeff(fromLoHi_128_64x64(s.coeffDw0, s.coeffDw1), n);
        return pown_d48Positive(t, n, exact, rounding, ctxnull);
    }
    int64_t absPow = -(int64_t)n; // INT_MIN safe
    if (rulesApply) {
        // The preferred exponent is -absPow*Q(t), from t before stripping.
        D128 exact;
        if (pown_negativeExactCoeff(false, fromLoHi_128_64x64(s.coeffDw0, s.coeffDw1), d48_qExp(s), d48_qExp(t), absPow, rounding, ctxnull, &exact)) {
            return exact;
        }
    }
    return pown_d48Negative(t, absPow, rounding, ctxnull);
}

// The digit span of 1 + x: from 10^max(sciExp(x), 0) down to 10^min(qExp(x), 0).
// A span of at most k means 1 + x is exact in k digits. Over 48 it is not exact:
// that needs |x| < 10^-14 or x >= 10^48, where nothing cancels. (Cancellation only
// shortens span-35 sums, x in (-1, -0.1] with qExp -34; they take the D48 path.)
static int compoundOnePlusXSpan(D128 x) {
    return (int)(imax(d128_sciExp(x), 0) - imin(d128_qExp(x), 0) + 1);
}

// 1 + x rounded to odd at 48 digits, from t = 1 + x rounded ties-to-even (span >
// 48). Round-to-odd truncates and, if anything was dropped, makes the last digit
// odd: of the two 48-digit neighbours of 1 + x exactly one is odd, and t is one
// of them. If t is even, step one unit toward 1 + x. The side comes from the
// residual r = (1 + x) - t, whose inner difference is exact in D48: span > 48
// means x >= 10^48 (t - x is a few units of t's last digit) or |x| < 10^-14
// (t - 1 has at most 34 digits); the outer one only needs its sign, which
// rounding keeps.
static D48 compoundRoundToOdd(D128 x, D48 t48) {
    D48 one = D48_COMPOUND_ONE;
    D48 x48 = d48_fromD128(x, d128_signFlag(x));
    D48 r = (d128_sciExp(x) >= D48_DIGITS)
        ? d48_subtract(one, d48_subtract(t48, x48))
        : d48_subtract(x48, d48_subtract(t48, one));
    if (d48_isZero(r)) { return t48; } // 1 + x was exact after all
    // Put t on the 48-digit grid so a unit is its last digit.
    U320 c = d48_u320(t48);
    int q = d48_qExp(t48);
    int len = digitLen_320(c);
    if (len < D48_DIGITS) {
        c = mulPow10_320(c, D48_DIGITS - len);
        q -= D48_DIGITS - len;
    }
    if ((c.dw0 & 1) == 0) {
        // t is even: 999...9 is odd, so a step up never reaches 49 digits.
        c = (d48_signFlag(r)) ? sub_320_320x320(c, u320_fromDw0(1)) : add_320_320x320(c, u320_fromDw0(1));
    }
    return d48_fromSignQExp_64x64x64(false, q, c.dw0, c.dw1, c.dw2);
}

// t with trailing zeros stripped while its coefficient needs the third limb.
// A stripped coefficient >= 2^128 satisfies neither exact rule for t = 1 + x
// with a 34-digit x: c'^n < 10^34 fails outright, and c' = 5^b >= 2^128 (b = 56,
// m = 2) would need x to span at least 39 digits.
static D48 compoundStripToU128(D48 t) {
    U320 c = d48_u320(t);
    int q = d48_qExp(t);
    while (c.dw2 != 0) {
        Quot320Residue qr = divPow10_q320res_320_recipmul_1(c);
        if (qr.residue != RESIDUE_EXACT) { break; }
        c = quot320Residue_quot(qr);
        q += 1;
    }
    return d48_fromSignQExp_64x64x64(false, q, c.dw0, c.dw1, c.dw2);
}