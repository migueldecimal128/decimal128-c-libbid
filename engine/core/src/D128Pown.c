// SPDX-License-Identifier: MIT
#include "D128Pown.h"

#include <stddef.h> // NULL

#include "D128ArithCompare.h" // cmpMagFnzFnz
#include "D128ArithDiv.h"     // d128_divide_rnd_ctxnull
#include "D128ArithMul.h"     // d128_square_rnd_ctxnull
#include "D128LogD48.h"       // d48_fromD128
#include "D48.h"              // d48_square, d48_multiply, d48_fromInt32, accessors
#include "D48Decide.h"        // finalizeD48_ctxnull, d48_forceInexact, d48_exactWithPreferred
#include "D48Div.h"           // d48_divide
#include "D48Fma.h"           // d48_fma
#include "D48LogConstants.h"  // D48_LOG1P_WEIGHTS
#include "Finalize.h"         // finalize_128_ctxnull, finalizeOverflow_ctxnull, finalizeUnderflowFullySwamped
#include "PrimitiveTables.h"  // pow10_128_dw0/dw1
#include "Tier0.h"            // clz_int_64, ctz_int_64
#include "U128Arith.h"        // shl/shr/mul_128, cmp_int_128x128
#include "U128DivRem.h"       // divRem_q128r64_128x64
#include "U256Mul.h"          // mul_256_128x128
#include "Verify.h"
#include "Round05Up.h"

static const D128 D128_TEN = {.ubdLo64 = 10, .ubdHi64 = 0};

static const D128 D128_ONE = {.ubdLo64 = 1, .ubdHi64 = 0};

// IEEE 754-2019 §9.2 pown -- ported from the Swift reference (D128Pown.swift):
// left-to-right binary exponentiation in the 48-digit D48 domain with a single
// final round (n >= 3 and n <= -2; n <= -2 first tries the exact 2^a / 5^b
// rule), exact fast paths for n in {0, +-1, 2} and |x| in {1, 10}, plus the
// special classes. Correctly rounded except in the documented 1-ulp gap for
// bases very close to 1 in directed modes (CrossPlatformArchitecture.md §12,
// "Transcendental Accuracy").
//
// n is an int: every negation of n, and every product with |n|, is done in
// int64_t (|INT_MIN| does not fit an int; D48CWorkOrder.md Phase 4).

// Forward declarations of the file-private helpers.

static int64_t imin(int64_t a, int64_t b) { return (a < b) ? a : b; }
static int64_t imax(int64_t a, int64_t b) { return (a > b) ? a : b; }
// Trailing zero bits of a nonzero c.
static int ctz128(U128 c) { return (c.dw0 != 0) ? ctz_int_64(c.dw0) : 64 + ctz_int_64(c.dw1); }

static D128 pownINF(D128 x, int n);
static D128 pownZER(D128 x, int n, Context *ctxnull);
static D128 pownFNZ(D128 x, int n, Round rounding, Context *ctxnull);
static D128 pownFNZ_powGE3(D128 x, int n, Round rounding, Context *ctxnull);
static bool pownPositiveExact(D128 x, int64_t n);
static D128 pownFNZ_negative_d48(D128 x, int n, Round rounding, Context *ctxnull);
static D128 tenPowN(bool sign, int n, int preferredQExp, Round rounding, Context *ctxnull);

// MARK: ladder

