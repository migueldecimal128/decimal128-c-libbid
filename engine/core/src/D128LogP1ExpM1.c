// SPDX-License-Identifier: MIT
#include "D128LogP1ExpM1.h"

#include "D128Pown.h" // d48_log1pSeries

#include <stddef.h> // NULL
#include <stdlib.h> // llabs

#include "D128ArithCompare.h"     // cmpMagFnzFnz
#include "D128ExpD48.h"           // Scaled, expScaled_d48, exp10Scaled_d48, E_EXP_D48
#include "D128Log.h"              // isExactPowerOf10
#include "D128LogD48.h"           // d48_fromD128, d48_logMagnitude
#include "D128Pow.h"              // d128_isExactIntegral
#include "D48.h"                  // D48, accessors, d48_multiply, d48_fromInt32
#include "D48AddSub.h"            // d48_add, d48_subtract
#include "D48Compare.h"           // d48_cmpMag
#include "D48Decide.h"            // d48_ambiguous48, d48_nudge_320, d48_forceInexact, TINY_SCI_EXP
#include "D48Div.h"               // d48_divide
#include "D48ExpConstants.h"      // D48_EXPM1_WEIGHTS
#include "D48Fma.h"               // d48_fma
#include "D48LogConstants.h"      // D48_ONE, D48_LN10, D48_LN_TABLE, D48_LOG1P_WEIGHTS
#include "D48RoundToIntegral.h"   // d48_roundToIntegralTiesToAway, d48_toLongOrMin
#include "DivPow10RecipMul320.h"  // divPow10_q320res_320_recipmul_1
#include "Finalize.h"             // finalizeOverflow_ctxnull
#include "InvalidCause.h"
#include "PrimitiveTables.h"      // pow10U128
#include "U128Arith.h"            // fromLoHi_128_64x64, sub/mul_128_128x128
#include "U128DivRem.h"           // divRem_q128r64_128x64
#include "U320.h"                 // add/sub_320_320x320, u320_fromDw0
#include "U320Mul.h"              // mulPow10_320
#include "Verify.h"
#include "Round05Up.h"

static const D48 D48_EXP10M1_MINUS_ONE = {.coeffDw0 = 50, .coeffDw1 = 0, .coeffDw2 = 0, .qExpAndSignBit = 0};

static const D48 D48_EXP10M1_OVERFLOW = {.coeffDw0 = 6200, .coeffDw1 = 0, .coeffDw2 = 0, .qExpAndSignBit = 0};

static const D128 D128_LOGP1_ONE = {.bidLo64 = 1, .bidHi64 = INT64_C(0x3040000000000000)};

// Log family, L = ln(1 + x): |x| < 10^-5 runs the log1p series on x (exact in
// D48, accurate relative to x however small); otherwise t = 1 + x is formed in
// D48 -- exact for 10^-5 <= |x| < 10^48 -- and d48_logMagnitude(t) sees t - 1 = x
// exactly. log10p1 / log2p1 divide L by ln 10 / ln 2.
// Exp family: |x| < 10^-5 runs the expm1 series (on x*ln10 for exp10m1);
// otherwise the exp / exp10 kernel gives S = e^x / 10^x and r = S - 1 in D48,
// with the ambiguity bound scaled by the digits the subtraction cancels.
// A result near a rounding boundary goes, in order, to the exact rules, the tiny
// rules, then R2 / RN / RP (§3); one none of them decides is rounded as is.

// Ambiguity bounds, in units of the D48 result's 48th digit (§2; Phase 0 maxima:
// series 6, log kernel 570, exp kernel 45 units of S). The +1 is the divide by
// ln 10 / ln 2 (log family).
#define E_SERIES_D48 100
#define E_LOG_D48 10000

// The series / kernel switch: |x| < 10^-5, i.e. sciExp(x) < -5.
#define SERIES_SCI_EXP (-5)

// R2 holds for sciExp(x) < R2_SCI_EXP (Phase 0: valid through -18, fails at -17).
#define R2_SCI_EXP (-17)

// RN holds for sciExp(delta) + k < RN_SCI_EXP (valid through -36, fails at -35).
#define RN_SCI_EXP (-35)

#define LOGP1_BASE_E 0
#define LOGP1_BASE_2 2
#define LOGP1_BASE_10 10

// MARK: - Series

