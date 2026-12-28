// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// lgamma, tgamma, erf, erfc and trig functions in Base2Float (bid_base2_float_body.h): simple and slow, for what
// the fast paths do not decide. Included by bid_base2_float_kernel.c once for each width (384 and 768), on the arithmetic of
// bid_base2_float_body.h.
// Each operation is right to a few last bits; BASE2_FLOAT_SAFE_BIT_COUNT leaves 80 bits for all of them.

#define BASE2_FLOAT_SAFE_BIT_COUNT (64 * BN - 80)
#include "bid_base2_float_body.h"

static Base2Float W(exp)(Base2Float a) { // |a| below 2^20
    if (W(isZero)(&a) || (a.e < -64 * BN)) return W(add)(W(of)(1), a);
    int k = (int)floor(W(toDouble)(a.e < -900 ? W(of)(0) : a) * 1.4426950408889634 + 0.5);
    Base2Float r = W(sub)(a, W(scale)(W(mulw)(W(load)(BASE2_FLOAT_LN2, 0), (uint64_t)((k < 0) ? -k : k)), 0));
    if (k < 0) r = W(add)(a, W(mulw)(W(load)(BASE2_FLOAT_LN2, 0), (uint64_t)-k));
    r.e -= 12;
    Base2Float s = W(of)(1);
    int n = 64 * BN / 12;
    for (; n >= 1; n--) s = W(add)(W(of)(1), W(divw)(W(mul)(s, r), (uint64_t)n));
    for (int i = 0; i < 12; i++) s = W(sqr)(s);
    return W(scale)(s, k);
}

static Base2Float W(ln)(Base2Float a) { // a > 0
    int k = a.e;
    a.e = 0;
    if (W(toDouble)(a) < 0.7) {
        a.e = 1;
        k--;
    }
    Base2Float y = W(ofDouble)(log(W(toDouble)(a)));
    Base2Float t = W(sub)(W(mul)(a, W(exp)(W(negate)(y))), W(of)(1)), s = W(of)(0);
    if (!W(isZero)(&t)) {
        for (int n = 64 * BN / -t.e + 2; n >= 1; n--) {
            s = W(sub)(W(divw)(W(of)(1), (uint64_t)n), W(mul)(t, s));
        }
        s = W(mul)(s, t);
    }
    Base2Float l = W(mulw)(W(load)(BASE2_FLOAT_LN2, 0), (uint64_t)((k < 0) ? -k : k));
    l.neg = k < 0;
    // Near 1, where they would cancel, k is 0.
    return W(add)(l, W(add)(y, s));
}

// 0 <= a <= pi/2
static Base2Float W(sin)(Base2Float a) {
    Base2Float q = W(sqr)(a), s = W(of)(1);
    int n = 12 * BN + 12;
    for (; n >= 1; n--) s = W(sub)(W(of)(1), W(divw)(W(mul)(q, s), (uint64_t)(2 * n * (2 * n + 1))));
    return W(mul)(a, s);
}

// sin(pi f) for 0 < f <= 1/2
static Base2Float W(sinpi)(Base2Float f) { return W(sin)(W(mul)(W(load)(BASE2_FLOAT_PI, 2), f)); }