D128 d128_pown_tte(D128 x, int n) { return d128_pown_rnd_ctxnull(x, n, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_pown_rnd(D128 x, int n, Round rnd) { return d128_pown_rnd_ctxnull(x, n, rnd, NULL); }

D128 d128_pown_ctx(D128 x, int n, Context *ctx) { return d128_pown_rnd_ctxnull(x, n, ctx->round, ctx); }

D128 d128_pown_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_pown_rnd_ctxnull(x, n, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) {
            return pownZER(x, n, ctxnull);
        }
        return pownFNZ(x, n, rounding, ctxnull);
    }
    if (d128_isNAN(x)) {
        // pown(x, 0) is 1 unless x is a signaling NaN (IEEE 754-2019 §9.2).
        if (n == 0 && d128_isQNAN(x)) {
            return d128_fromInt64(1);
        }
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    return pownINF(x, n);
}

// MARK: special classes

static D128 pownINF(D128 x, int n) {
    bool resultSign = d128_signFlag(x) && (n & 1) != 0;
    if (n > 0) {
        return d128_infinity(resultSign);
    }
    if (n < 0) {
        return d128_zero(resultSign, 0);
    }
    return d128_fromInt64(1);
}

static D128 pownZER(D128 x, int n, Context *ctxnull) {
    bool resultSign = d128_signFlag(x) && (n & 1) != 0;
    if (n > 0) {
        // +-0, exponent scaled by n; clamp the multiplier so the product stays
        // well inside int (d128_zero clamps the exponent into range).
        int pClamp = (int)imin(n, 9999);
        return d128_zero(resultSign, d128_qExp(x) * pClamp);
    }
    if (n < 0) {
        return ctxSignalDivByZero_ctxnull(ctxnull, resultSign);
    }
    return d128_fromInt64(1);
}

// MARK: finite non-zero magnitude

static D128 pownFNZ(D128 x, int n, Round rounding, Context *ctxnull) {
    if (n == 0) {
        return d128_fromInt64(1);
    }
    if (n == 1) {
        return x;
    }
    if (n == 2) {
        return d128_square_rnd_ctxnull(x, rounding, ctxnull);
    }

    bool negative = d128_signFlag(x) && (n & 1) != 0;

    // |x| == 1: result is +-1 carrying the preferred exponent n*Q(x), clamped to [-33, 0].
    if (cmpMagFnzFnz(x, D128_ONE) == 0) {
        int64_t q = d128_qExp(x);
        int64_t nq = (int64_t)n * q; // |n| < 2^31: cannot overflow
        int resultQExp = (int)imax(imin(nq, 0), -33);
        return d128_oneWithQExp(negative, resultQExp);
    }

    // |x| == 10: an exact power of ten, carrying the preferred cohort exponent.
    if (cmpMagFnzFnz(x, D128_TEN) == 0) {
        if (n > 6144) {
            return finalizeOverflow_ctxnull(negative, rounding, ctxnull);
        }
        if (n < -6176) {
            return finalizeUnderflowFullySwamped(negative, rounding, ctxnull);
        }
        int64_t preferredQExpLong = (int64_t)n * (int64_t)d128_qExp(x);
        int64_t minPreferredQExp = imin(imax((int64_t)n - 33, -32), 0);
        int preferredQExp = (int)imax(preferredQExpLong, minPreferredQExp);
        return tenPowN(negative, n, preferredQExp, rounding, ctxnull);
    }

    // n <= -2: |x|^|n| and the reciprocal in D48, rounded once (pownFNZ_negative_d48).
    // n = -1 is a single correctly rounded divide, so it keeps the D128 path below.
    if (n < -1) {
        return pownFNZ_negative_d48(x, n, rounding, ctxnull);
    }
    // n = -1: raise to |n| then reciprocate. Choosing raise-first vs
    // reciprocate-first by the estimated result exponent avoids a spurious
    // subnormal underflow on the intermediate.
    if (n < 0) {
        int absPow = -n;
        int64_t estimatedResultExp = (int64_t)d128_sciExp(x) * (int64_t)absPow;
        if (estimatedResultExp < 6100) {
            D128 raised = pownFNZ(x, absPow, rounding, ctxnull);
            return d128_divide_rnd_ctxnull(D128_ONE, raised, rounding, ctxnull);
        }
        D128 reciprocal = d128_divide_rnd_ctxnull(D128_ONE, x, rounding, ctxnull);
        return pownFNZ(reciprocal, absPow, rounding, ctxnull);
    }

    return pownFNZ_powGE3(x, n, rounding, ctxnull);
}

// Quantum-exponent guard band on the running D48 ladder value. D48 is a bare
// finite carrier -- it has no infinity -- so the ladder guards qExp instead of
// relying on saturation. A D48 coefficient is at most 48 digits, so a value with
// qExp > OVER has magnitude >= 10^6200 and one with qExp < UNDER has magnitude
// < 10^-6203 -- both unrepresentable in every decimal128 cohort -- hence
// clamping here never drops a representable result. The ladder magnitude is
// monotonic, so the first band crossing is terminal -> the correctly-signed
// overflow / underflow.
#define POWN_QEXP_OVER 6200
#define POWN_QEXP_UNDER (-6250)

static D128 pownFNZ_powGE3(D128 x, int n, Round rounding, Context *ctxnull) {
    verify("", n >= 3);
    return pown_d48Positive(d48_fromD128(x, d128_signFlag(x)), n, pownPositiveExact(x, n), rounding, ctxnull);
}

// MARK: D48-base bodies (shared with compound, CompoundD48OnePlusXWorkOrder.md CX-2)

D48 pown_d48Ladder(D48 m, int64_t n) {
    if (n == 1) { return m; } // the top-bit shift below needs n >= 2
    D48 z = m;
    int64_t bit = (int64_t)1 << (62 - clz_int_64(n));
    while (bit != 0) {
        z = d48_square(z);
        if ((n & bit) != 0) {
            z = d48_multiply(z, m);
        }
        if ((d48_qExp(z) > POWN_QEXP_OVER) || (d48_qExp(z) < POWN_QEXP_UNDER)) { return z; }
        bit = bit >> 1;
    }
    return z;
}

// m^n for n >= 2 over D48, rounded once into decimal128. `exact` says the true
// power is exact in decimal128 (pownPositiveExact): no exact rule gates the
// ladder (an exact power never leaves 48 digits, so the ladder never rounded
// it), so z is rounded as is -- the documented 1-ulp gap near 1. Its tail can
// still fall below 48 digits and land z on a decimal128 point: Inexact comes
// from the operands, not z.
D128 pown_d48Positive(D48 m, int64_t n, bool exact, Round rounding, Context *ctxnull) {
    verify("", n >= 2);
    bool resultSign = d48_signFlag(m) && (n & 1) != 0;
    D48 z = pown_d48Ladder(m, n);
    if (d48_qExp(z) > POWN_QEXP_OVER) { return finalizeOverflow_ctxnull(resultSign, rounding, ctxnull); }
    if (d48_qExp(z) < POWN_QEXP_UNDER) { return finalizeUnderflowFullySwamped(resultSign, rounding, ctxnull); }
    D128 r = finalizeD48_ctxnull(z, rounding, ctxnull);
    return (exact) ? r : d48_forceInexact(r, ctxnull);
}

// 1/m^absPow (absPow >= 1) over D48: ladder on absPow, one D48 divide 1/z, one
// final rounding. The caller has already run the exact rule, so the result is
// inexact. The guard bands are inverted: a huge z means 1/z fully underflows,
// a tiny z means 1/z overflows.
D128 pown_d48Negative(D48 m, int64_t absPow, Round rounding, Context *ctxnull) {
    verify("", absPow >= 1);
    bool resultSign = d48_signFlag(m) && (absPow & 1) != 0;
    D48 z = pown_d48Ladder(m, absPow);
    if (d48_qExp(z) > POWN_QEXP_OVER) { return finalizeUnderflowFullySwamped(resultSign, rounding, ctxnull); }
    if (d48_qExp(z) < POWN_QEXP_UNDER) { return finalizeOverflow_ctxnull(resultSign, rounding, ctxnull); }
    D128 r = finalizeD48_ctxnull(d48_divide(d48_fromInt32(1), z), rounding, ctxnull);
    return d48_forceInexact(r, ctxnull);
}

// log1p(eps) for |eps| < 10^-5: eps*sum (-1)^(k+1)*eps^(k-1)/k, Horner in D48. Ten terms
// reach 48 digits relative to eps however small eps is; the general
// d48_logMagnitude is only absolutely accurate near 1.
D48 d48_log1pSeries(D48 eps) {
    D48 acc = D48_LOG1P_WEIGHTS[D48_LOG1P_COUNT - 1];
    int k = D48_LOG1P_COUNT - 2;
    while (k >= 0) {
        acc = d48_fma(acc, eps, D48_LOG1P_WEIGHTS[k]);
        k -= 1;
    }
    return d48_multiply(acc, eps);
}

static bool u128_eq(U128 a, U128 b) { return (a.dw0 == b.dw0) && (a.dw1 == b.dw1); }

// True if x^n (n >= 2) has at most 34 significant digits, i.e. is exact in
// decimal128 before range limits: c'^n < 10^34 with c' the coefficient of x
// stripped of trailing zeros (c' not a multiple of 10, so neither is c'^n).
static bool pownPositiveExact(D128 x, int64_t n) {
    return pown_positiveExactCoeff(d128_u128(x), n);
}

bool pown_positiveExactCoeff(U128 cIn, int64_t n) {
    U128 c = cIn;
    while (true) {
        Quot128Rem64 qr = divRem_q128r64_128x64(c.dw0, c.dw1, 10);
        if (qr.remDw0 != 0) { break; }
        c = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    }
    if (u128_eq(c, fromLoHi_128_64x64(1, 0))) { return true; }
    U128 p = fromLoHi_128_64x64(1, 0);
    int64_t i = 0;
    while (i < n) { // c >= 2: at most 113 rounds before p >= 10^34
        U256 t = mul_256_128x128(p.dw0, p.dw1, c.dw0, c.dw1);
        if (((t.dw2 | t.dw3) != 0) || isGe_pow10_34_bool_128(t.dw0, t.dw1)) { return false; }
        p = fromLoHi_128_64x64(t.dw0, t.dw1);
        i += 1;
    }
    return true;
}

// Clamps an exponent to +/-10^9; finalize turns it into the overflow or
// underflow it stands for.
static int saturate(int64_t v) {
    return (int)imax(-1000000000, imin(1000000000, v));
}

// Exact 1/x^m (m >= 1) when it exists in decimal128, else false (no result). Strip x's
// trailing zeros: x = c'*10^e. 1/x^m is a terminating decimal iff c' = 2^a or
// 5^b (or 1), and fits 34 digits iff a*m <= 48 (5^48 < 10^34) or b*m <= 112
// (2^112 < 10^34). The result takes the exponent closest to the preferred n*Q(x).
static bool pownNegativeExact(D128 x, int64_t m, Round rounding, Context *ctxnull, D128 *out) {
    return pown_negativeExactCoeff(d128_signFlag(x), d128_u128(x), d128_qExp(x), d128_qExp(x), m, rounding, ctxnull, out);
}

bool pown_negativeExactCoeff(bool xSign, U128 c, int qExp, int preferredBaseQExp, int64_t m,
                             Round rounding, Context *ctxnull, D128 *out) {
    int p2 = ctz128(c);
    U128 odd = shr_128_128(c.dw0, c.dw1, p2);
    int q5 = 0;
    while (true) {
        Quot128Rem64 qr = divRem_q128r64_128x64(odd.dw0, odd.dw1, 5);
        if (qr.remDw0 != 0) { break; }
        odd = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
        q5 += 1;
    }
    if (!u128_eq(odd, fromLoHi_128_64x64(1, 0))) { return false; } // c' has a prime factor other than 2 and 5
    int t = (int)imin(p2, q5);
    int64_t a = p2 - t;                // power of two left after stripping tens
    int64_t b = q5 - t;                // power of five left (a and b are not both > 0)
    int64_t e = (int64_t)qExp + t;
    U128 coeff = fromLoHi_128_64x64(1, 0);
    int64_t k = 0;                     // 1/x^m = coeff * 10^(-k - e*m)
    if (a > 0) {
        if (a * m > 48) { return false; }
        int64_t i = 0;
        while (i < a * m) { coeff = mul_128_128x128(coeff.dw0, coeff.dw1, 5, 0); i += 1; }
        k = a * m;
    } else if (b > 0) {
        if (b * m > 112) { return false; }
        coeff = shl_128_128(1, 0, (int)(b * m));
        k = b * m;
    }
    bool sign = xSign && ((m & 1) != 0);
    *out = d48_exactWithPreferred(sign, coeff, saturate(-k - e * m), saturate(-m * (int64_t)preferredBaseQExp),
                                  rounding, ctxnull);
    return true;
}

// pown for n <= -2: the exact rule, else pown_d48Negative.
static D128 pownFNZ_negative_d48(D128 x, int n, Round rounding, Context *ctxnull) {
    verify("", n <= -2);
    int64_t absPow = -(int64_t)n; // INT_MIN safe
    D128 exact;
    if (pownNegativeExact(x, absPow, rounding, ctxnull, &exact)) { return exact; }
    return pown_d48Negative(d48_fromD128(x, d128_signFlag(x)), absPow, rounding, ctxnull);
}

// MARK: exact builders

// +/-1 carrying quantum exponent `qExp` (in [-33, 0]); coefficient is 10^(-qExp).
D128 d128_oneWithQExp(bool sign, int qExp) {
    int p = -qExp;
    U128 coeff = fromLoHi_128_64x64(pow10_128_dw0(p), pow10_128_dw1(p));
    return d128_fromSignQExpCoeff(sign, qExp, coeff);
}

// +/-10^n with the preferred cohort exponent `preferredQExp`; `finalize` clamps
// the exponent into range / overflows in the large-n branch.
static D128 tenPowN(bool sign, int n, int preferredQExp, Round rounding, Context *ctxnull) {
    int coeffExp = n - preferredQExp;
    if (coeffExp <= 0 || coeffExp > 33) {
        // coefficient 1, qExp = n
        return finalize_128_ctxnull(sign, n, fromLoHi_128_64x64(1, 0), RESIDUE_EXACT, rounding, ctxnull);
    }
    U128 coeff = fromLoHi_128_64x64(pow10_128_dw0(coeffExp), pow10_128_dw1(coeffExp));
    return finalize_128_ctxnull(sign, preferredQExp, coeff, RESIDUE_EXACT, rounding, ctxnull);
}
