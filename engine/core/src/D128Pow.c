// SPDX-License-Identifier: MIT
#include "D128Pow.h"

#include <stddef.h> // NULL
#include <stdint.h> // INT32_MIN, INT32_MAX

#include "D128ArithCompare.h"       // cmpMagFnzFnz
#include "D128ExpD48.h"             // exp10Trivial, exp10Scaled_d48, ambiguousScaled, finalizeScaled, E_EXP_D48
#include "D128LogD48.h"             // d48_fromD128, d48_logMagnitude
#include "D128Pown.h"               // d128_pown_rnd_ctxnull, d128_oneWithQExp
#include "D128ToIntegral.h"         // d128_toInt64TowardZero_ctxnull
#include "D48.h"                    // d48_multiply, d48_fromInt32, accessors
#include "D48Decide.h"              // d48_exactWithPreferred, d48_onePlusTiny, d48_forceInexact, TINY_SCI_EXP
#include "D48RoundToIntegral.h"     // d48_roundToIntegralTowardNegative, d48_toLongOrMin
#include "DivPow10.h"               // div_128_pow10_q128res, Quot128Residue
#include "InvalidCause.h"
#include "PrimitiveTables.h"        // isGe_pow10_34_bool_128
#include "Tier0.h"                  // ctz_int_64
#include "U128Arith.h"              // shl/shr/mul/cmp_128, divRem via U128DivRem
#include "U128DivRem.h"             // divRem_q128r64_128x64
#include "U256Mul.h"                // mul_256_128x128
#include "U320Isqrt.h"              // isqrt_320
#include "U320Mul.h"                // mulPow10_320
#include "Round05Up.h"

static const D128 D128_POW_ONE = {.bidLo64 = 1, .bidHi64 = INT64_C(0x3040000000000000)};

// Ported from the Swift reference (D128Pow.swift). Integer exponents in int32
// delegate to d128_pown; a larger integer y keeps x's sign iff y is odd
// (powHugeIntegerY). The finite-nonzero transcendental core computes
// x^y = exp10(y * log10(x)) entirely in the 48-digit D48 intermediate (a single final round),
// with an integer exactness test for results that are exact decimals; an exact
// result takes the GDAS preferred exponent floor(y*Q(x)), an inexact one keeps
// all 34 digits (IEEE 754-2019 §5.2). Correctly rounded except in the documented
// 1-ulp gap for results very close to 1 in directed modes
// (CrossPlatformArchitecture.md §12, "Transcendental Accuracy").

#define Q_MAX 6111
#define Q_TINY (-6176)

// MARK: special classes (non-integer y)

static D128 powHugeIntegerY(D128 x, D128 y, Round rounding, Context *ctxnull);
static D128 powZerFnz(D128 y, Context *ctxnull);
static D128 powInfFnz(D128 y);
static D128 powFnzInf(D128 x, D128 y);
static D128 powFnzFnz(D128 x, D128 y, Round rounding, Context *ctxnull);
static int powPreferredQExp(D128 x, D128 y);
static D128 powFromD48(D128 x, D128 y, int preferred, Round rounding, Context *ctxnull,
                       bool sign, bool integerY);
static bool powExact(D128 x, D128 y, int preferred, Round rounding, Context *ctxnull, D128 *out);
static U128 u128_of(int64_t dw0);
static bool u128_eq(U128 a, U128 b);
static U128 divSmall(U128 c, int64_t d, int64_t *rem);
static int ctz128(U128 c);
static bool mulBelow10e34(U128 a, U128 b, U128 *out);
static bool iroot5(U128 v, U128 *out);
static int64_t imin(int64_t a, int64_t b) { return (a < b) ? a : b; }
static int64_t imax(int64_t a, int64_t b) { return (a > b) ? a : b; }
static U128 isqrt_u128(U128 v);
static bool d128_isOddIntegral(D128 x);

D128 d128_pow_tte(D128 x, D128 y) { return d128_pow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, NULL); }

D128 d128_pow_rnd(D128 x, D128 y, Round rnd) { return d128_pow_rnd_ctxnull(x, y, rnd, NULL); }

D128 d128_pow_ctx(D128 x, D128 y, Context *ctx) { return d128_pow_rnd_ctxnull(x, y, ctx->round, ctx); }