// ln Gamma(x + m) and x (x + 1) ... (x + m - 1), for x > 0 and some m.
static Base2Float W(stirling)(Base2Float x, Base2Float *product) {
    const int NEED = 10 * BN, TERMS = 10 * BN + 10;
    Base2Float p = W(of)(1);
    if ((x.e < 0) || ((x.e < 20) && (W(toDouble)(x) < NEED))) {
        int m = NEED - ((x.e < 0) ? 0 : (int)W(toDouble)(x));
        for (int i = 0; i < m; i++) p = W(mul)(p, W(add)(x, W(of)(i)));
        x = W(add)(x, W(of)(m));
    }
    *product = p;
    // B(2k) = (-1)^(k-1) 2k T(k) / (4^k (4^k - 1)), T being the tangent numbers
    Base2Float t[10 * 12 + 12];
    t[1] = W(of)(1);
    for (int k = 2; k <= TERMS; k++) t[k] = W(mulw)(t[k - 1], (uint64_t)(k - 1));
    for (int k = 2; k <= TERMS; k++) {
        for (int j = k; j <= TERMS; j++) {
            Base2Float u = W(mulw)(t[j], (uint64_t)(j - k + 2));
            t[j] = (j == k) ? u : W(add)(W(mulw)(t[j - 1], (uint64_t)(j - k)), u);
        }
    }
    Base2Float ix = W(inv)(x), ix2 = W(sqr)(ix), s = W(of)(0);
    for (int k = TERMS; k >= 1; k--) {
        // B(2k) / (2k (2k - 1)) = +- T / ((2k - 1) 4^k (4^k - 1))
        Base2Float d = W(sub)(W(scale)(W(of)(1), 2 * k), W(of)(1));
        Base2Float c = W(scale)(W(divw)(W(div)(t[k], d), (uint64_t)(2 * k - 1)), -2 * k);
        c.neg = (k & 1) == 0;
        s = W(add)(c, W(mul)(ix2, s));
    }
    s = W(mul)(s, ix);
    Base2Float l = W(ln)(x);
    Base2Float r = W(mul)(W(sub)(x, W(scale)(W(of)(1), -1)), l);
    r = W(add)(W(sub)(r, x), W(load)(BASE2_FLOAT_HALF_LN_2PI, 0));
    return W(add)(r, s);
}

// Rounds v, whose error is below 2^(v.e - safe). False when undecided.
static bool W(round)(Base2Float v, int safe, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    if (W(isZero)(&v) || ((safe < 130) && (BN != 12))) return false;
    bool neg = v.neg;
    v.neg = false;
    int d = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    for (int tries = 0; tries < 4; tries++) {
        Base2Float y = W(pow10)(v, 33 - d);
        if ((y.e < 100) || (y.e > 127)) return false; // y is near 10^33 to 10^34
        uint64_t o[BN + 2];
        uint64_t a[BN + 2] = {0};
        for (int i = 0; i < BN; i++) a[i] = y.w[i];
        // the value is a / 2^(64 BN - y.e): the integer, and the 256 bits below it
        shr_u64Array(o, 6, a, BN, 64 * BN - y.e - 256 < 0 ? 0 : 64 * BN - y.e - 256);
        u128 z = pack_128_64x64(o[5], o[4]);
        if (z >= 10 * powerOfTen128(33)) {
            d++;
            continue;
        }
        if (z < powerOfTen128(33)) {
            d--;
            continue;
        }
        uint64_t f[4] = {o[0] << 1, (o[1] << 1) | (o[0] >> 63), (o[2] << 1) | (o[1] >> 63), (o[3] << 1) | (o[2] >> 63)};
        int window = safe - y.e;
        if (window > 250) window = 250;
        uint64_t ones = ~UINT64_C(0), all0 = 0, all1 = ones;
        for (int left = window - 1, i = 3; (left > 0) && (i >= 0); left -= 64, i--) {
            uint64_t mask = (left >= 64) ? ones : ~(ones >> left);
            all0 |= f[i] & mask;
            all1 &= f[i] | ~mask;
        }
        if (((window < 8) || (all0 == 0) || (all1 == ones)) && (BN != 12)) return false; // 12: as it is
        *res = d128bid_wide_result(neg, z, d - 33, (o[3] >> 63) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rnd_mode, pfpsf);
        return true;
    }
    return false;
}

// x = c * 10^q, not 0 or a pole. frac is its distance to the nearest integer, n.
static bool W(gamma)(bool log, bool xneg, u128 c, int q, u128 fracC, int fracQ, bool odd, _IDEC_round rnd_mode,
                     _IDEC_flags *pfpsf, BID_UINT128 *res) {
    Base2Float x = W(pow10)(W(of128)(c), q), p, sine = W(of)(1);
    Base2Float a = x;
    if (xneg) { // Gamma(x) = -pi / (|x| sin(pi |x|) Gamma(|x|)), and Gamma(|x|) = e^l / p
        sine = W(sinpi)(W(pow10)(W(of128)(fracC), fracQ));
    }
    Base2Float l = W(stirling)(a, &p);
    Base2Float f = W(div)(W(mul)(x, sine), W(load)(BASE2_FLOAT_PI, 2));
    if (!log) {
        Base2Float v = xneg ? W(div)(p, W(mul)(f, W(exp)(l))) : W(div)(W(exp)(l), p);
        // the sign is that of -1 / sin(pi |x|), and odd says floor |x| is
        v.neg = xneg && !odd;
        return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT, rnd_mode, pfpsf, res);
    }
    Base2Float lp = W(ln)(xneg ? W(div)(p, f) : W(inv)(p)), v;
    v = xneg ? W(sub)(lp, l) : W(add)(l, lp);
    int big = (lp.e > l.e) ? lp.e : l.e;
    if (big < 10) big = 10;
    return !W(isZero)(&v) && W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT - (big - v.e), rnd_mode, pfpsf, res);
}

