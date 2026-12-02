// SPDX-License-Identifier: MIT
#include "D128Rootn.h"

#include <stddef.h> // NULL
#include <stdlib.h> // llabs

#include "D128ArithDiv.h"       // d128_divide_rnd_ctxnull
#include "D128ExpD48.h"         // exp10Scaled_d48, ambiguousScaled, finalizeScaled, E_EXP_D48
#include "D128NonComputational.h" // d128_negate
#include "D128Sqrt.h"           // d128_sqrt_rnd_ctxnull, d128_sqrt_tte
#include "D128LogD48.h"         // d48_fromD128, d48_logMagnitude
#include "D48.h"
#include "D48Decide.h"          // d48_ambiguous, finalizeD48_ctxnull, d48_exactWithPreferred, d48_forceInexact
#include "D48Div.h"             // d48_divide
#include "D48RoundToIntegral.h" // d48_toLongOrMin
#include "Finalize.h"           // finalize_128_ctxnull, finalize_256_ctxnull
#include "D48Sqrt.h"            // d48_sqrt
#include "InvalidCause.h"
#include "Tier0.h"              // popcount_int_64, ctz_int_64
#include "U128Arith.h"          // shr_128_128, fromLoHi_128_64x64
#include "U128DivRem.h"         // divRem_q128r64_128x64
#include "U256Mul.h"            // mul_256_128x128
#include "U320Mul.h"            // mulPow10_320
#include "Verify.h"
#include "Round05Up.h"

static const D128 D128_ROOTN_ONE = {.ubdLo64 = 1, .ubdHi64 = 0};

// Swift's Int << wraps; a C left shift of a negative or overflowing int64_t is undefined.
static int64_t shl(int64_t v, int n) { return (int64_t)((uint64_t)v << n); }

// Signed 64-bit add / subtract reporting overflow (Swift's addingReportingOverflow /
// subtractingReportingOverflow): *out is the wrapped result, the return value is
// true on overflow. Computed in uint64_t like shl, so there is no signed overflow
// and no compiler builtin (MSVC has no __builtin_add_overflow).
static bool addReportingOverflow_64(int64_t x, int64_t y, int64_t *out) {
    int64_t r = (int64_t)((uint64_t)x + (uint64_t)y);
    *out = r;
    return (((x ^ r) & (y ^ r)) < 0);
}

static bool subReportingOverflow_64(int64_t x, int64_t y, int64_t *out) {
    int64_t r = (int64_t)((uint64_t)x - (uint64_t)y);
    *out = r;
    return (((x ^ y) & (x ^ r)) < 0);
}

// Ported from the Swift reference (D128Rootn.swift): rootn(x, n) = x^(1/n) for
// integer n != 0. When |n| is a power of two, take sqrt repeatedly (then the
// reciprocal for n < 0): in D48 with one final round when that is two or more
// steps, as single D128 operations for n = 2 and n = +-1. Otherwise
// 10^(log10|x| / n) in D48, rounded once with the result's sign (rootnGeneral_d48). Correctly rounded except in the documented
// 1-ulp gap near 1 in directed modes (CrossPlatformArchitecture.md §12,
// "Transcendental Accuracy").

// MARK: D48 chain for power-of-two n

static D128 rootnFNZ(D128 x, int n, Round rounding, Context *ctxnull);
static D128 rootnGeneral_d48(D128 x, int n, Round rounding, Context *ctxnull);
static bool rootnExactGeneral(D128 x, int n, U128 cy, int64_t qy, Round rounding, Context *ctxnull,
                              D128 *out);
static D128 rootnChain_d48(D128 x, int shifts, bool invert, Round rounding, Context *ctxnull);
static void stripTens(U128 *c, int64_t *q);
static int ctz128(U128 c);
static int64_t imax(int64_t a, int64_t b) { return (a > b) ? a : b; }
static bool twoFive(U128 cIn, int64_t *a, int64_t *b);
static bool rootnExact(D128 x, int shifts, bool invert, D128 candidate, Round rounding, Context *ctxnull,
                       D128 *out);

