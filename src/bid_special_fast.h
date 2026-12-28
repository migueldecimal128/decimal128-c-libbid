// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_SPECIAL_FAST_H
#define DECIMAL128_C_LIBBID_SPECIAL_FAST_H

// lgamma, tgamma, erf and erfc with 192 bits. Each is false when undecided.

#include "bid_explog.h"
#include "bid_special_tables.h"
#include "bid_base2_float_kernel.h"

typedef struct { // m 2^e, with the top bit of m set
    FixedThreeWords m;
    int e;
} FF;

PRIM_ALWAYS_INLINE FixedThreeWords f3_half(FixedThreeWords a) {
    return (FixedThreeWords){{(a.w[0] >> 1) | (a.w[1] << 63), (a.w[1] >> 1) | (a.w[2] << 63), a.w[2] >> 1}};
}

PRIM_ALWAYS_INLINE FixedThreeWords f3_small_shl(FixedThreeWords a, int n) { // 1 to 63
    return (FixedThreeWords){{a.w[0] << n, (a.w[1] << n) | (a.w[0] >> (64 - n)), (a.w[2] << n) | (a.w[1] >> (64 - n))}};
}

PRIM_ALWAYS_INLINE FixedThreeWords f3_small_shr(FixedThreeWords a, int n) { // 1 to 63
    return (FixedThreeWords){{(a.w[0] >> n) | (a.w[1] << (64 - n)), (a.w[1] >> n) | (a.w[2] << (64 - n)), a.w[2] >> n}};
}

PRIM_ALWAYS_INLINE FixedThreeWords fixedShiftRight(FixedThreeWords a, int n) { // any n >= 0
    FixedThreeWords r;
    wordsShiftRight(r.w, 3, a.w, 3, (n > 192) ? 192 : n);
    return r;
}

PRIM_ALWAYS_INLINE FF ff_norm(FixedThreeWords m, int e) { // m not 0
    int n = 0;
    while (m.w[2] == 0) {
        m = (FixedThreeWords){{0, m.w[0], m.w[1]}};
        n += 64;
    }
    int z = 64 - bitLen_u64(m.w[2]);
    if (z != 0) {
        m.w[2] = (m.w[2] << z) | (m.w[1] >> (64 - z));
        m.w[1] = (m.w[1] << z) | (m.w[0] >> (64 - z));
        m.w[0] <<= z;
    }
    return (FF){m, e - n - z};
}

PRIM_ALWAYS_INLINE FF ff_mul(FF a, FF b) {
    FixedThreeWords m = fixedMultiply(a.m, b.m);
    int e = a.e + b.e;
    if ((m.w[2] >> 63) == 0) {
        uint64_t none;
        m = fixedAdd(m, m, &none);
        e--;
    }
    return (FF){m, e};
}

PRIM_ALWAYS_INLINE FF ff_inv(FF a) { // 1 / m is 2 r, r in (1/2, 1], from 50 bits by two Newton steps
    double d = 0.5 / ((double)a.m.w[2] * 0x1p-64);
    FixedThreeWords r = {{0, 0, (d >= 0.99999999999999) ? ~UINT64_C(0) : (uint64_t)(d * 0x1p64)}}, half = {{0, 0, UINT64_C(1) << 63}};
    uint64_t none;
    for (int i = 0; i < 2; i++) {
        FixedThreeWords u = fixedMultiply(a.m, r);
        bool low = u.w[2] < half.w[2];
        FixedThreeWords t = fixedMultiply(low ? fixedSubtract(half, u) : fixedSubtract(u, half), r);
        t = fixedAdd(t, t, &none);
        if (low) {
            FixedThreeWords n = fixedAdd(r, t, &none);
            r = (none != 0) ? (FixedThreeWords){{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}} : n;
        } else {
            r = fixedSubtract(r, t);
        }
    }
    return (FF){r, 1 - a.e};
}

// The high words of n, with 192 - sh fraction bits below 2^(64 n - sh), as FF
PRIM_ALWAYS_INLINE FF ff_words(const uint64_t *w, int n, int sh) { // value w / 2^sh
    int top = n - 1;
    while ((top > 2) && (w[top] == 0)) top--;
    int bl = 64 * top + bitLen_u64(w[top]), cut = bl - 192;
    if (cut <= 0) return ff_norm(fixedLoad(w), 192 - sh);
    uint64_t r[3];
    wordsShiftRight(r, 3, w, n, cut);
    return (FF){fixedLoad(r), bl - sh};
}