// |x| < 120
static bool W(erfs)(bool complement, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                    BID_UINT128 *res) {
    Base2Float x = W(pow10)(W(of128)(c), q), x2 = W(sqr)(x), one = W(of)(1), v;
    Base2Float ex = (x2.e < -64 * BN) ? one : W(exp)(W(negate)(x2));
    Base2Float g = W(mul)(ex, W(load)(BASE2_FLOAT_INV_SQRT_PI, 0)); // e^-x^2 / sqrt(pi)
    int safe = BASE2_FLOAT_SAFE_BIT_COUNT;
    bool tail = complement && !xneg && (x.e > 0) && (W(toDouble)(x) > 9);
    if (tail) {
        double dx = W(toDouble)(x);
        int n = (int)(44.4 * BN * 44.4 * BN / (8 * dx * dx)) + 30;
        Base2Float f = x;
        for (int k = n; k >= 1; k--) f = W(add)(x, W(div)(W(scale)(W(of)(k), -1), f));
        v = W(div)(g, f);
    } else {
        // erf = 2 g x (1 + 2x^2/3 (1 + 2x^2/5 (1 + ...)))
        Base2Float s = one, y = W(scale)(x2, 1);
        double d2 = (x2.e > -900) ? W(toDouble)(x2) : 0;
        int n = (int)(3 * d2) + 64 * BN / 2;
        if (x2.e < 0) n = 64 * BN / (1 - x2.e) + 8;
        for (; n >= 1; n--) s = W(add)(one, W(divw)(W(mul)(y, s), (uint64_t)(2 * n + 1)));
        v = W(scale)(W(mul)(W(mul)(g, x), s), 1);
        v.neg = xneg;
        if (complement) {
            v = W(sub)(one, v);
            safe = BASE2_FLOAT_SAFE_BIT_COUNT + v.e - 1;
        }
    }
    return W(round)(v, safe, rnd_mode, pfpsf, res);
}

// x / pi, plus 1/2 if asked, is k + f. Returns f's distance to the nearest integer, whether
// k is odd, whether f is above 1/2, and 1/2 less that distance. |x| = c * 10^q >= 10^-21.
// The 7 words beyond BN cover 126 bits that a distance can lose, 70 for a small x, and c's 113.
static Base2Float W(turns)(u128 c, int q, bool plusHalf, bool *odd, bool *above, Base2Float *toHalf) {
    uint64_t w[BASE2_FLOAT_INV_PI_WORDS + 2], cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)};
    int n = BN + 7 + ((q > 0) ? q * 10 / 192 + 1 : 0); // log2(10) / 64 is below 10 / 192
    mul_u64Array(w, BASE2_FLOAT_INV_PI + BASE2_FLOAT_INV_PI_WORDS - n, n, cw, 2);
    for (; q < 0; q += 19) {
        int t = (q > -19) ? -q : 19;
        uint64_t r = 0;
        for (int i = n + 1; i >= 0; i--) w[i] = udiv128_pow10(r, w[i], t, &r);
        if (q > -19) break;
    }
    for (; q > 0; q -= 19) { // only the lowest word of the integer is kept
        uint64_t t = p10lo((q < 19) ? q : 19), carry = 0;
        for (int i = 0; i <= n; i++) {
            u128 v = (u128)w[i] * t + carry;
            w[i] = (uint64_t)v;
            carry = (uint64_t)(v >> 64);
        }
    }
    if (plusHalf) w[n] += addCarry64(0, w[n - 1], UINT64_C(1) << 63, &w[n - 1]);
    *odd = (w[n] & 1) != 0;
    *above = (w[n - 1] >> 63) != 0;
    if (*above) neg_u64Array(w, n);
    Base2Float d = W(norm)(w, n, 0, false);
    neg_u64Array(w, n);
    w[n - 1] ^= UINT64_C(1) << 63;
    *toHalf = W(norm)(w, n, 0, false);
    return d;
}