D128 d128_rootn_tte(D128 x, int n) { return d128_rootn_rnd_ctxnull(x, n, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_rootn_rnd(D128 x, int n, Round rnd) { return d128_rootn_rnd_ctxnull(x, n, rnd, NULL); }

D128 d128_rootn_ctx(D128 x, int n, Context *ctx) { return d128_rootn_rnd_ctxnull(x, n, ctx->round, ctx); }

D128 d128_rootn_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_rootn_rnd_ctxnull(x, n, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (n == 0) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_ROOTN_BAD_ARGS, D128_QNAN0);
    }
    bool xSign = d128_signFlag(x);
    bool nIsOdd = (n & 1) != 0;

    if (d128_isFIN(x)) {
        if (d128_isZER(x)) {
            // rootn(+-0, n): n < 0 -> +-inf (divideByZero); n > 0 -> +-0. Sign
            // carries only for odd n.
            bool resultSign = nIsOdd && xSign;
            if (n < 0) {
                return ctxSignalDivByZero_ctxnull(ctxnull, resultSign);
            }
            return d128_zero(resultSign, 0);
        }
        if (xSign && !nIsOdd) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_ROOTN_BAD_ARGS, D128_QNAN0); // even root of negative
        }
        return rootnFNZ(x, n, rounding, ctxnull);
    }
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    if (xSign && nIsOdd) {
        return (n < 0) ? d128_zero(true, 0) : D128_NEG_INFINITY; // -inf, odd n
    }
    if (xSign) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_ROOTN_BAD_ARGS, D128_QNAN0); // -inf, even n
    }
    return (n < 0) ? d128_zero(false, 0) : D128_POS_INFINITY; // +inf
}

static D128 rootnFNZ(D128 x, int n, Round rounding, Context *ctxnull) {
    // |n| as an unsigned magnitude (handles n == INT32_MIN without overflow).
    uint64_t nAbs = (n < 0) ? (uint64_t)(-(int64_t)n) : (uint64_t)n;

    if (popcount_int_64((int64_t)nAbs) == 1) {
        // |n| is a power of two: x^(1/n) = sqrt applied `shifts` times. When that
        // would round more than once (two or more sqrt steps, or a sqrt followed
        // by 1/z), run the whole chain in D48 and round once. n = 2 and n = +-1
        // stay single D128 operations (below). Intermediate roots there are quiet
        // / ties-to-even; the last honors the caller's rounding + flags.
        int shifts = ctz_int_64((int64_t)nAbs);
        int steps = shifts + ((n < 0) ? 1 : 0);
        if (steps >= 2) {
            return rootnChain_d48(x, shifts, n < 0, rounding, ctxnull);
        }
        D128 z = x;
        int i = 0;
        while (i < shifts) {
            z = (i == shifts - 1) ? d128_sqrt_rnd_ctxnull(z, rounding, ctxnull) : d128_sqrt_tte(z);
            i += 1;
        }
        if (n < 0) {
            z = d128_divide_rnd_ctxnull(D128_ROOTN_ONE, z, rounding, ctxnull);
        }
        return z;
    }

    return rootnGeneral_d48(x, n, rounding, ctxnull);
}

// x^(1/n) for |n| >= 3 not a power of two (x < 0 only for odd n): 10^u with
// u = log10|x| / n in D48 -- n is exact and 1/n is never formed, so no rounded
// exponent gets magnified by |ln(result)| -- rounded once with the result's
// sign. |u| <= 2,059, so 10^u never over- or underflows and keeps about 8 guard
// digits (pow's bound). An integer u, or a result too close to a rounding
// boundary, goes to the exact rule; then the tiny rule; anything left is rounded
// as is: the documented 1-ulp gap near 1.
static D128 rootnGeneral_d48(D128 x, int n, Round rounding, Context *ctxnull) {
    bool sign = d128_signFlag(x);
    D48 u = d48_divide(d48_logMagnitude(d48_fromD128(x, false), true), d48_fromInt32(n));
    int64_t l = d48_toLongOrMin(u);
    if (l != INT64_MIN) {
        // 10^u is a power of ten (rootn(1000, 3) = 10): exact iff (10^u)^n == |x|.
        U128 one = {.dw0 = 1, .dw1 = 0};
        D128 r;
        if (rootnExactGeneral(x, n, one, l, rounding, ctxnull, &r)) { return r; }
        r = finalize_128_ctxnull(sign, (int)l, one, RESIDUE_EXACT, rounding, ctxnull);
        return d48_forceInexact(r, ctxnull);
    }
    Scaled s = exp10Scaled_d48(u);
    U320 uMag = mulPow10_320(u320_fromDw0(1000), (int)imax(0, d48_sciExp(u) + 1));
    if (ambiguousScaled(s, add_320_320x320(E_EXP_D48, uMag))) {
        // An exact root lands on a 34-digit point: test the ties-to-even candidate.
        U256 c = {.dw0 = s.z.coeffDw0, .dw1 = s.z.coeffDw1, .dw2 = s.z.coeffDw2, .dw3 = 0};
        D128 candidate = finalize_256_ctxnull(false, d48_qExp(s.z) + s.n, c, RESIDUE_EXACT, ROUND_TIES_TO_EVEN, NULL);
        if (d128_isFNZ(candidate)) {
            D128 r;
            if (rootnExactGeneral(x, n, d128_u128(candidate), d128_qExp(candidate), rounding, ctxnull, &r)) {
                return r;
            }
        }
        if (d48_sciExp(u) < TINY_SCI_EXP - 1) {
            // 10^u = 1 +- tiny, decided by u's sign; the magnitude rounds in the
            // mode that gives the signed result the caller's rounding.
            D128 r = d48_onePlusTiny(!d48_signFlag(u), forMagnitude(rounding, sign), ctxnull);
            return d48_forceInexact((sign) ? d128_negate(r) : r, ctxnull);
        }
    }
    return finalizeScaled(sign, s.z, s.n, rounding, ctxnull);
}