PRIM_ALWAYS_INLINE FF ff_decimal(u128 c, int q) { // -80 <= q <= 40
    uint64_t p[7];
    if (q < 0) {
        int sh = wordsDecimal(p, c, q);
        return ff_words(p, 7, sh);
    }
    uint64_t cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)}, t[4];
    pow10_4(q, &t[0], &t[1], &t[2], &t[3]);
    wordsMultiply(p, t, 4, cw, 2);
    return ff_words(p, 6, 0);
}

PRIM_ALWAYS_INLINE FixedThreeWords ff_fraction(FF a) { return fixedShiftRight(a.m, -a.e); } // e <= 0

// v 10^k, of relative error below 2^-safe
static bool fastRound(FF v, int k, bool neg, int safe, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    if ((v.e > 120) || (v.e < -130) || (safe < 120)) return false;
    int d = (int)(((double)v.e - 0.5) * 0.30102999566398120 + 64) - 64;
    uint64_t t[6] = {0}, m[6] = {v.m.w[0], v.m.w[1], v.m.w[2], 0, 0, 0};
    const uint64_t *p = m;
    int n = 3, sh = 192 - v.e;
    if (v.e > 0) { // m 2^e / 2^192
        int ws = v.e >> 6, bs = v.e & 63;
        for (int i = 0; i < 4; i++) {
            uint64_t hi = (i < 3) ? m[i] : 0, lo = (i > 0) ? m[i - 1] : 0;
            t[i + ws] = (bs == 0) ? hi : ((hi << bs) | (lo >> (64 - bs)));
        }
        p = t;
        n = 6;
        sh = 192;
    }
    u128 z;
    bool half;
    if (!d128bid_fixed_decimal(p, n, sh, &d, safe - 114, &z, &half)) return false;
    int e = d - 33 + k;
    if ((e < -6176) || (e > 6110)) {
        *res = d128bid_wide_result(neg, z, e, half ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rnd_mode, pfpsf);
    } else {
        *res = fixed_result(z, half, neg, e, rnd_mode, pfpsf);
    }
    return true;
}

// s = ln of v > 0: 192 fraction bits and a signed integer word. 8 last bits of error.
PRIM_ALWAYS_INLINE void lnFF(uint64_t s[4], FF v) {
    FixedThreeWords m = v.m;
    uint64_t none;
    m = fixedAdd(m, m, &none);
    s[0] = s[1] = s[2] = s[3] = 0;
    addMultiple(s, FIXED_LN2, 0, v.e - 1);
    lnCore(m.w, s);
}

// s = ln(c 10^q). 6 last bits of error.
PRIM_ALWAYS_INLINE void lnDecimal(uint64_t s[4], u128 c, int q) {
    uint64_t hi = (uint64_t)(c >> 64);
    int e = ((hi != 0) ? 64 + bitLen_u64(hi) : bitLen_u64((uint64_t)c)) - 1;
    u128 cf = (e == 0) ? 0 : c << (128 - e);
    uint64_t v[3] = {0, (uint64_t)cf, (uint64_t)(cf >> 64)};
    s[0] = s[1] = s[2] = s[3] = 0;
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e);
    lnCore(v, s);
}

PRIM_ALWAYS_INLINE bool makePositive(uint64_t s[4]) { // whether it was negative
    bool neg = (int64_t)s[3] < 0;
    if (neg) wordsNegate(s, 4);
    return neg;
}

// a, signed with 191 fraction bits, times u, unsigned with 192
PRIM_ALWAYS_INLINE FixedThreeWords f3_muls(FixedThreeWords a, FixedThreeWords u) {
    uint64_t mask = (uint64_t)((int64_t)a.w[2] >> 63);
    FixedThreeWords p = fixedMultiply(a, u);
    return fixedSubtract(p, (FixedThreeWords){{u.w[0] & mask, u.w[1] & mask, u.w[2] & mask}});
}