static bool W(trig)(TrigFunction fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bool odd, above;
    Base2Float toHalf, v = W(sinpi)(W(turns)(c, q, fn == TRIG_FUNCTION_COS, &odd, &above, &toHalf));
    if (fn == TRIG_FUNCTION_TAN) v = W(div)(v, W(sinpi)(toHalf));
    v.neg = (fn == TRIG_FUNCTION_SIN) ? (xneg != odd) : (fn == TRIG_FUNCTION_COS) ? odd : (xneg != above);
    return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT, rnd_mode, pfpsf, res);
}

// atan t, for 0 <= t <= 1: y + atan((t cos y - sin y) / (cos y + t sin y)), y = atan t in double.
// A t below 2^-64 BN is its own arctangent to more than BN words (atan t = t - t^3/3 + ...), as in
// decimal128-c 853412f.
static Base2Float W(atan)(Base2Float t) {
    if (W(isZero)(&t) || (t.e < -64 * BN)) return t;
    Base2Float y = W(ofDouble)(atan(W(toDouble)(t)));
    if (!W(isZero)(&y)) {
        Base2Float sn = W(sin)(y), cs = W(sin)(W(sub)(W(load)(BASE2_FLOAT_PI, 1), y));
        t = W(div)(W(sub)(W(mul)(t, cs), sn), W(add)(cs, W(mul)(t, sn)));
    }
    if (W(isZero)(&t)) return y;
    Base2Float q = W(sqr)(t), s = W(of)(0); // t is below 2^-45
    for (int n = 64 * BN / (-2 * t.e) + 2; n >= 0; n--) {
        s = W(sub)(W(divw)(W(of)(1), (uint64_t)(2 * n + 1)), W(mul)(q, s));
    }
    return W(add)(y, W(mul)(t, s));
}

// The angle of the point (xc 10^xq, yc 10^yq), or with -xc if left. Not both are 0. For asin
// and acos, where one is at most 1, the other is the root of 1 - its square.
static bool W(angle)(ArcFunction fn, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, _IDEC_round rnd_mode,
                     _IDEC_flags *pfpsf, BID_UINT128 *res) {
    Base2Float y = W(pow10)(W(of128)(yc), yq), x = W(pow10)(W(of128)(xc), xq), one = W(of)(1);
    if (fn != ARC_FUNCTION_ATAN2) {
        Base2Float a = (fn == ARC_FUNCTION_ASIN) ? y : x;
        u128 c = (fn == ARC_FUNCTION_ASIN) ? yc : xc;
        int q = (fn == ARC_FUNCTION_ASIN) ? yq : xq;
        Base2Float less = W(sub)(one, a);
        if ((q <= 0) && (q >= -34)) less = W(pow10)(W(of128)(bid_ten(-q) - c), q); // exact, for a near 1
        Base2Float root = W(sqrt)(W(mul)(less, W(add)(one, a)));
        if (fn == ARC_FUNCTION_ASIN) x = root;
        else y = root;
    }
    Base2Float d = W(sub)(x, y), v;
    if (d.neg) {
        v = W(sub)(W(load)(BASE2_FLOAT_PI, 1), W(atan)(W(div)(x, y)));
    } else {
        v = W(atan)(W(div)(y, x));
    }
    if (left) v = W(sub)(W(load)(BASE2_FLOAT_PI, 2), v);
    v.neg = neg;
    return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT, rnd_mode, pfpsf, res);
}