D128 d128_pow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_pow_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    // Integer exponent -> pown. Covers y = 0 (-> 1 for any x), every integer
    // power, and zero/inf/nan bases with integer y (pown owns those classes).
    if (d128_isExactIntegral(y)) {
        int64_t n = d128_toInt64TowardZero_ctxnull(y, NULL);
        if (n > (int64_t)INT32_MIN && n <= (int64_t)INT32_MAX) {
            return d128_pown_rnd_ctxnull(x, (int)n, rounding, ctxnull);
        }
        return powHugeIntegerY(x, y, rounding, ctxnull);
    }

    // NaN operands (y is not an exact integer here).
    if (d128_isNAN(x) || d128_isNAN(y)) {
        // pow(1, qNaN) = 1 with no exception (IEEE 754-2019 §9.2).
        if (d128_isFNZ(x) && !d128_signFlag(x) && d128_isQNAN(y) &&
            cmpMagFnzFnz(x, D128_POW_ONE) == 0) {
            return d128_fromInt64(1);
        }
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }

    // x, y finite or infinite; y is non-integer (so y may be inf).
    if (d128_isZER(x)) {
        if (d128_isINF(y)) {
            // pow(+-0, +-inf): y > 0 -> +0, y < 0 -> +inf (no divideByZero).
            return (d128_signFlag(y)) ? D128_POS_INFINITY : d128_zero(false, 0);
        }
        return powZerFnz(y, ctxnull);
    }
    if (d128_isINF(x)) {
        if (d128_isINF(y)) { return powFnzInf(x, y); }
        return powInfFnz(y);
    }
    if (d128_isINF(y)) {
        return powFnzInf(x, y);
    }
    return powFnzFnz(x, y, rounding, ctxnull);
}