// (1/Gamma(1+z) - 1) / z / 2, for z = +- a, a <= 1/2. It is between 0.1 and 0.5.
PRIM_ALWAYS_INLINE FixedThreeWords invGammaHalf(FixedThreeWords a, bool zneg) {
    const int n = (int)(sizeof INV_GAMMA_EVEN / sizeof INV_GAMMA_EVEN[0]);
    uint64_t none;
    FixedThreeWords u = fixedMultiply(a, a), e = fixedLoad(INV_GAMMA_EVEN[n - 1]), o = fixedLoad(INV_GAMMA_ODD[n - 1]);
    for (int i = n - 2; i >= 0; i--) {
        e = fixedAdd(fixedLoad(INV_GAMMA_EVEN[i]), f3_muls(e, u), &none);
        o = fixedAdd(fixedLoad(INV_GAMMA_ODD[i]), f3_muls(o, u), &none);
    }
    FixedThreeWords t = f3_muls(o, a);
    return zneg ? fixedSubtract(e, t) : fixedAdd(e, t, &none);
}

// j + z as FF, for j >= 1 and z = +- a
PRIM_ALWAYS_INLINE FF ff_plus(unsigned j, FixedThreeWords a, bool zneg) {
    if (zneg) {
        j--;
        wordsNegate(a.w, 3);
        if ((a.w[0] | a.w[1] | a.w[2]) == 0) j++;
    }
    if (j == 0) return ff_norm(a, 0);
    int b = bitLen_u64(j);
    FixedThreeWords m = fixedShiftRight(a, b);
    m.w[2] |= (uint64_t)j << (64 - b);
    return (FF){m, b};
}

// 1 - u/2 + u^2/3 - u^3/4, over 2, for u = +- a below 2^-40
PRIM_ALWAYS_INLINE FixedThreeWords ln1pHalf(FixedThreeWords a, bool neg) {
    uint64_t none;
    FixedThreeWords quarter = fixedLoad(FIXED_INV[4]), third = fixedLoad(FIXED_INV[3]), half = fixedLoad(FIXED_INV[2]);
    FixedThreeWords t = fixedMultiply(quarter, a);
    t = neg ? fixedAdd(third, t, &none) : fixedSubtract(third, t);
    t = fixedMultiply(t, a);
    t = neg ? fixedAdd(half, t, &none) : fixedSubtract(half, t);
    t = f3_half(fixedMultiply(t, a));
    return neg ? fixedAdd(half, t, &none) : fixedSubtract(half, t);
}

// s = ln Gamma(x), for x = c 10^q from 24 to 10^17. 192 fraction bits; s[3] is the integer.
// The error is below 2^-188 x.
PRIM_ALWAYS_INLINE void stirlingFixed(uint64_t s[4], u128 c, int q, FF *xOut) {
    const int n = (int)(sizeof STIRLING / sizeof STIRLING[0]);
    uint64_t o[5], l[4], none;
    toFixed(o, c, q);
    FF x = ff_words(o, 5, 256);
    *xOut = x;
    // w = (24/x)^2
    FF ix = ff_inv(x), r = ff_mul(ix, ff_norm((FixedThreeWords){{0, 0, 24}}, 64));
    FixedThreeWords w = ff_fraction(r.e > 0 ? (FF){{{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}}, 0} : r); // x = 24
    w = fixedMultiply(w, w);
    FixedThreeWords p = fixedLoad(STIRLING[n - 1]);
    for (int i = n - 2; i >= 0; i--) p = fixedSubtract(fixedLoad(STIRLING[i]), fixedMultiply(p, w));
    p = fixedMultiply(p, ff_fraction(ix));
    lnDecimal(l, c, q);
    // (x - 1/2) ln x - x + ln(2 pi)/2 + p
    uint64_t h[4] = {o[1], o[2], o[3], o[4]}, t[8], b;
    b = subBorrow64(0, h[2], UINT64_C(1) << 63, &h[2]);
    h[3] -= b;
    wordsMultiply(t, h, 4, l, 4);
    b = 0;
    for (int i = 0; i < 4; i++) b = subBorrow64(b, t[i + 3], o[i + 1], &s[i]);
    p = fixedAdd(p, fixedLoad(HALF_LN_2PI), &none);
    s[3] += none;
    addFraction(s, p.w);
}

// f sin(pi f) / (pi f), for f <= 1/2
PRIM_ALWAYS_INLINE FF sineFF(FF f) {
    const int n = (int)(sizeof SINE / sizeof SINE[0]);
    FixedThreeWords a = fixedShiftRight(f.m, -f.e), one = {{0, 0, UINT64_C(1) << 63}};
    uint64_t none;
    FixedThreeWords u = fixedMultiply(a, a);
    u = f3_small_shl(u, 1);
    u = ((u.w[2] >> 63) != 0) ? (FixedThreeWords){{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}} : fixedAdd(u, u, &none); // 4 f^2
    FixedThreeWords p = fixedLoad(SINE[n - 1]);
    for (int i = n - 2; i >= 0; i--) p = fixedSubtract(fixedLoad(SINE[i]), fixedMultiply(p, u));
    p = f3_half(fixedMultiply(p, u)); // (1 - it) / 2
    FF t = ff_norm(fixedSubtract(one, p), 1);
    return ff_mul(t, f);
}

