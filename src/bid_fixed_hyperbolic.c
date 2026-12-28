// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// sinh, cosh, tanh, asinh, acosh and atanh in fixed point: decimal128-c e8ef54e
// (core/src/FixedPointHyperbolic.c), on this library's expCore and lnCore (bid_explog.h).
#include "bid_fixed_hyperbolic.h"

#include <math.h> // floor, frexp, ldexp, sqrt

#include "bid_explog.h" // toFixed, expCore, expFixed, lnCore, addMultiple, words_*

#define BN 4
#include "bid_wide_arith_impl.h"

// Error bounds. A value v with a relative error below 2^-R, rounded to 34 digits (v below 10^34
// units, 10^34 < 2^113), is off by less than 2^(113 - R) of a unit: d128bid_fixed_decimal's window
// is R - 114. expCore's e^|x| = y 10^k has y in [1, 10) and an error below 6 of its 188 fraction
// bits, a relative error below 2^-185.4; the 4-word arithmetic adds a few in 2^-250 at each step.
// lnCore's s = ln v has an absolute error below 6 of its 192 fraction bits, 2^-189.4, all told.

// |x| = c 10^q as a 4-word number, from c times or divided by 19 digits at a time: |q| at most 76.
static bf decimalValue(u128 c, int q) { return X(pow10)(X(of128)(c), q); }

// y 10^k from expCore: y has 188 fraction bits.
static bf expValue(F3 y, int k) {
    uint64_t w[5] = {0, 0, y.w[0], y.w[1], y.w[2]};
    return X(pow10)(X(norm)(w, 5, 4, false), k);
}

// v, at least 10^-42 and below 2^128, rounded, its error being below 2^-window of a unit.
static bool roundValue(bf v, int window, bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    if (window < 20) return false;
    uint64_t m[5] = {0, v.w[0], v.w[1], v.w[2], v.w[3]}; // v = m / 2^(320 - v.e)
    int guess = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    u128 z;
    bool aboveHalf;
    if (!d128bid_fixed_decimal(m, 5, 320 - v.e, &guess, window, &z, &aboveHalf)) return false;
    *res = d128bid_fixed_rounded(neg, z, aboveHalf, guess - 33, rnd_mode, pfpsf);
    return true;
}

// s = ln v, for v at least 1: 192 fraction bits and a whole word.
static void lnOfValue(bf v, uint64_t s[4]) {
    // v = 2^(e - 1) (1 + f), f being the 192 bits after the first
    uint64_t f[3] = {(v.w[1] << 1) | (v.w[0] >> 63), (v.w[2] << 1) | (v.w[1] >> 63), (v.w[3] << 1) | (v.w[2] >> 63)};
    s[0] = s[1] = s[2] = s[3] = 0;
    addMultiple(s, FIXED_LN2, 0, v.e - 1);
    lnCore(f, s);
}

// s = ln 2|x| for |x| = c 10^q at least 10^30, which is asinh |x| and acosh |x| but for 1/(4x^2),
// below 2^-199.
static void lnOfTwice(u128 c, int q, uint64_t s[4]) {
    uint64_t hi = (uint64_t)(c >> 64);
    int e = ((hi != 0) ? 64 + bitLen_u64(hi) : bitLen_u64((uint64_t)c)) - 1;
    u128 cf = (e == 0) ? 0 : c << (128 - e); // c = 2^e (1 + v)
    uint64_t v[3] = {0, (uint64_t)cf, (uint64_t)(cf >> 64)};
    s[0] = s[1] = s[2] = s[3] = 0;
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e + 1);
    lnCore(v, s);
}

// s, a logarithm with an absolute error below 2^-189.4 and at least 2^-190, or, when halve, half
// of it, rounded.
static bool roundLog(uint64_t s[4], bool halve, bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    int top = 3;
    while ((top > 0) && (s[top] == 0)) top--;
    int b = 64 * top + bitLen_u64(s[top]); // s is in [2^(b - 193), 2^(b - 192)): R = b - 4
    if (halve) {
        for (int i = 0; i < 3; i++) s[i] = (s[i] >> 1) | (s[i + 1] << 63);
        s[3] >>= 1;
        b--;
    }
    int window = b - 118;
    if (window < 20) return false;
    if (window > 100) window = 100;
    int guess = (int)floor((double)(b - 193) * 0.30102999566398120);
    u128 z;
    bool aboveHalf;
    if (!d128bid_fixed_decimal(s, 4, 192, &guess, window, &z, &aboveHalf)) return false;
    *res = d128bid_fixed_rounded(neg, z, aboveHalf, guess - 33, rnd_mode, pfpsf);
    return true;
}