// |x| = c 10^q, below 10^5 for sinh and cosh.
static bool W(hyperbolic)(HyperbolicFunction fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    Base2Float x = W(pow10)(W(of128)(c), q), one = W(of)(1), v;
    int safe = BASE2_FLOAT_SAFE_BIT_COUNT;
    if ((fn == HYPERBOLIC_FUNCTION_SINH) || (fn == HYPERBOLIC_FUNCTION_COSH) || (fn == HYPERBOLIC_FUNCTION_TANH)) {
        Base2Float e = W(exp)(x), i = W(inv)(e), sum = W(add)(e, i), diff = W(sub)(e, i);
        if (fn != HYPERBOLIC_FUNCTION_COSH) safe -= e.e - diff.e; // for a small x
        v = (fn == HYPERBOLIC_FUNCTION_TANH) ? W(div)(diff, sum) : W(scale)((fn == HYPERBOLIC_FUNCTION_SINH) ? diff : sum, -1);
    } else {
        u128 unit = ((q <= 0) && (q >= -34)) ? bid_ten(-q) : 0; // for |x - 1| exactly, for x near 1
        Base2Float less = (unit != 0) ? W(pow10)(W(of128)((c > unit) ? c - unit : unit - c), q) : W(sub)(x, one);
        less.neg = false;
        if (fn == HYPERBOLIC_FUNCTION_ATANH) {
            v = W(scale)(W(ln)(W(div)(W(add)(one, x), less)), -1);
        } else {
            Base2Float sq = (fn == HYPERBOLIC_FUNCTION_ACOSH) ? W(mul)(less, W(add)(x, one)) : W(add)(W(sqr)(x), one);
            v = W(ln)(W(add)(x, W(sqrt)(sq)));
        }
        if (v.e < 0) safe += v.e - 1; // the logarithm of a value near 1
    }
    v.neg = neg;
    return W(round)(v, safe, rnd_mode, pfpsf, res);
}

// e^x, 2^x, 10^x or e^x - 1 for |x| = c 10^q below 10^5, and for e^x - 1 not below 2^-16
static bool W(power)(FixedFn fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    Base2Float u = W(pow10)(W(of128)(c), q);
    if (fn == FIXED_EXP2) u = W(mul)(u, W(load)(BASE2_FLOAT_LN2, 0));
    if (fn == FIXED_EXP10) u = W(mul)(u, W(ln)(W(of)(10)));
    u.neg = neg;
    Base2Float v = W(exp)(u);
    int safe = BASE2_FLOAT_SAFE_BIT_COUNT - ((u.e > 0) ? u.e : 0);
    if (fn == FIXED_EXPM1) {
        int e = (v.e > 1) ? v.e : 1;
        v = W(sub)(v, W(of)(1));
        safe -= e - v.e;
    }
    return W(round)(v, safe, rnd_mode, pfpsf, res);
}

// x^y for x = c 10^q other than 1, with |y ln x| below 2^15
static bool W(pow)(bool resultNeg, u128 c, int q, bool yneg, u128 yc, int yq, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                   BID_UINT128 *res) {
    Base2Float l;
    u128 unit = ((q <= 0) && (q >= -34)) ? bid_ten(-q) : 0, d = (c > unit) ? c - unit : unit - c;
    if ((unit != 0) && (d < (unit >> 16))) { // ln(1 + t)
        Base2Float t = W(pow10)(W(of128)(d), q), s = W(of)(0);
        t.neg = c < unit;
        for (int n = 64 * BN / -t.e + 2; n >= 1; n--) {
            s = W(sub)(W(divw)(W(of)(1), (uint64_t)n), W(mul)(t, s));
        }
        l = W(mul)(s, t);
    } else {
        l = W(ln)(W(pow10)(W(of128)(c), q));
    }
    Base2Float u = W(pow10)(W(mul)(l, W(of128)(yc)), yq);
    u.neg = u.neg != yneg;
    Base2Float v = W(exp)(u);
    v.neg = resultNeg;
    // ln x can have lost 20 bits outside of the series
    return W(round)(v, BASE2_FLOAT_SAFE_BIT_COUNT - 20 - ((u.e > 0) ? u.e : 0), rnd_mode, pfpsf, res);
}

#undef BASE2_FLOAT_SAFE_BIT_COUNT
#undef BASE2_FLOAT_CAT2
#undef BASE2_FLOAT_CAT
#undef W
#undef Base2Float
#undef BASE2_FLOAT_TYPE
#undef BASE2_FLOAT_TYPE2