static D128 logP1Dispatch(D128 x, int base, Round rounding, Context *ctxnull);
static D128 expM1NonFinite(D128 x, Context *ctxnull);
static D128 logP1FNZ(D128 x, int base, Round rounding, Context *ctxnull);
static bool logP1ExactPower(D48 t, int base, int *k);
static int ctz128(U128 c);
static int imax(int a, int b) { return (a > b) ? a : b; }
static D128 expM1FNZ(D128 x, Round rounding, Context *ctxnull);
static D128 exp10M1FNZ(D128 x, Round rounding, Context *ctxnull);
static D128 expM1Kernel(Scaled s, bool isExp10m1, D48 xd, Round rounding, Context *ctxnull);
static D128 exp10M1Integer(D128 x, Round rounding, Context *ctxnull);
static bool nearNegativeInteger(D48 xd, Round rounding, Context *ctxnull, D128 *out);
static D128 minusOnePlusTiny(Round rounding, Context *ctxnull);
static D128 nudgeD128(D128 x, bool up, Round rounding, Context *ctxnull);
static bool secondOrder(D128 x, bool isExpm1, Round rounding, Context *ctxnull, D128 *out);

// MARK: - Ladders

D128 d128_lnp1_tte(D128 x) { return d128_lnp1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_lnp1_rnd(D128 x, Round rnd) { return d128_lnp1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_lnp1_ctx(D128 x, Context *ctx) { return d128_lnp1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_lnp1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_lnp1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logP1Dispatch(x, LOGP1_BASE_E, rounding, ctxnull);
}
D128 d128_log2p1_tte(D128 x) { return d128_log2p1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log2p1_rnd(D128 x, Round rnd) { return d128_log2p1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log2p1_ctx(D128 x, Context *ctx) { return d128_log2p1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log2p1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log2p1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logP1Dispatch(x, LOGP1_BASE_2, rounding, ctxnull);
}
D128 d128_log10p1_tte(D128 x) { return d128_log10p1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_log10p1_rnd(D128 x, Round rnd) { return d128_log10p1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_log10p1_ctx(D128 x, Context *ctx) { return d128_log10p1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_log10p1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_log10p1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return logP1Dispatch(x, LOGP1_BASE_10, rounding, ctxnull);
}
D128 d128_expm1_tte(D128 x) { return d128_expm1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_expm1_rnd(D128 x, Round rnd) { return d128_expm1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_expm1_ctx(D128 x, Context *ctx) { return d128_expm1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_expm1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_expm1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) { return x; } // expm1(+-0) = +-0
        return expM1FNZ(x, rounding, ctxnull);
    }
    return expM1NonFinite(x, ctxnull);
}
D128 d128_exp10m1_tte(D128 x) { return d128_exp10m1_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp10m1_rnd(D128 x, Round rnd) { return d128_exp10m1_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp10m1_ctx(D128 x, Context *ctx) { return d128_exp10m1_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp10m1_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp10m1_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) { return x; } // exp10m1(+-0) = +-0
        return exp10M1FNZ(x, rounding, ctxnull);
    }
    return expM1NonFinite(x, ctxnull);
}

// Log family: -1 -> -inf with divideByZero; below -1 (and -inf) -> invalid; +inf -> +inf.
static D128 logP1Dispatch(D128 x, int base, Round rounding, Context *ctxnull) {
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) { return x; }
        if (d128_signFlag(x)) {
            int cmp = cmpMagFnzFnz(x, D128_LOGP1_ONE);
            if (cmp == 0) { return ctxSignalDivByZero_ctxnull(ctxnull, true); }
            if (cmp > 0) { return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0); }
        }
        return logP1FNZ(x, base, rounding, ctxnull);
    }
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_LOG_OF_NEG_NUMBER, D128_QNAN0);
    }
    return D128_POS_INFINITY;
}

// Exp family: +inf -> +inf, -inf -> -1 exactly, NaN propagates.
static D128 expM1NonFinite(D128 x, Context *ctxnull) {
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    return (d128_signFlag(x)) ? d128_fromInt64(-1) : D128_POS_INFINITY;
}

// ln(1 + x) / ln(base) for a finite non-zero x > -1.
static D128 logP1FNZ(D128 x, int base, Round rounding, Context *ctxnull) {
    D48 xd = d48_fromD128(x, d128_signFlag(x));
    bool series = d128_sciExp(x) < SERIES_SCI_EXP;
    D48 t = (series) ? D48_ZERO : d48_add(D48_ONE, xd); // 1 + x, kernel path only
    D48 l = (series) ? d48_log1pSeries(xd) : d48_logMagnitude(t, false);
    if (base == LOGP1_BASE_E) {
        // The kernel path has no rule after it, so (as ln) it skips the test.
        if (series && d48_ambiguous48(l, u320_fromDw0(E_SERIES_D48))) {
            if (d128_sciExp(x) < TINY_SCI_EXP) {
                return nudgeD128(x, false, rounding, ctxnull); // x - x^2/2: x nudged down
            }
            D128 r2;
            if (secondOrder(x, false, rounding, ctxnull, &r2)) { return r2; }
        }
        return d48_forceInexact(finalizeD48_ctxnull(l, rounding, ctxnull), ctxnull);
    }
    D48 r = d48_divide(l, (base == LOGP1_BASE_10) ? D48_LN10 : D48_LN_TABLE[2]);
    // The series path has no rule (x/ln2, x/ln10 are irrational): only the kernel
    // path runs the test.
    if (!series && d48_ambiguous48(r, add_320_320x320(u320_fromDw0(E_LOG_D48), u320_fromDw0(1)))) {
        if (d128_sciExp(x) < 34) {
            // 1 + x is exact (t); every exact case is below 10^34.
            int k;
            if (logP1ExactPower(t, base, &k)) { return d128_fromInt64(k); }
        } else if ((base == LOGP1_BASE_10) && isExactPowerOf10(x)) {
            // RP: log10(10^k + 1) = k + 1/(10^k*ln10) - ...: k nudged up.
            return d48_nudge_320(false, 0, u320_fromDw0(d128_sciExp(x)), true, rounding, ctxnull);
        }
    }
    return d48_forceInexact(finalizeD48_ctxnull(r, rounding, ctxnull), ctxnull);
}

// k if the exact t = 1 + x is base^k (base 2 or 10, k != 0), else false (no result).
static bool logP1ExactPower(D48 t, int base, int *k) {
    U320 c = d48_u320(t);
    int q = d48_qExp(t);
    while (true) {
        Quot320Residue qr = divPow10_q320res_320_recipmul_1(c);
        if (qr.residue != RESIDUE_EXACT) { break; }
        c = quot320Residue_quot(qr);
        q += 1;
    }
    // c' >= 2^128: neither 1, 2^k (k <= 112) nor 5^k (k <= 34)
    if ((c.dw2 | c.dw3 | c.dw4) != 0) { return false; }
    U128 u = fromLoHi_128_64x64(c.dw0, c.dw1);
    if (base == LOGP1_BASE_10) {
        if ((u.dw0 == 1) && (u.dw1 == 0) && (q != 0)) { *k = q; return true; }
        return false;
    }
    if (q == 0) {
        // t = c': a power of two other than 1
        U128 uMinus1 = sub_128_128x128(u.dw0, u.dw1, 1, 0);
        if (!((u.dw0 == 1) && (u.dw1 == 0)) && (((u.dw0 & uMinus1.dw0) | (u.dw1 & uMinus1.dw1)) == 0)) {
            *k = ctz128(u);
            return true;
        }
        return false;
    }
    if ((q > 0) || (q < -34)) { return false; } // c'*10^q has a factor 5; 2^k needs k >= -34
    U128 p = fromLoHi_128_64x64(1, 0);          // t = 2^q = 5^-q * 10^q
    int i = 0;
    while (i < -q) { p = mul_128_128x128(p.dw0, p.dw1, 5, 0); i += 1; } // 5^34 < 2^80
    if ((u.dw0 == p.dw0) && (u.dw1 == p.dw1)) { *k = q; return true; }
    return false;
}

// Trailing zero bits of a nonzero c.
static int ctz128(U128 c) { return (c.dw0 != 0) ? ctz_int_64(c.dw0) : 64 + ctz_int_64(c.dw1); }

// expm1(x) = x*sum x^(k-1)/k!, Horner in D48 (D48_EXPM1_WEIGHTS, 9 terms): 48 digits
// relative to x for |x| < 10^-5.
static D48 d48_expm1Series(D48 x) {
    D48 acc = D48_EXPM1_WEIGHTS[D48_EXPM1_COUNT - 1];
    int k = D48_EXPM1_COUNT - 2;
    while (k >= 0) {
        acc = d48_fma(acc, x, D48_EXPM1_WEIGHTS[k]);
        k -= 1;
    }
    return d48_multiply(acc, x);
}

// e^x - 1 for a finite non-zero x.
static D128 expM1FNZ(D128 x, Round rounding, Context *ctxnull) {
    bool neg = d128_signFlag(x);
    int sci = d128_sciExp(x);
    if (!neg && (sci >= 6)) { return finalizeOverflow_ctxnull(false, rounding, ctxnull); }
    if (neg && (sci >= 2)) { return minusOnePlusTiny(rounding, ctxnull); } // x <= -100: e^x < 10^-43
    if (sci < SERIES_SCI_EXP) {
        D48 r = d48_expm1Series(d48_fromD128(x, neg));
        if (d48_ambiguous48(r, u320_fromDw0(E_SERIES_D48))) {
            if (sci < TINY_SCI_EXP) {
                return nudgeD128(x, true, rounding, ctxnull); // x + x^2/2: x nudged up
            }
            D128 r2;
            if (secondOrder(x, true, rounding, ctxnull, &r2)) { return r2; }
        }
        return d48_forceInexact(finalizeD48_ctxnull(r, rounding, ctxnull), ctxnull);
    }
    return expM1Kernel(expScaled_d48(x), false, D48_ZERO, rounding, ctxnull);
}

// 10^x - 1 for a finite non-zero x.
static D128 exp10M1FNZ(D128 x, Round rounding, Context *ctxnull) {
    if (d128_isExactIntegral(x)) { return exp10M1Integer(x, rounding, ctxnull); }
    bool neg = d128_signFlag(x);
    D48 xd = d48_fromD128(x, neg);
    if (!neg && (d48_cmpMag(xd, D48_EXP10M1_OVERFLOW) > 0)) {
        return finalizeOverflow_ctxnull(false, rounding, ctxnull); // x > 6200
    }
    if (neg && (d48_cmpMag(xd, D48_EXP10M1_MINUS_ONE) > 0)) {
        return minusOnePlusTiny(rounding, ctxnull); // x < -50
    }
    if (d128_sciExp(x) < SERIES_SCI_EXP) {
        // u = x*ln10 is irrational: no rule applies, so no ambiguity test.
        D48 r = d48_expm1Series(d48_multiply(xd, D48_LN10));
        return d48_forceInexact(finalizeD48_ctxnull(r, rounding, ctxnull), ctxnull);
    }
    return expM1Kernel(exp10Scaled_d48(xd), true, xd, rounding, ctxnull);
}

// r = S - 1 for the kernel's S = z*10^n, rounded once. The bound scales with
// the digits the subtraction cancels: E_EXP_D48*10^max(0, sciExp(S) - sciExp(r))
// + 1 units of r's 48th digit. `xd` is exp10m1's argument (for RN), nil for expm1.
static D128 expM1Kernel(Scaled s, bool isExp10m1, D48 xd, Round rounding, Context *ctxnull) {
    D48 bigS = d48_fromSignQExp_64x64x64(false, d48_qExp(s.z) + s.n, s.z.coeffDw0, s.z.coeffDw1, s.z.coeffDw2);
    D48 r = d48_subtract(bigS, D48_ONE);
    int shift = imax(0, d48_sciExp(bigS) - d48_sciExp(r));
    U320 e = add_320_320x320(mulPow10_320(E_EXP_D48, shift), u320_fromDw0(1));
    if (d48_ambiguous48(r, e)) {
        if (d48_sciExp(bigS) < TINY_SCI_EXP) { return minusOnePlusTiny(rounding, ctxnull); }
        if (isExp10m1) {
            D128 v;
            if (nearNegativeInteger(xd, rounding, ctxnull, &v)) { return v; }
        }
    }
    return d48_forceInexact(finalizeD48_ctxnull(r, rounding, ctxnull), ctxnull);
}

// exp10m1's integer exit (LP-4): 10^k - 1 exact for |k| <= 34 (99...9 at exponent
// 0, -0.99...9 at exponent k); 10^k nudged down for k >= 35; -1 nudged up for
// k <= -35. Never through D48: for |k| >= 48 the D48 10^k - 1 is rounded.
static D128 exp10M1Integer(D128 x, Round rounding, Context *ctxnull) {
    bool neg = d128_signFlag(x);
    int64_t k = (d128_sciExp(x) >= 10) ? ((neg) ? -1000000000 : 1000000000)
                                       : d48_toLongOrMin(d48_fromD128(x, neg));
    if (k > 6145) { return finalizeOverflow_ctxnull(false, rounding, ctxnull); }
    if (k > 34) { return d48_nudge_320(false, (int)k, u320_fromDw0(1), false, rounding, ctxnull); }
    if (k < -34) { return minusOnePlusTiny(rounding, ctxnull); }
    U128 p = fromLoHi_128_64x64(pow10_128_dw0((int)llabs(k)), pow10_128_dw1((int)llabs(k)));
    U128 nines = sub_128_128x128(p.dw0, p.dw1, 1, 0);
    return (k > 0) ? d128_fromSignQExpCoeff(false, 0, nines) : d128_fromSignQExpCoeff(true, (int32_t)k, nines);
}

// RN (Section 3): exp10m1 at x = k + delta, k = round(x) in [-34, -1], sciExp(delta) + k <
// RN_SCI_EXP: 10^x - 1 = (10^k - 1) + 10^k*(10^delta - 1), whose second term is below
// D48's resolution; the result is 10^k - 1 nudged by delta's sign. false (no result) otherwise.
static bool nearNegativeInteger(D48 xd, Round rounding, Context *ctxnull, D128 *out) {
    if (!d48_signFlag(xd)) { return false; }
    D48 kd = d48_roundToIntegralTiesToAway(xd);
    int64_t k = d48_toLongOrMin(kd);
    if ((k < -34) || (k > -1)) { return false; }
    D48 delta = d48_subtract(xd, kd); // exact: x has at most 34 digits
    if (d48_isZero(delta) || (d48_sciExp(delta) + k >= RN_SCI_EXP)) { return false; }
    U320 nines = sub_320_320x320(mulPow10_320(u320_fromDw0(1), (int)-k), u320_fromDw0(1));
    *out = d48_nudge_320(true, (int)k, nines, !d48_signFlag(delta), rounding, ctxnull);
    return true;
}

// -1 + tiny (Inexact): e^x or 10^x below every rounding step of -1.
static D128 minusOnePlusTiny(Round rounding, Context *ctxnull) {
    return d48_nudge_320(true, 0, u320_fromDw0(1), true, rounding, ctxnull);
}

// The decimal128 x nudged toward +inf (`up`) or -inf: the tiny rules.
static D128 nudgeD128(D128 x, bool up, Round rounding, Context *ctxnull) {
    U128 c = d128_u128(x);
    U320 c320 = {.dw0 = c.dw0, .dw1 = c.dw1, .dw2 = 0, .dw3 = 0, .dw4 = 0};
    return d48_nudge_320(d128_signFlag(x), d128_qExp(x), c320, up, rounding, ctxnull);
}

// R2 (Section 3), lnp1 / expm1 series path, TINY_SCI_EXP <= sciExp(x) < R2_SCI_EXP, x of
// at most 8 significant digits: v2 = x -/+ x^2/2 (lnp1 -, expm1 +), exact, nudged
// toward x's sign (the x^3 term has x's sign in both). Only such x can put v2 on
// a decimal128 point or midpoint. false (no result) when the gate fails.
static bool secondOrder(D128 x, bool isExpm1, Round rounding, Context *ctxnull, D128 *out) {
    if (d128_sciExp(x) >= R2_SCI_EXP) { return false; }
    U128 cw = d128_u128(x);
    int q = d128_qExp(x);
    while (true) {
        Quot128Rem64 qr = divRem_q128r64_128x64(cw.dw0, cw.dw1, 10);
        if (qr.remDw0 != 0) { break; }
        cw = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
        q += 1;
    }
    if ((cw.dw1 != 0) || ((uint64_t)cw.dw0 >= 100000000u)) { return false; }
    int64_t c = cw.dw0;
    // x = c*10^q, x^2/2 = 5c^2*10^(2q-1): v2 = +-(c*10^(1-q) +- 5c^2)*10^(2q-1), with
    // 1 - q = digitLen(c) - sciExp(x) <= 8 + 35, so the lead stays below 10^51.
    U320 lead = mulPow10_320(u320_fromDw0(c), 1 - q);
    U320 half = u320_fromDw0(5 * c * c); // 5c^2 < 5*10^16
    bool neg = d128_signFlag(x);
    U320 mag = (isExpm1 != neg) ? add_320_320x320(lead, half) : sub_320_320x320(lead, half);
    *out = d48_nudge_320(neg, 2 * q - 1, mag, !neg, rounding, ctxnull);
    return true;
}