// The odd series near 0, for |x| below 2^-16: seven terms leave out less than 2^-224 of it.
// sinh x / x = 1 + x^2/3! + x^4/5! + ...
static bf sinhOverX(bf x2) {
    bf one = X(of)(1), s = one;
    for (uint64_t n = 7; n >= 1; n--) s = X(add)(one, X(divw)(X(mul)(x2, s), (2 * n) * (2 * n + 1)));
    return s;
}

// cosh x = 1 + x^2/2! + x^4/4! + ...
static bf coshSeries(bf x2) {
    bf one = X(of)(1), s = one;
    for (uint64_t n = 7; n >= 1; n--) s = X(add)(one, X(divw)(X(mul)(x2, s), (2 * n - 1) * (2 * n)));
    return s;
}

// asinh x / x = 1 - x^2/6 + 3x^4/40 - ..., the ratio of the terms being -x^2 (2n - 1)^2 / (2n (2n + 1))
static bf asinhOverX(bf x2) {
    bf one = X(of)(1), s = one;
    for (uint64_t n = 7; n >= 1; n--) {
        s = X(sub)(one, X(divw)(X(mulw)(X(mul)(x2, s), (2 * n - 1) * (2 * n - 1)), (2 * n) * (2 * n + 1)));
    }
    return s;
}

// atanh x / x = 1 + x^2/3 + x^4/5 + ..., the ratio of the terms being x^2 (2n - 1) / (2n + 1)
static bf atanhOverX(bf x2) {
    bf one = X(of)(1), s = one;
    for (uint64_t n = 7; n >= 1; n--) s = X(add)(one, X(divw)(X(mulw)(X(mul)(x2, s), 2 * n - 1), 2 * n + 1));
    return s;
}

// The series near 0. Each 4-word step is low by less than 2^-255 of its value, and the series
// leave out less than 2^-224: R is above 244, so the window can be 130. It must be that wide for
// a short x, whose first terms can be exact in 34 digits: cosh 4E-16 = 1 + 8E-32 + 6.7E-64.
static bool nearZero(WideHyper fn, bool neg, bf x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bf x2 = X(sqr)(x), v;
    switch (fn) {
    case WIDE_SINH: v = X(mul)(x, sinhOverX(x2)); break;
    case WIDE_COSH: v = coshSeries(x2); break;
    case WIDE_TANH: v = X(div)(X(mul)(x, sinhOverX(x2)), coshSeries(x2)); break;
    case WIDE_ASINH: v = X(mul)(x, asinhOverX(x2)); break;
    default: v = X(mul)(x, atanhOverX(x2)); break; // atanh
    }
    return roundValue(v, 130, neg, rnd_mode, pfpsf, res);
}