// pow(x, y) for an integer y outside pown's int32_t window (|y| >= 2^31): x's sign
// survives iff y is odd (IEEE 754-2019 Section 9.2.1); +/-0 and +/-1 take pown's cohorts.
// A finite non-zero |x| != 1 goes through powFromD48 with the result's sign; the
// result is never an exact decimal128 (PowHugeIntegerExponentWorkOrder.md HY-3).
static D128 powHugeIntegerY(D128 x, D128 y, Round rounding, Context *ctxnull) {
    if (d128_isNAN(x)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    bool neg = d128_signFlag(x) && d128_isOddIntegral(y);
    bool yNeg = d128_signFlag(y);
    if (d128_isZER(x)) {
        if (yNeg) {
            return ctxSignalDivByZero_ctxnull(ctxnull, neg);  // +-inf, divideByZero
        }
        return d128_zero(neg, d128_qExp(x) * 9999);           // pownZER's cohort (clamped)
    }
    if (d128_isINF(x)) {
        return (yNeg) ? d128_zero(neg, 0) : d128_infinity(neg);
    }
    // |x| == 1: pown's cohort, clamp(y*Q(x), -33, 0); |y| >= 2^31 and Q(x) <= 0.
    if (cmpMagFnzFnz(x, D128_POW_ONE) == 0) {
        int q = (d128_qExp(x) < 0 && !yNeg) ? -33 : 0;
        return d128_oneWithQExp(neg, q);
    }
    return powFromD48(x, y, 0, rounding, ctxnull, neg, true);
}

// pow(+/-0, y), y finite non-integer. Sign is always positive (y can't be odd).
static D128 powZerFnz(D128 y, Context *ctxnull) {
    if (d128_signFlag(y)) { return ctxSignalDivByZero_ctxnull(ctxnull, false); } // y < 0 -> +inf
    return d128_zero(false, 0);                                          // y > 0 -> +0
}

// pow(+/-inf, y), y finite non-integer.
static D128 powInfFnz(D128 y) {
    if (d128_signFlag(y)) { return d128_zero(false, 0); } // y < 0 -> +0
    return D128_POS_INFINITY;                             // y > 0 -> +inf
}

// pow(x, +/-inf), x finite non-zero or +/-inf.
static D128 powFnzInf(D128 x, D128 y) {
    if (d128_isFNZ(x) && cmpMagFnzFnz(x, D128_POW_ONE) == 0) { return d128_fromInt64(1); }
    bool xLessThanOne = d128_isFNZ(x) && d128_sciExp(x) < 0;
    bool yNeg = d128_signFlag(y);
    return (xLessThanOne != yNeg) ? d128_zero(false, 0) : D128_POS_INFINITY;
}

static D128 powFnzFnz(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // Negative base with non-integer exponent -> invalid.
    if (d128_signFlag(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull,
                                             INVALID_CAUSE_POWER_OF_NEG_BASE_NON_INTEGER_EXPONENT, D128_QNAN0);
    }
    // GDAS preferred exponent floor(y * Q(x)), taken by exact results only.
    int preferred = powPreferredQExp(x, y);
    return powFromD48(x, y, preferred, rounding, ctxnull, false, false);
}

// MARK: exact builders

static int powPreferredQExp(D128 x, D128 y) {
    int qX = d128_qExp(x);
    if (qX == 0) { return 0; }
    if (d128_sciExp(y) >= 5) { return (d128_signFlag(y)) ? Q_TINY : Q_MAX; }
    // y*Q(x) is exact in D48 (34 + 5 digits).
    D48 prod = d48_multiply(d48_fromD128(y, d128_signFlag(y)), d48_fromInt32(qX));
    D48 floored = d48_roundToIntegralTowardNegative(prod);
    int64_t l = d48_toLongOrMin(floored);
    return (int)imax(imin(l, Q_MAX), Q_TINY);
}

// pow(x, y) = 10^u, u = y*log10(x), over D48, rounded once. The D48 bound grows
// with |u|: log10(x)'s relative error ~E_LOG_D48 units becomes an absolute error
// |u|*1e-44 in u, a relative error ~= 2.3*|u|*1e-44 of 10^u: < 1000*|u| units.
// An ambiguous result goes to the exact rules (powExact, then the tiny-argument
// rule); one they don't decide is rounded as is (the documented 1-ulp gap).
// `sign` is the result's sign (true only for a negative base to an odd huge
// integer y). `integerY`: y is an integer with |y| >= 2^31, so x^y is never an
// exact decimal128 -- no exact rules, and a D48 u that lands on an integer is
// still Inexact (PowHugeIntegerExponentWorkOrder.md HY-3).
static D128 powFromD48(D128 x, D128 y, int preferred, Round rounding, Context *ctxnull,
                       bool sign, bool integerY) {
    D48 log10X48 = d48_logMagnitude(d48_fromD128(x, false), true);
    D48 u = d48_multiply(d48_fromD128(y, d128_signFlag(y)), log10X48);
    D128 t;
    if (integerY) {
        if (exp10Trivial(sign, u, rounding, ctxnull, &t)) {
            return d48_forceInexact(t, ctxnull);
        }
        Scaled s = exp10Scaled_d48(u);
        return finalizeScaled(sign, s.z, s.n, rounding, ctxnull);
    }
    // An integer u in range: x^y = 10^u exactly, at the preferred exponent
    // (pow(100, 0.5) = 10, not 1E+1). Non-integers read as INT64_MIN.
    int64_t l = d48_toLongOrMin(u);
    if ((l >= -6176) && (l <= 6144)) {
        return d48_exactWithPreferred(sign, u128_of(1), (int)l, preferred, rounding, ctxnull);
    }
    if (exp10Trivial(sign, u, rounding, ctxnull, &t)) { return t; }
    Scaled s = exp10Scaled_d48(u);
    U320 uMag = mulPow10_320(u320_fromDw0(1000), (int)imax(0, d48_sciExp(u) + 1));
    if (ambiguousScaled(s, add_320_320x320(E_EXP_D48, uMag))) {
        D128 r;
        if (powExact(x, y, preferred, rounding, ctxnull, &r)) { return r; }
        if (!d48_isZero(u) && (d48_sciExp(u) < TINY_SCI_EXP - 1)) {
            return d48_forceInexact(d48_onePlusTiny(!d48_signFlag(u), rounding, ctxnull), ctxnull);
        }
    }
    return finalizeScaled(sign, s.z, s.n, rounding, ctxnull);
}

// x^y when it is exactly a decimal128 value (D48ZigPrototypeWorkOrder.md Section 6.7),
// for x > 0 and y not an integer; false (no result) otherwise. Write y = m/n in lowest terms
// (n = 2^a2*5^a5 >= 2) and x = 2^A*5^B*w with w coprime to 10. x^y is a finite
// decimal iff n | A, n | B and w = r^n; then x^y = 2^(A*m/n)*5^(B*m/n)*r^m. For
// w > 1, r >= 3 and r^m < 10^34 bound n and m by 71, and m must be positive (a
// negative power of r doesn't terminate). Integer operations only; the result
// takes the exponent closest to `preferred` (pow's preferred exponent).
static bool powExact(D128 x, D128 y, int preferred, Round rounding, Context *ctxnull, D128 *out) {
    // y = +-cy*10^-k with cy free of trailing zeros, then reduced to m/n.
    U128 cy = d128_u128(y);
    int qy = d128_qExp(y);
    while (true) {
        int64_t r;
        U128 q = divSmall(cy, 10, &r);
        if (r != 0) { break; }
        cy = q;
        qy += 1;
    }
    if (qy >= 0) { return false; } // an integer y never reaches this path
    int k = -qy;
    int t2 = 0;
    while ((t2 < k) && ((cy.dw0 & 1) == 0)) {
        cy = shr_128_128(cy.dw0, cy.dw1, 1);
        t2 += 1;
    }
    int t5 = 0;
    while (t5 < k) {
        int64_t r;
        U128 q = divSmall(cy, 5, &r);
        if (r != 0) { break; }
        cy = q;
        t5 += 1;
    }
    U128 m = cy;
    int a2 = k - t2;
    int a5 = k - t5;
    // |A|, |B| < 2^14: a larger n divides them only when x = 1 (decided elsewhere).
    if ((a2 > 20) || (a5 > 10)) { return false; }
    int64_t n = (int64_t)1 << a2;
    int i = 0;
    while (i < a5) { n *= 5; i += 1; }

    // x = 2^A*5^B*w.
    U128 cx = d128_u128(x);
    int p2 = ctz128(cx);
    cx = shr_128_128(cx.dw0, cx.dw1, p2);
    int p5 = 0;
    while (true) {
        int64_t r;
        U128 q = divSmall(cx, 5, &r);
        if (r != 0) { break; }
        cx = q;
        p5 += 1;
    }
    int64_t A = (int64_t)p2 + d128_qExp(x);
    int64_t B = (int64_t)p5 + d128_qExp(x);
    if (((A % n) != 0) || ((B % n) != 0)) { return false; }

    // r^m, with w = r^n checked one root at a time (each step must be exact).
    U128 rm = u128_of(1);
    if (!u128_eq(cx, u128_of(1))) {
        bool mSmall = (m.dw1 == 0) && ((uint64_t)m.dw0 <= 71);
        if ((n > 71) || d128_signFlag(y) || !mSmall) { return false; }
        U128 r = cx;
        i = 0;
        while (i < a5) {
            if (!iroot5(r, &r)) { return false; }
            i += 1;
        }
        i = 0;
        while (i < a2) {
            U128 sq = isqrt_u128(r);
            U128 sq2 = mul_128_128x128(sq.dw0, sq.dw1, sq.dw0, sq.dw1); // sq < 2^64
            if (!u128_eq(sq2, r)) { return false; }
            r = sq;
            i += 1;
        }
        int64_t j = 0;
        while (j < m.dw0) {
            if (!mulBelow10e34(rm, r, &rm)) { return false; }
            j += 1;
        }
    }

    // x^y = 2^ap*5^bp*r^m = coeff*10^min(ap, bp). Swift computes ap = (A/n)*m in
    // Int128; here m can exceed 64 bits only when x = 2^A*5^B (r^m = 1). Then
    // ap or bp nonzero is at least 2^40 in size, so 2^dd / 5^-dd is over 34
    // digits or e is out of range: Swift's checks below reject it, as does this.
    int64_t aq = A / n;
    int64_t bq = B / n;
    int64_t ap, bp;
    bool mBig = (m.dw1 != 0) || ((uint64_t)m.dw0 > ((uint64_t)1 << 40));
    if (mBig) {
        if ((aq != 0) || (bq != 0)) { return false; }
        ap = 0;
        bp = 0;
    } else {
        int64_t mS = (d128_signFlag(y)) ? -m.dw0 : m.dw0;
        ap = aq * mS; // |aq| < 2^14, |mS| <= 2^40
        bp = bq * mS;
    }
    int64_t dd = ap - bp;
    if ((dd > 112) || (dd < -48)) { return false; } // 2^dd or 5^-dd alone is over 34 digits
    int64_t e = imin(ap, bp);
    if ((e < -6176 - 40) || (e > 6144 + 40)) { return false; } // fully out of range: the D48 path decides
    U128 f = u128_of(1);
    if (dd >= 0) {
        f = shl_128_128(1, 0, (int)dd);
    } else {
        i = 0;
        while (i < (int)(-dd)) { f = mul_128_128x128(f.dw0, f.dw1, 5, 0); i += 1; }
    }
    U128 coeff;
    if (!mulBelow10e34(rm, f, &coeff)) { return false; }
    *out = d48_exactWithPreferred(false, coeff, (int)e, preferred, rounding, ctxnull);
    return true;
}

bool d128_powExact_ctx(D128 x, D128 y, Context *ctx, D128 *out) {
    return powExact(x, y, powPreferredQExp(x, y), ctx->round, ctx, out);
}

// MARK: pow exactness (integer arithmetic on U128)

static U128 u128_of(int64_t dw0) { return fromLoHi_128_64x64(dw0, 0); }

static bool u128_eq(U128 a, U128 b) { return (a.dw0 == b.dw0) && (a.dw1 == b.dw1); }

// c / d for a small d, with the remainder in *rem.
static U128 divSmall(U128 c, int64_t d, int64_t *rem) {
    Quot128Rem64 qr = divRem_q128r64_128x64(c.dw0, c.dw1, d);
    *rem = qr.remDw0;
    return fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
}

// Trailing zero bits of a nonzero c.
static int ctz128(U128 c) { return (c.dw0 != 0) ? ctz_int_64(c.dw0) : 64 + ctz_int_64(c.dw1); }

// *out = a*b when the product is below 10^34; false on a wider product.
static bool mulBelow10e34(U128 a, U128 b, U128 *out) {
    U256 p = mul_256_128x128(a.dw0, a.dw1, b.dw0, b.dw1);
    if ((p.dw2 | p.dw3) != 0) { return false; }
    if (isGe_pow10_34_bool_128(p.dw0, p.dw1)) { return false; }
    *out = fromLoHi_128_64x64(p.dw0, p.dw1);
    return true;
}

// The exact integer fifth root of v, or false (no result): binary search over r < 7*10^6
// (r^5 < 10^34), so no floating point and at most 23 steps.
static bool iroot5(U128 v, U128 *out) {
    if (isGe_pow10_34_bool_128(v.dw0, v.dw1)) { return false; }
    int64_t lo = 0;
    int64_t hi = 7000000;
    U128 p5 = u128_of(0);
    while (lo < hi) {
        int64_t mid = (lo + hi + 1) >> 1;
        U128 sq = mul_128_64x64(mid, mid);                           // < 2^46
        U128 p = mul_128_128x128(sq.dw0, sq.dw1, sq.dw0, sq.dw1);     // mid^4 < 2^92
        p = mul_128_128x128(p.dw0, p.dw1, mid, 0);                    // mid^5 < 2^115
        if (cmp_int_128x128(p.dw0, p.dw1, v.dw0, v.dw1) <= 0) {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    U128 sq = mul_128_64x64(lo, lo);
    p5 = mul_128_128x128(sq.dw0, sq.dw1, sq.dw0, sq.dw1);
    p5 = mul_128_128x128(p5.dw0, p5.dw1, lo, 0);
    if (!u128_eq(p5, v)) { return false; }
    *out = u128_of(lo);
    return true;
}

// floor(sqrt(v)) for a U128, Newton from above.
static U128 isqrt_u128(U128 v) {
    U192 s = isqrt_320(u320_fromU192((U192){.dw0 = v.dw0, .dw1 = v.dw1, .dw2 = 0}));
    return fromLoHi_128_64x64(s.dw0, s.dw1);
}

bool d128_isExactIntegral(D128 x) {
    if (!d128_isFIN(x)) { return false; }
    if (d128_isZER(x)) { return true; }
    int q = d128_qExp(x);
    if (q >= 0) { return true; }
    int drop = -q;
    int digitLen = d128_digitLen(x);
    if (drop >= digitLen) { return false; } // |x| < 1, nonzero
    Quot128Residue qr = div_128_pow10_q128res(d128_u128(x), drop);
    return qr.residue == RESIDUE_EXACT;
}

// True iff x is an odd integer. The caller guarantees x is an exact integer.
static bool d128_isOddIntegral(D128 x) {
    int q = d128_qExp(x);
    if (q > 0) { return false; } // a multiple of 10
    U128 c = d128_u128(x);
    if (q == 0) { return (c.dw0 & 1) != 0; }
    Quot128Residue qr = div_128_pow10_q128res(c, -q);
    return (qr.quotDw0 & 1) != 0;
}

// MARK: ladder