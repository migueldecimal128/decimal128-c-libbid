// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Trig and hyperbolic functions: special and tiny values. The rest is in fixed point
// (bid_fixed_trig.c, bid_fixed_hyperbolic.c) or, when its error bound does not decide the rounding, in bid_base2_float_kernel_body.h.
#include "bid_fixed_hyperbolic.h"
#include "bid_fixed_trig.h"
#include "bid_trig_tables.h"
#include "bid_base2_float_kernel.h"

BID_UINT128 d128bid_sin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_cos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_tan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_asin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_acos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_atan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_atan2(BID_UINT128 y, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_cosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_tanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_asinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_acosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_atanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// c * 10^q, and less or more by a relative 10^-38 at most. c is nonzero.
static BID_UINT128 nudged(bool neg, u128 c, int q, bool more, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int k = 36 - bid_digits(c);
    u128 z = c;
    for (int i = 0; i < k; i++) z *= 10;
    return d128bid_wide_result(neg, more ? z : z - 1, q - k, more ? RESIDUE_LT_HALF : RESIDUE_GT_HALF, rnd_mode, pfpsf);
}

// An exact zero: its preferred exponent is 0 (IEEE 754-2019 9.2.2).
static BID_UINT128 zero(uint64_t sign) { return bid_pack(sign, 6176, 0); }

static BID_UINT128 invalid(_IDEC_flags *pfpsf) {
    *pfpsf |= BID_INVALID;
    return bid_make(0, (int64_t)BID_NAN_HI);
}

// sin, cos and tan, after decimal128-c 4c4a943 (core/src/D128Trig.c): for |x| below 10^-20, x
// nudged toward zero (sin, x - x^3/6) or away from it (tan, x + x^3/3), and 1 nudged down (cos,
// 1 - x^2/2); the rest in fixed point (bid_fixed_trig.c) for |x| below 10^38, with a 4-word series
// behind it for |x| below 10^-3, and otherwise, or when its error bound does not decide the
// rounding, in the base-2 float kernel, whose reduction takes any exponent: correctly rounded.
static BID_UINT128 trig(TrigFunction fn, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    if (bid_isInf(x)) return invalid(pfpsf);
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    uint64_t sign = x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN;
    int q = bid_qExp(x);
    if (c == 0) {
        return (fn == TRIG_FUNCTION_COS) ? bid_pack(0, 6176, 1) : zero(sign);
    }
    int n = bid_digits(c);
    // |x| below 10^-20: x - x^3/6, x + x^3/3, or 1 - x^2/2
    if (q + n <= -20) {
        if (fn == TRIG_FUNCTION_COS) return nudged(false, 1, 0, false, rnd_mode, pfpsf);
        return nudged(sign != 0, c, q, fn == TRIG_FUNCTION_TAN, rnd_mode, pfpsf);
    }
    BID_UINT128 r;
    if ((q + n <= 38) && d128bid_fixed_trig(fn, sign != 0, c, q, rnd_mode, pfpsf, &r)) return r;
    if ((q + n <= -3) && d128bid_fixed_trig_near_zero(fn, sign != 0, c, q, rnd_mode, pfpsf, &r)) return r;
    return d128bid_base2FloatTrig(fn, sign != 0, c, q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_sin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(TRIG_FUNCTION_SIN, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_cos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(TRIG_FUNCTION_COS, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_tan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(TRIG_FUNCTION_TAN, x, rnd_mode, pfpsf); }

// asin, acos, atan and atan2, after decimal128-c 853412f (core/src/D128InverseTrig.c): the angle of a
// point, in fixed point (bid_fixed_trig.c) or, when its error bound does not decide the rounding, in
// the base-2 float kernel. Tiny arguments: asin x = x + x^3/6 + ... is x nudged away from zero,
// atan x = x - x^3/3 + ... toward it; a tiny y/x makes atan2 a nudge of y/x, of pi or of pi/2.

// A constant c 10^q given by its first 34 digits and whether the rest is above a half: nudged (by
// less than a tenth of a unit) by a term too small to cross a half, rounded.
static BID_UINT128 constant(bool neg, u128 c, int q, bool aboveHalf, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (aboveHalf) return d128bid_nudge(neg, c + 1, q, false, rnd_mode, pfpsf);
    return d128bid_nudge(neg, c, q, true, rnd_mode, pfpsf);
}

static BID_UINT128 halfPi(bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return constant(neg, TRIG_DEC_PI_OVER_2_C, -33, TRIG_DEC_PI_OVER_2_ABOVE_HALF, rnd_mode, pfpsf);
}

static BID_UINT128 fullPi(bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return constant(neg, TRIG_DEC_PI_C, -33, TRIG_DEC_PI_ABOVE_HALF, rnd_mode, pfpsf);
}

// y/x = yc 10^yq / (xc 10^xq) as z 10^e, z of 36 digits (35 if it is 10^35 less 1) and the
// remainder: true when the quotient is exact. Long division, digit by digit.
static bool quotient(u128 *zOut, int *eOut, u128 yc, int yq, u128 xc, int xq) {
    unsigned digits[34];
    int ny = 0;
    for (u128 t = yc; t != 0; ny++) {
        uint64_t r;
        t = bid_divPow10(t, 1, &r);
        digits[ny] = (unsigned)r;
    }
    u128 z = 0, r = 0, limit = bid_ten(35);
    int e = yq - xq;
    for (int i = ny - 1;; i--) {
        unsigned d = 0;
        if (i >= 0) {
            d = digits[i];
        } else if (z >= limit) {
            break;
        } else {
            e--;
        }
        r = r * 10 + d; // below 10 xc, under 2^117
        unsigned qd = 0;
        while (r >= xc) {
            r -= xc;
            qd++;
        }
        z = z * 10 + qd;
    }
    *zOut = z;
    *eOut = e;
    return r == 0;
}

// z 10^e, a little more (when !exact: z is y/x cut short) or a little less (exact: z less 1 and
// above a half), rounded.
static BID_UINT128 quotientRounded(bool neg, u128 z, int e, bool exact, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (exact) z--;
    return d128bid_wide_result(neg, z, e, exact ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rnd_mode, pfpsf);
}

// The angle of the point ((-1)^left xc 10^xq, yc 10^yq), both nonzero and finite, with the sign
// neg, in radians; not an exact result.
static BID_UINT128 angle(bool neg, bool left, u128 yc, int yq, u128 xc, int xq, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int delta = (yq + bid_digits(yc)) - (xq + bid_digits(xc)); // y/x in (10^(delta - 1), 10^(delta + 1))
    BID_UINT128 r;
    if (delta >= 40) return halfPi(neg, rnd_mode, pfpsf); // pi/2 less (or, left, more) x/y, below 10^-39
    if (delta <= -40) { // y/x below 10^-39
        if (left) return fullPi(neg, rnd_mode, pfpsf); // pi less it
        // y/x less a relative 10^-78 at most: 36 digits leave it on the same side of each half
        u128 z;
        int e;
        bool exact = quotient(&z, &e, yc, yq, xc, xq);
        return quotientRounded(neg, z, e, exact, rnd_mode, pfpsf);
    }
    if (d128bid_fixed_angle(false, neg, left, yc, xc, yq - xq, 0, rnd_mode, pfpsf, &r)) return r;
    if (!left && (delta <= -3) && d128bid_fixed_arc_near_zero(false, neg, yc, xc, yq - xq, rnd_mode, pfpsf, &r)) return r;
    if (!left && (delta <= -19)) {
        // A y/x below 10^-18 that is exact in 36 digits leaves atan(y/x) = y/x (1 - (y/x)^2/3 + ...)
        // too near it for the fixed-point bound; it is y/x nudged down.
        u128 z;
        int e;
        if (quotient(&z, &e, yc, yq, xc, xq)) return quotientRounded(neg, z, e, true, rnd_mode, pfpsf);
    }
    return d128bid_base2FloatAngle(ARC_FUNCTION_ATAN2, neg, left, yc, yq, xc, xq, rnd_mode, pfpsf);
}

// asin or acos
static BID_UINT128 arc(bool sine, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    if (bid_isInf(x)) return invalid(pfpsf);
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    int q = bid_qExp(x);
    if (c == 0) return sine ? zero(x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN) : halfPi(false, rnd_mode, pfpsf);
    int n = bid_digits(c), sci = q + n;
    if (sci >= 1) { // |x| >= 1
        if ((sci > 1) || (c != bid_ten(n - 1))) return invalid(pfpsf);
        if (sine) return halfPi(neg, rnd_mode, pfpsf); // +-1
        if (!neg) return zero(0);
        return fullPi(false, rnd_mode, pfpsf);
    }
    if (!sine) {
        // pi/2 less x, x below a thousandth of a unit of pi/2's last digit
        if (sci <= -36) return halfPi(false, rnd_mode, pfpsf);
    } else if (sci <= -20) {
        return nudged(neg, c, q, true, rnd_mode, pfpsf); // x + x^3/6
    }
    BID_UINT128 r;
    if (d128bid_fixed_arc_sin_cos(!sine, false, neg, c, q, rnd_mode, pfpsf, &r)) return r;
    if (sine && (sci <= -3) && d128bid_fixed_arc_near_zero(true, neg, c, 1, q, rnd_mode, pfpsf, &r)) return r;
    if (!sine) return d128bid_base2FloatAngle(ARC_FUNCTION_ACOS, false, neg, 0, 0, c, q, rnd_mode, pfpsf);
    return d128bid_base2FloatAngle(ARC_FUNCTION_ASIN, neg, false, c, q, 0, 0, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_asin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return arc(true, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_acos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return arc(false, x, rnd_mode, pfpsf); }

BID_UINT128 d128bid_atan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    if (bid_isInf(x)) return halfPi(neg, rnd_mode, pfpsf);
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    if (c == 0) return zero(x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN);
    int q = bid_qExp(x);
    if (q + bid_digits(c) <= -20) return nudged(neg, c, q, false, rnd_mode, pfpsf); // x - x^3/3
    return angle(neg, false, c, q, 1, 0, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_atan2(BID_UINT128 y, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(y)) {
        if (bid_isSNaN(x)) *pfpsf |= BID_INVALID;
        return bid_quiet(y, pfpsf);
    }
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    bool neg = (y.w[BID_HIGH_128W] >> 63) != 0, left = (x.w[BID_HIGH_128W] >> 63) != 0, yinf = bid_isInf(y), xinf = bid_isInf(x);
    y = bid_canonical(y);
    x = bid_canonical(x);
    u128 yc = bid_coeff(y), xc = bid_coeff(x);
    int yq = bid_qExp(y), xq = bid_qExp(x);
    // IEEE 754-2019 9.2.1's special cases: constants, inexact unless 0
    if (!yinf && (yc == 0)) {
        if (!left) return zero((uint64_t)neg << 63);
        return fullPi(neg, rnd_mode, pfpsf);
    }
    if (yinf) {
        if (xinf) {
            if (left) return constant(neg, TRIG_DEC_3PI_OVER_4_C, -33, TRIG_DEC_3PI_OVER_4_ABOVE_HALF, rnd_mode, pfpsf);
            return constant(neg, TRIG_DEC_PI_OVER_4_C, -34, TRIG_DEC_PI_OVER_4_ABOVE_HALF, rnd_mode, pfpsf);
        }
        return halfPi(neg, rnd_mode, pfpsf);
    }
    if (xinf) {
        if (!left) return zero((uint64_t)neg << 63);
        return fullPi(neg, rnd_mode, pfpsf);
    }
    if (xc == 0) return halfPi(neg, rnd_mode, pfpsf);
    return angle(neg, left, yc, yq, xc, xq, rnd_mode, pfpsf);
}

static BID_UINT128 hyper(HyperbolicFunction fn, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0, inf = bid_isInf(x);
    uint64_t sign = x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN;
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    int q = bid_qExp(x);
    if (inf) {
        if ((fn == HYPERBOLIC_FUNCTION_ATANH) || ((fn == HYPERBOLIC_FUNCTION_ACOSH) && neg)) return invalid(pfpsf);
        if (fn == HYPERBOLIC_FUNCTION_TANH) return bid_pack(sign, 6176, 1);
        if (fn == HYPERBOLIC_FUNCTION_COSH) sign = 0;
        return bid_make(0, (int64_t)(sign | BID_INF_HI));
    }
    if (c == 0) {
        if (fn == HYPERBOLIC_FUNCTION_COSH) return bid_pack(0, 6176, 1);
        if (fn == HYPERBOLIC_FUNCTION_ACOSH) return invalid(pfpsf);
        return zero(sign);
    }
    int n = bid_digits(c);
    if ((fn == HYPERBOLIC_FUNCTION_ACOSH) || (fn == HYPERBOLIC_FUNCTION_ATANH)) {
        bool one = (q + n == 1) && (c == bid_ten(n - 1)), below = q + n < 1;
        if (one && (fn == HYPERBOLIC_FUNCTION_ATANH)) {
            *pfpsf |= 4; // divide by zero
            return bid_make(0, (int64_t)(sign | BID_INF_HI));
        }
        if (one && !neg) return zero(0);
        if ((fn == HYPERBOLIC_FUNCTION_ATANH) ? !below : (below || neg)) return invalid(pfpsf);
    }
    if (q + n <= -20) { // 1 + x^2/2, or x and a term in x^3
        if (fn == HYPERBOLIC_FUNCTION_COSH) return nudged(false, 1, 0, true, rnd_mode, pfpsf);
        return nudged(neg, c, q, (fn == HYPERBOLIC_FUNCTION_SINH) || (fn == HYPERBOLIC_FUNCTION_ATANH), rnd_mode, pfpsf);
    }
    if ((fn == HYPERBOLIC_FUNCTION_TANH) && (q + n > 2)) return nudged(neg, 1, 0, false, rnd_mode, pfpsf); // 1 - 2 e^-2x
    if (fn == HYPERBOLIC_FUNCTION_COSH) neg = false;
    if (((fn == HYPERBOLIC_FUNCTION_SINH) || (fn == HYPERBOLIC_FUNCTION_COSH)) && (q + n > 5)) { // overflow
        return d128bid_wide_result(neg, powerOfTen128(33), 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    BID_UINT128 r;
    if (d128bid_fixed_hyper(fn, neg, c, q, rnd_mode, pfpsf, &r)) return r;
    return d128bid_base2FloatHyperbolic(fn, neg, c, q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_sinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(HYPERBOLIC_FUNCTION_SINH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_cosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(HYPERBOLIC_FUNCTION_COSH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_tanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(HYPERBOLIC_FUNCTION_TANH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_asinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(HYPERBOLIC_FUNCTION_ASINH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_acosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(HYPERBOLIC_FUNCTION_ACOSH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_atanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(HYPERBOLIC_FUNCTION_ATANH, x, rnd_mode, pfpsf); }