// If y = cy*10^qy is exactly |x|^(1/n), return +/-y at the exponent nearest the
// preferred floor(Q(x)/n) (RootnGeneralNWorkOrder.md RN-3); false (no result) otherwise. Integers
// only, with x and y stripped of trailing zeros: n > 0 needs qx = n*qy and
// cy^n = cx (cx < 10^34, so the power is abandoned once it passes cx); n < 0
// needs cx*cy^|n| = 10^k with k = n*qy - qx, so both coefficients are 2^a*5^b
// and it reduces to exponent arithmetic.
static bool rootnExactGeneral(D128 x, int n, U128 cy, int64_t qy, Round rounding, Context *ctxnull,
                              D128 *out) {
    U128 yc = cy;
    int64_t yq = qy;
    stripTens(&yc, &yq);
    U128 xc = d128_u128(x);
    int64_t xq = d128_qExp(x);
    stripTens(&xc, &xq);
    int64_t nqy = (int64_t)n * yq; // |n| < 2^31, |yq| < 2^14: no overflow
    bool yIsOne = (yc.dw0 == 1) && (yc.dw1 == 0);
    if (n > 0) {
        if (nqy != xq) { return false; }
        U128 p = {.dw0 = 1, .dw1 = 0};
        if (!yIsOne) {
            int64_t j = 0;
            while (cmp_int_128x128(p.dw0, p.dw1, xc.dw0, xc.dw1) < 0) { // yc >= 2: at most 113 rounds
                U256 t = mul_256_128x128(p.dw0, p.dw1, yc.dw0, yc.dw1);
                if ((t.dw2 | t.dw3) != 0) { return false; }
                p = fromLoHi_128_64x64(t.dw0, t.dw1);
                j += 1;
            }
            if (j != n) { return false; }
        }
        if ((p.dw0 != xc.dw0) || (p.dw1 != xc.dw1)) { return false; }
    } else {
        int64_t k = nqy - xq;
        int64_t ya, yb, xa, xb;
        if (!twoFive(yc, &ya, &yb) || !twoFive(xc, &xa, &xb)) { return false; }
        // cx*cy^m = 2^(xa + m*ya) * 5^(xb + m*yb); both exponents must be k.
        int64_t m = llabs((int64_t)n);
        int64_t a = xa;
        int64_t b = xb;
        if (!yIsOne) {
            if (m > 400) { return false; } // cy >= 2: cy^m would dwarf any 10^k in range
            a += m * ya;
            b += m * yb;
        }
        if ((a != k) || (b != k)) { return false; }
    }
    int64_t q = d128_qExp(x);
    int64_t preferred = q / n;
    if (((q % n) != 0) && ((q < 0) != (n < 0))) { preferred -= 1; } // floor(Q(x)/n)
    *out = d48_exactWithPreferred(d128_signFlag(x), yc, (int)yq, (int)preferred, rounding, ctxnull);
    return true;
}

// x^(+/-1/2^shifts) for x > 0 over D48, rounded once. The boundary test gates the
// exactness check (rootnExact); a result it doesn't decide is rounded as is, and
// is inexact. Error bound: each sqrt halves the error so far and adds 1/2 ulp (< 1
// ulp in total), 1/z adds 1/2: under 1.5 units; 40 leaves wide slack.
static D128 rootnChain_d48(D128 x, int shifts, bool invert, Round rounding, Context *ctxnull) {
    D48 z = d48_fromD128(x, false);
    int j = 0;
    while (j < shifts) { z = d48_sqrt(z); j += 1; }
    if (invert) { z = d48_divide(d48_fromInt32(1), z); }
    if (d48_ambiguous(d48_u320(z), d48_qExp(z), u320_fromDw0(40))) {
        // Near a boundary. An exact root lands on a 34-digit point: check it exactly.
        D128 candidate = finalizeD48_ctxnull(z, ROUND_TIES_TO_EVEN, NULL);
        D128 exact;
        if (rootnExact(x, shifts, invert, candidate, rounding, ctxnull, &exact)) { return exact; }
    }
    return d48_forceInexact(finalizeD48_ctxnull(z, rounding, ctxnull), ctxnull);
}