// sinh, cosh and tanh
static bool expBased(WideHyper fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    uint64_t o[5];
    toFixed(o, c, q); // |x|, below 10^5 here, and at least 10^-20
    if ((o[4] == 0) && ((o[3] >> 48) == 0)) { // below 2^-16
        return nearZero(fn, neg, decimalValue(c, q), rnd_mode, pfpsf, res);
    }
    if (fn == WIDE_TANH) {
        if (o[4] >= 40) { // 1 - 2e^-2|x| (1 - ...), and 2e^-80 is below half a unit below 1
            *res = d128bid_nudge(neg, 1, 0, false, rnd_mode, pfpsf);
            return true;
        }
        // tanh |x| = 1 - 2 / (e^2|x| + 1). With t its value, the error is below 2^-185.3 (1 - t):
        // R = 184.3 + t.e.
        for (int i = 4; i > 0; i--) o[i] = (o[i] << 1) | (o[i - 1] >> 63);
        o[0] <<= 1;
        F3 y;
        int k;
        if (!expCore(o, false, &y, &k)) return false;
        bf one = X(of)(1), t = X(sub)(one, X(scale)(X(inv)(X(add)(expValue(y, k), one)), 1));
        return roundValue(t, 69 + t.e, neg, rnd_mode, pfpsf, res);
    }
    if (o[4] >= 70) { // e^|x| / 2 = e^(|x| - ln 2): e^-|x| is below 2^-89 of a unit, and expFixed's error 2^-75
        if (o[4] >= 14200) { // e^14200 / 2 is above 10^6166: overflow
            *res = d128bid_wide_result(neg, ten33(), 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
            return true;
        }
        uint64_t b = 0;
        for (int i = 0; i < 4; i++) b = subBorrow64(b, o[i], FIXED_LN2[i], &o[i]);
        o[4] -= b;
        return expFixed(o, false, 0, false, neg, 74, rnd_mode, pfpsf, res);
    }
    // (e^|x| -+ e^-|x|) / 2. The error of each is below 2^-185.4 of it: for the difference d and
    // the sum s, below 2^-185.4 s, so R = 184.4 - (s.e - d.e).
    uint64_t o2[5] = {o[0], o[1], o[2], o[3], o[4]};
    F3 y1, y2;
    int k1, k2;
    if (!expCore(o, false, &y1, &k1) || !expCore(o2, true, &y2, &k2)) return false;
    bf e1 = expValue(y1, k1), e2 = expValue(y2, k2), sum = X(add)(e1, e2);
    if (fn == WIDE_COSH) return roundValue(X(scale)(sum, -1), 69, false, rnd_mode, pfpsf, res);
    bf d = X(sub)(e1, e2);
    return roundValue(X(scale)(d, -1), 69 - (sum.e - d.e), neg, rnd_mode, pfpsf, res);
}

// asinh, acosh and atanh
static bool lnBased(WideHyper fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    int sci = q + bid_digits(c) - 1;
    uint64_t s[4];
    if (sci >= 30) { // asinh or acosh: ln 2|x|
        lnOfTwice(c, q, s);
        return roundLog(s, false, neg, rnd_mode, pfpsf, res);
    }
    bf x = decimalValue(c, q), one = X(of)(1);
    if ((fn != WIDE_ACOSH) && (x.e <= -16)) return nearZero(fn, neg, x, rnd_mode, pfpsf, res); // below 2^-16
    if (fn == WIDE_ASINH) {
        lnOfValue(X(add)(x, X(sqrt)(X(add)(X(sqr)(x), one))), s); // ln(|x| + sqrt(x^2 + 1))
        return roundLog(s, false, neg, rnd_mode, pfpsf, res);
    }
    // |x - 1|, exactly when q is from -34 to 0
    bf less = ((q <= 0) && (q >= -34)) ? decimalValue((c < bid_ten(-q)) ? bid_ten(-q) - c : c - bid_ten(-q), q)
                                       : X(sub)(x, one);
    less.neg = false;
    if ((fn == WIDE_ACOSH) && (less.e <= -16)) { // d = x - 1 below 2^-16: 2 asinh sqrt(d/2), as nearZero
        bf half = X(scale)(less, -1), y = X(sqrt)(half);
        return roundValue(X(scale)(X(mul)(y, asinhOverX(half)), 1), 130, false, rnd_mode, pfpsf, res);
    }
    if (fn == WIDE_ACOSH) { // ln(1 + d + sqrt(d (d + 2))), d = x - 1
        lnOfValue(X(add)(one, X(add)(less, X(sqrt)(X(mul)(less, X(add)(less, X(of)(2)))))), s);
        return roundLog(s, false, false, rnd_mode, pfpsf, res);
    }
    lnOfValue(X(div)(X(add)(one, x), less), s); // atanh: ln((1 + |x|) / (1 - |x|)) / 2
    return roundLog(s, true, neg, rnd_mode, pfpsf, res);
}

bool d128bid_fixed_hyper(WideHyper fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                         BID_UINT128 *res) {
    if ((fn == WIDE_SINH) || (fn == WIDE_COSH) || (fn == WIDE_TANH)) return expBased(fn, neg, c, q, rnd_mode, pfpsf, res);
    return lnBased(fn, neg, c, q, rnd_mode, pfpsf, res);
}