// x = +- c 10^q, not whole or zero (or whole and positive); fracC 10^q is the distance to the
// nearest whole number, which is below |x| if not up.
static bool fastGamma(bool log, bool xneg, u128 c, int q, int sci, u128 fracC, u128 whole, bool up, bool odd,
                      _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    if (q < -79) {
        // ln|Gamma(x)| = -ln|x| - 0.577 x, and the last is below 2^-150 of the first
        if (!log || (sci > -46)) return false;
        uint64_t s[4];
        lnDecimal(s, c, q);
        bool neg = makePositive(s);
        return fastRound(ff_words(s, 4, 192), 0, !neg, 145, rnd_mode, pfpsf, res);
    }
    if ((sci < 1) || ((sci == 1) && (whole <= 24))) {
        if (sci < -30 && !log) return false;
        unsigned n = (unsigned)whole; // the nearest, to |x|
        bool zneg = up != xneg;       // z = x -+ n
        FF zf = (fracC != 0) ? ff_decimal(fracC, q) : (FF){{{0, 0, 0}}, -200};
        FixedThreeWords a = fixedShiftRight(zf.m, -zf.e);
        FixedThreeWords r = invGammaHalf(a, zneg);
        if (log && !xneg && ((n == 1) || (n == 2)) && (zf.e < -42)) {
            // z R A(zR), and for 2 z (A(z) - R A(zR)), A(u) being ln(1+u) / u
            uint64_t none;
            FixedThreeWords zr = fixedMultiply(a, r), t;
            zr = fixedAdd(zr, zr, &none);
            t = fixedMultiply(r, ln1pHalf(zr, zneg)); // over 4
            bool neg = !zneg;
            if (n == 2) {
                t = fixedSubtract(f3_half(ln1pHalf(a, zneg)), t);
                neg = zneg;
            }
            return fastRound(ff_mul(ff_norm(t, 2), zf), 0, neg, 150, rnd_mode, pfpsf, res);
        }
        FixedThreeWords t = fixedMultiply(a, r); // |z R| / 2
        FixedThreeWords half = {{0, 0, UINT64_C(1) << 63}};
        uint64_t none;
        FF d = ff_norm(zneg ? fixedSubtract(half, t) : fixedAdd(half, t, &none), 1); // 1/Gamma(1+z)
        FF p = {{{0, 0, UINT64_C(1) << 63}}, 1};
        bool top = !xneg && (n >= 1);
        if (top) { // (1+z) ... (n-1+z) / d
            for (unsigned j = 1; j < n; j++) p = ff_mul(p, ff_plus(j, a, zneg));
        } else { // 1 / (d z (z-1) ... (z-n))
            for (unsigned j = 1; j <= n; j++) p = ff_mul(p, ff_plus(j, a, !zneg));
            d = ff_mul(d, ff_mul(p, zf));
        }
        FF v = ff_inv(d);
        if (top) v = ff_mul(v, p);
        if (!log) return fastRound(v, 0, xneg && !odd, 165, rnd_mode, pfpsf, res);
        uint64_t s[4];
        lnFF(s, v);
        bool neg = makePositive(s);
        if ((s[2] | s[3]) == 0) return false;
        FF l = ff_words(s, 4, 192);
        return fastRound(l, 0, neg, 172 + ((l.e < 0) ? l.e : 0), rnd_mode, pfpsf, res);
    }
    uint64_t s[4];
    if (sci > 16) { // x (ln x - 1 - (ln x - ln 2 pi) / 2x): only for lgamma, x > 0
        if (!log || xneg) return false;
        uint64_t l[4], h[4], b;
        lnDecimal(l, c, q);
        for (int i = 0; i < 4; i++) h[i] = l[i];
        h[3] -= 1;
        if (sci <= 50) {
            if (q > 40) return false;
            uint64_t w[4], g[4] = {HALF_LN_2PI[0], HALF_LN_2PI[1], HALF_LN_2PI[2], 0};
            wordsShiftRight(w, 4, l, 4, 1);
            b = 0;
            for (int i = 0; i < 4; i++) b = subBorrow64(b, w[i], g[i], &w[i]);
            FF k = ff_mul(ff_words(w, 4, 192), ff_inv(ff_decimal(c, q)));
            FixedThreeWords kf = fixedShiftRight(k.m, -k.e);
            uint64_t k4[4] = {kf.w[0], kf.w[1], kf.w[2], 0};
            b = 0;
            for (int i = 0; i < 4; i++) b = subBorrow64(b, h[i], k4[i], &h[i]);
        }
        FF m = ff_mul(ff_words(h, 4, 192), ff_decimal(c, -20));
        return fastRound(m, q + 20, false, 160, rnd_mode, pfpsf, res);
    }
    FF x;
    stirlingFixed(s, c, q, &x);
    if (!log) {
        uint64_t o[5] = {0, s[0], s[1], s[2], s[3]};
        FixedThreeWords y;
        int k;
        if ((s[3] > 14200) || !expCore(o, xneg, &y, &k)) return false;
        FF v = ff_norm(y, 4);
        if (xneg) v = ff_mul(v, ff_inv(ff_mul(x, sineFF(ff_decimal(fracC, q)))));
        return fastRound(v, k, xneg && !odd, 160, rnd_mode, pfpsf, res);
    }
    bool neg = false;
    if (xneg) { // -ln Gamma(|x|) - ln(|x| sine)
        uint64_t t[4], b = 0;
        lnFF(t, ff_mul(x, sineFF(ff_decimal(fracC, q))));
        for (int i = 0; i < 4; i++) b = addCarry64(b, s[i], t[i], &s[i]);
        neg = !makePositive(s);
        if ((s[2] | s[3]) == 0) return false;
    }
    FF l = ff_words(s, 4, 192);
    int safe = 184 - x.e + l.e;
    return fastRound(l, 0, neg, (safe > 160) ? 160 : safe, rnd_mode, pfpsf, res);
}