// (c, q) with c free of trailing zeros: the same value c*10^q.
static void stripTens(U128 *cIn, int64_t *qIn) {
    while ((cIn->dw0 | cIn->dw1) != 0) {
        Quot128Rem64 qr = divRem_q128r64_128x64(cIn->dw0, cIn->dw1, 10);
        if (qr.remDw0 != 0) { break; }
        *cIn = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
        *qIn += 1;
    }
}

// c = 2^a * 5^b exactly, or false (no result).
static bool twoFive(U128 cIn, int64_t *a, int64_t *b) {
    int p2 = ctz128(cIn);
    U128 c = shr_128_128(cIn.dw0, cIn.dw1, p2);
    int64_t q5 = 0;
    while (true) {
        Quot128Rem64 qr = divRem_q128r64_128x64(c.dw0, c.dw1, 5);
        if (qr.remDw0 != 0) { break; }
        c = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
        q5 += 1;
    }
    if ((c.dw0 != 1) || (c.dw1 != 0)) { return false; }
    *a = p2;
    *b = q5;
    return true;
}

// If y = candidate is exactly x^(+/-1/2^shifts), return it at the exponent
// closest to the preferred one the D128 chain would give (sqrt: floor(Q/2) per step;
// 1/z: -Q(z)). Exact test in integers: y^(2^s) == x, or y^(2^s)*x == 1.
//
// y^(2^s) == x needs the power to equal x's coefficient (< 2^113), so it is
// computed in U128 and abandoned on overflow; y^(2^s)*x = 10^k needs both
// stripped coefficients to be 2^a*5^b, which reduces it to exponent arithmetic.
static bool rootnExact(D128 x, int shifts, bool invert, D128 candidate, Round rounding, Context *ctxnull,
                       D128 *out) {
    if (!d128_isFNZ(candidate)) { return false; }
    U128 yc = d128_u128(candidate);
    int64_t yq = d128_qExp(candidate);
    stripTens(&yc, &yq);
    U128 xc = d128_u128(x);
    int64_t xq = d128_qExp(x);
    stripTens(&xc, &xq);
    // ys.q * 2^shifts, shifts <= 63 (|n| <= 2^63). An exact root has |ys.q * 2^shifts|
    // within a few thousand, so a product that doesn't fit int64_t is not exact: `<<` would
    // drop its high bits silently, hence the round-trip check.
    int64_t qPow = shl(yq, shifts);
    if ((qPow >> shifts) != yq) { return false; }
    if (!invert) {
        U128 p = yc;
        int j = 0;
        while (j < shifts) {
            U256 t = mul_256_128x128(p.dw0, p.dw1, p.dw0, p.dw1);
            if ((t.dw2 | t.dw3) != 0) { return false; }
            p = fromLoHi_128_64x64(t.dw0, t.dw1);
            j += 1;
        }
        if ((p.dw0 != xc.dw0) || (p.dw1 != xc.dw1) || (qPow != xq)) { return false; }
    } else {
        // y^(2^s) * x = P*c_x * 10^(qPow + q_x) must equal 1.
        int64_t qSum;
        bool qSumOverflow = addReportingOverflow_64(qPow, xq, &qSum);
        if (qSumOverflow) { return false; }
        int64_t k;
        bool kOverflow = subReportingOverflow_64(0, qSum, &k);
        if (kOverflow) { return false; }
        if ((k < 0) || (k > 231)) { return false; }
        int64_t fyA, fyB, fxA, fxB;
        if (!twoFive(yc, &fyA, &fyB) || !twoFive(xc, &fxA, &fxB)) { return false; }
        // fy.a, fy.b <= 113 (cy < 2^113): past k <= 231 once shifted, unless they are 0.
        int64_t ya = shl(fyA, shifts);
        int64_t yb = shl(fyB, shifts);
        if (((ya >> shifts) != fyA) || ((yb >> shifts) != fyB)) { return false; }
        int64_t a, b;
        bool aOverflow = addReportingOverflow_64(ya, fxA, &a);
        bool bOverflow = addReportingOverflow_64(yb, fxB, &b);
        if (aOverflow || bOverflow || (a != k) || (b != k)) { return false; }
    }
    int preferred = d128_qExp(x);
    int j = 0;
    while (j < shifts) {
        preferred = preferred >> 1; // floor(Q/2) (arithmetic shift)
        j += 1;
    }
    if (invert) { preferred = -preferred; }
    *out = d48_exactWithPreferred(false, yc, (int)yq, preferred, rounding, ctxnull);
    return true;
}

// MARK: D48 route for general n (RootnGeneralNWorkOrder.md)

// Trailing zero bits of a nonzero c.
static int ctz128(U128 c) { return (c.dw0 != 0) ? ctz_int_64(c.dw0) : 64 + ctz_int_64(c.dw1); }