// m 10^k 2^e as a fraction below 1, for -47 <= k <= 0
PRIM_ALWAYS_INLINE FixedThreeWords decimalFraction(FF v, int k) {
    if (k != 0) v = ff_mul(v, ff_decimal(1, k));
    return (v.e > 0) ? (FixedThreeWords){{0, 0, 0}} : ff_fraction(v);
}

// x = +- c 10^q; below 120, and for erf below 9
static bool fastErf(bool complement, bool xneg, u128 c, int q, int sci, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                    BID_UINT128 *res) {
    uint64_t none;
    if (sci < 0) {
        // x 2/sqrt(pi) (1 - x^2/3 + ...), over 2
        FF xf = {{{0, 0, 0}}, 0};
        FixedThreeWords a = {{0, 0, 0}};
        if (sci > -40) {
            if (q < -79) return false;
            xf = ff_decimal(c, q);
            a = fixedShiftRight(xf.m, -xf.e);
        }
        FixedThreeWords u = fixedMultiply(a, a), p;
        const int n = (int)(sizeof ERF / sizeof ERF[0]);
        int top = (sci < -8) ? 10 : n - 1;
        // 128 bits are enough from term 20 up, which is below 1/20! = 2^-61
        u128 ut = wordsToUnsigned128(u.w[2], u.w[1]), h = fixedTop(ERF[top]);
        int i = top - 1;
        for (; i >= 20; i--) h = fixedTop(ERF[i]) - multiplyHigh128(h, ut);
        p = (top > 20) ? fixedOf(h) : fixedLoad(ERF[top]);
        for (; i >= 0; i--) p = fixedSubtract(fixedLoad(ERF[i]), fixedMultiply(p, u));
        FF g = ff_norm(p, 1);
        if (!complement) {
            return (sci > -30) ? fastRound(ff_mul(g, xf), 0, xneg, 165, rnd_mode, pfpsf, res)
                               : fastRound(ff_mul(g, ff_decimal(c, -20)), q + 20, xneg, 165, rnd_mode, pfpsf, res);
        }
        if (sci <= -40) return false;
        FixedThreeWords e = f3_half(fixedMultiply(p, a)), half = {{0, 0, UINT64_C(1) << 63}}; // erf / 4
        e = fixedAdd(e, e, &none);                                            // erf / 2
        return fastRound(ff_norm(xneg ? fixedAdd(half, e, &none) : fixedSubtract(half, e), 1), 0, false, 165, rnd_mode, pfpsf, res);
    }
    // erfc(x) = (2h/pi) x e^-x^2 sum a_k / (x^2 + h^2 k^2) - 2 / (e^(2 pi x / h) - 1), h = 0.3,
    // to a relative 2^-155. The sum is p/q, with q kept as 2^-sc per factor, and p as 2^-g too
    // so that p stays below q.
    uint64_t o[5], sq[10], o2[5], t[10];
    toFixed(o, c, q);
    wordsMultiply(sq, o, 5, o, 5);
    for (int i = 0; i < 5; i++) o2[i] = sq[i + 4];
    FixedThreeWords y;
    int k;
    if ((o2[4] > 14200)) return false;
    FF x = ff_words(o, 5, 256), x2 = ff_words(o2, 5, 256);
    if (!expCore(o2, true, &y, &k)) return false;
    // d = (x^2 + 0.09 k^2) 2^-sc
    int sc = (x2.e < 8) ? 8 : x2.e + 1;
    FixedThreeWords xd = fixedShiftRight(x2.m, sc - x2.e), qn = xd;
    int g2 = (sc == 8) ? 10 : 5;
    FixedThreeWords pn = fixedShiftRight(fixedLoad(ERFC_A[0]), g2);
    uint64_t nine[3] = {UINT64_C(0x0a3d70a3d70a3d71), UINT64_C(0x70a3d70a3d70a3d7), UINT64_C(0x170a3d70a3d70a3d)}; // 0.09
    FixedThreeWords h2 = fixedShiftRight(fixedLoad(nine), sc), b = {{0, 0, 0}}, step = h2, two = fixedAdd(h2, h2, &none);
    const int n = (int)(sizeof ERFC_A / sizeof ERFC_A[0]);
    for (int i = 1; i < n; i++) {
        b = fixedAdd(b, step, &none);
        step = fixedAdd(step, two, &none);
        FixedThreeWords d = fixedAdd(xd, b, &none);
        pn = fixedAdd(fixedMultiply(pn, d), f3_small_shr(fixedMultiply(fixedLoad(ERFC_A[i]), qn), g2), &none);
        qn = fixedMultiply(qn, d);
        int z = 64 - bitLen_u64(qn.w[2]);
        if (z > 1) { // at most 9
            qn = f3_small_shl(qn, z - 1);
            pn = f3_small_shl(pn, z - 1);
        }
    }
    FF v = ff_mul(ff_norm(pn, g2 - sc), ff_inv(ff_norm(qn, 0)));
    v = ff_mul(v, ff_mul(x, ff_norm(y, 4)));
    v = ff_mul(v, ff_norm(fixedLoad(ERFC_2H_PI), 0));
    // Below 2^-150 of v from 8.1, and below 2^-150 from 5
    if (o[4] < ((complement && !xneg) ? 9u : 5u)) {
        uint64_t w[5];
        wordsMultiply(t, o, 5, ERFC_2PI_H, 5);
        for (int i = 0; i < 5; i++) w[i] = t[i + 4];
        FixedThreeWords yw;
        int kw;
        if (!expCore(w, true, &yw, &kw)) return false;
        if (k - kw < 46) {
            FF g = ff_norm(yw, 4);
            FixedThreeWords e = decimalFraction(g, kw), one = {{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}};
            g = ff_mul(g, ff_inv(ff_norm(fixedSubtract(one, e), 0))); // w / (1 - w)
            g.e++;
            if (kw != k) g = ff_mul(g, ff_decimal(1, kw - k));
            v = ff_norm(fixedSubtract(v.m, fixedShiftRight(g.m, v.e - g.e)), v.e);
        }
    }
    if (complement && !xneg) return fastRound(v, k, false, 146, rnd_mode, pfpsf, res);
    // 1 - that, or 2 - that
    if (k < -60) return false;
    FixedThreeWords e = f3_half(decimalFraction(v, k)), half = {{0, 0, UINT64_C(1) << 63}};
    if (complement) {
        FixedThreeWords m = fixedSubtract((FixedThreeWords){{0, 0, 0}}, e); // (2 - v) / 2
        return fastRound(ff_norm(m, 1), 0, false, 146, rnd_mode, pfpsf, res);
    }
    return fastRound(ff_norm(fixedSubtract(half, e), 1), 0, xneg, 146, rnd_mode, pfpsf, res);
}

#endif
