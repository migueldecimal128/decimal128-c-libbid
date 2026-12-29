// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_SPECIAL_FAST_H
#define DECIMAL128_C_LIBBID_SPECIAL_FAST_H

// lgamma, tgamma, erf and erfc with 192 bits. Each is false when undecided.

#include "bid_explog.h"
#include "bid_special_tables.h"
#include "bid_base2_float_kernel.h"

typedef struct { // m 2^e, with the top bit of m set
    Fixed192 m;
    int e;
} FF;

PRIM_ALWAYS_INLINE Fixed192 f3_half(Fixed192 a) {
    return (Fixed192){{(a.w[0] >> 1) | (a.w[1] << 63), (a.w[1] >> 1) | (a.w[2] << 63), a.w[2] >> 1}};
}

PRIM_ALWAYS_INLINE Fixed192 f3_small_shl(Fixed192 a, int n) { // 1 to 63
    return (Fixed192){{a.w[0] << n, (a.w[1] << n) | (a.w[0] >> (64 - n)), (a.w[2] << n) | (a.w[1] >> (64 - n))}};
}

PRIM_ALWAYS_INLINE Fixed192 f3_small_shr(Fixed192 a, int n) { // 1 to 63
    return (Fixed192){{(a.w[0] >> n) | (a.w[1] << (64 - n)), (a.w[1] >> n) | (a.w[2] << (64 - n)), a.w[2] >> n}};
}

PRIM_ALWAYS_INLINE Fixed192 shr_fixed192(Fixed192 a, int n) { // any n >= 0
    Fixed192 r;
    shr_u64Array(r.w, 3, a.w, 3, (n > 192) ? 192 : n);
    return r;
}

PRIM_ALWAYS_INLINE FF ff_norm(Fixed192 m, int e) { // m not 0
    int n = 0;
    while (m.w[2] == 0) {
        m = (Fixed192){{0, m.w[0], m.w[1]}};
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
    Fixed192 m = mul_fixed192(a.m, b.m);
    int e = a.e + b.e;
    if ((m.w[2] >> 63) == 0) {
        uint64_t none;
        m = add_fixed192(&none, m, m);
        e--;
    }
    return (FF){m, e};
}

PRIM_ALWAYS_INLINE FF ff_inv(FF a) { // 1 / m is 2 r, r in (1/2, 1], from 50 bits by two Newton steps
    double d = 0.5 / ((double)a.m.w[2] * 0x1p-64);
    Fixed192 r = {{0, 0, (d >= 0.99999999999999) ? ~UINT64_C(0) : (uint64_t)(d * 0x1p64)}}, half = {{0, 0, UINT64_C(1) << 63}};
    uint64_t none;
    for (int i = 0; i < 2; i++) {
        Fixed192 u = mul_fixed192(a.m, r);
        bool low = u.w[2] < half.w[2];
        Fixed192 t = mul_fixed192(low ? sub_fixed192(half, u) : sub_fixed192(u, half), r);
        t = add_fixed192(&none, t, t);
        if (low) {
            Fixed192 n = add_fixed192(&none, r, t);
            r = (none != 0) ? (Fixed192){{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}} : n;
        } else {
            r = sub_fixed192(r, t);
        }
    }
    return (FF){r, 1 - a.e};
}

// The high words of n, with 192 - sh fraction bits below 2^(64 n - sh), as FF
PRIM_ALWAYS_INLINE FF ff_words(const uint64_t *w, int n, int sh) { // value w / 2^sh
    int top = n - 1;
    while ((top > 2) && (w[top] == 0)) top--;
    int bl = 64 * top + bitLen_u64(w[top]), cut = bl - 192;
    if (cut <= 0) return ff_norm(load_fixed192(w), 192 - sh);
    uint64_t r[3];
    shr_u64Array(r, 3, w, n, cut);
    return (FF){load_fixed192(r), bl - sh};
}

PRIM_ALWAYS_INLINE FF ff_decimal(u128 c, int q) { // -80 <= q <= 40
    uint64_t p[7];
    if (q < 0) {
        int sh = ofDecimal_u64Array(p, c, q);
        return ff_words(p, 7, sh);
    }
    uint64_t cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)}, t[4];
    pow10_4(&t[0], &t[1], &t[2], &t[3], q);
    mul_u64Array(p, t, 4, cw, 2);
    return ff_words(p, 6, 0);
}

PRIM_ALWAYS_INLINE Fixed192 ff_fraction(FF a) { return shr_fixed192(a.m, -a.e); } // e <= 0

// v 10^k, of relative error below 2^-safe
static bool fastRound(BID_UINT128 *res, FF v, int k, bool neg, int safe, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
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
    if (!d128bid_fixed_decimal(&z, &half, p, n, sh, &d, safe - 114)) return false;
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
    Fixed192 m = v.m;
    uint64_t none;
    m = add_fixed192(&none, m, m);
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
    if (neg) neg_u64Array(s, 4);
    return neg;
}

// a, signed with 191 fraction bits, times u, unsigned with 192
PRIM_ALWAYS_INLINE Fixed192 f3_muls(Fixed192 a, Fixed192 u) {
    uint64_t mask = (uint64_t)((int64_t)a.w[2] >> 63);
    Fixed192 p = mul_fixed192(a, u);
    return sub_fixed192(p, (Fixed192){{u.w[0] & mask, u.w[1] & mask, u.w[2] & mask}});
}

// (1/Gamma(1+z) - 1) / z / 2, for z = +- a, a <= 1/2. It is between 0.1 and 0.5.
PRIM_ALWAYS_INLINE Fixed192 invGammaHalf(Fixed192 a, bool zneg) {
    const int n = (int)(sizeof INV_GAMMA_EVEN / sizeof INV_GAMMA_EVEN[0]);
    uint64_t none;
    Fixed192 u = mul_fixed192(a, a), e = load_fixed192(INV_GAMMA_EVEN[n - 1]), o = load_fixed192(INV_GAMMA_ODD[n - 1]);
    for (int i = n - 2; i >= 0; i--) {
        e = add_fixed192(&none, load_fixed192(INV_GAMMA_EVEN[i]), f3_muls(e, u));
        o = add_fixed192(&none, load_fixed192(INV_GAMMA_ODD[i]), f3_muls(o, u));
    }
    Fixed192 t = f3_muls(o, a);
    return zneg ? sub_fixed192(e, t) : add_fixed192(&none, e, t);
}

// j + z as FF, for j >= 1 and z = +- a
PRIM_ALWAYS_INLINE FF ff_plus(unsigned j, Fixed192 a, bool zneg) {
    if (zneg) {
        j--;
        neg_u64Array(a.w, 3);
        if ((a.w[0] | a.w[1] | a.w[2]) == 0) j++;
    }
    if (j == 0) return ff_norm(a, 0);
    int b = bitLen_u64(j);
    Fixed192 m = shr_fixed192(a, b);
    m.w[2] |= (uint64_t)j << (64 - b);
    return (FF){m, b};
}

// 1 - u/2 + u^2/3 - u^3/4, over 2, for u = +- a below 2^-40
PRIM_ALWAYS_INLINE Fixed192 ln1pHalf(Fixed192 a, bool neg) {
    uint64_t none;
    Fixed192 quarter = load_fixed192(FIXED_INV[4]), third = load_fixed192(FIXED_INV[3]), half = load_fixed192(FIXED_INV[2]);
    Fixed192 t = mul_fixed192(quarter, a);
    t = neg ? add_fixed192(&none, third, t) : sub_fixed192(third, t);
    t = mul_fixed192(t, a);
    t = neg ? add_fixed192(&none, half, t) : sub_fixed192(half, t);
    t = f3_half(mul_fixed192(t, a));
    return neg ? add_fixed192(&none, half, t) : sub_fixed192(half, t);
}

// s = ln Gamma(x), for x = c 10^q from 24 to 10^17. 192 fraction bits; s[3] is the integer.
// The error is below 2^-188 x.
PRIM_ALWAYS_INLINE void stirlingFixed(uint64_t s[4], FF *xOut, u128 c, int q) {
    const int n = (int)(sizeof STIRLING / sizeof STIRLING[0]);
    uint64_t o[5], l[4], none;
    ofDecimal_fixed64_256(o, c, q);
    FF x = ff_words(o, 5, 256);
    *xOut = x;
    // w = (24/x)^2
    FF ix = ff_inv(x), r = ff_mul(ix, ff_norm((Fixed192){{0, 0, 24}}, 64));
    Fixed192 w = ff_fraction(r.e > 0 ? (FF){{{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}}, 0} : r); // x = 24
    w = mul_fixed192(w, w);
    Fixed192 p = load_fixed192(STIRLING[n - 1]);
    for (int i = n - 2; i >= 0; i--) p = sub_fixed192(load_fixed192(STIRLING[i]), mul_fixed192(p, w));
    p = mul_fixed192(p, ff_fraction(ix));
    lnDecimal(l, c, q);
    // (x - 1/2) ln x - x + ln(2 pi)/2 + p
    uint64_t h[4] = {o[1], o[2], o[3], o[4]}, t[8], b;
    b = subBorrow64(&h[2], 0, h[2], UINT64_C(1) << 63);
    h[3] -= b;
    mul_u64Array(t, h, 4, l, 4);
    b = 0;
    for (int i = 0; i < 4; i++) b = subBorrow64(&s[i], b, t[i + 3], o[i + 1]);
    p = add_fixed192(&none, p, load_fixed192(HALF_LN_2PI));
    s[3] += none;
    addFraction(s, p.w);
}

// f sin(pi f) / (pi f), for f <= 1/2
PRIM_ALWAYS_INLINE FF sineFF(FF f) {
    const int n = (int)(sizeof SINE / sizeof SINE[0]);
    Fixed192 a = shr_fixed192(f.m, -f.e), one = {{0, 0, UINT64_C(1) << 63}};
    uint64_t none;
    Fixed192 u = mul_fixed192(a, a);
    u = f3_small_shl(u, 1);
    u = ((u.w[2] >> 63) != 0) ? (Fixed192){{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}} : add_fixed192(&none, u, u); // 4 f^2
    Fixed192 p = load_fixed192(SINE[n - 1]);
    for (int i = n - 2; i >= 0; i--) p = sub_fixed192(load_fixed192(SINE[i]), mul_fixed192(p, u));
    p = f3_half(mul_fixed192(p, u)); // (1 - it) / 2
    FF t = ff_norm(sub_fixed192(one, p), 1);
    return ff_mul(t, f);
}

// x = +- c 10^q, not whole or zero (or whole and positive); fracC 10^q is the distance to the
// nearest whole number, which is below |x| if not up.
static bool fastGamma(BID_UINT128 *res, bool log, bool xneg, u128 c, int q, int sci, u128 fracC, u128 whole, bool up,
                      bool odd, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (q < -79) {
        // ln|Gamma(x)| = -ln|x| - 0.577 x, and the last is below 2^-150 of the first
        if (!log || (sci > -46)) return false;
        uint64_t s[4];
        lnDecimal(s, c, q);
        bool neg = makePositive(s);
        return fastRound(res, ff_words(s, 4, 192), 0, !neg, 145, rnd_mode, pfpsf);
    }
    if ((sci < 1) || ((sci == 1) && (whole <= 24))) {
        if (sci < -30 && !log) return false;
        unsigned n = (unsigned)whole; // the nearest, to |x|
        bool zneg = up != xneg;       // z = x -+ n
        FF zf = (fracC != 0) ? ff_decimal(fracC, q) : (FF){{{0, 0, 0}}, -200};
        Fixed192 a = shr_fixed192(zf.m, -zf.e);
        Fixed192 r = invGammaHalf(a, zneg);
        if (log && !xneg && ((n == 1) || (n == 2)) && (zf.e < -42)) {
            // z R A(zR), and for 2 z (A(z) - R A(zR)), A(u) being ln(1+u) / u
            uint64_t none;
            Fixed192 zr = mul_fixed192(a, r), t;
            zr = add_fixed192(&none, zr, zr);
            t = mul_fixed192(r, ln1pHalf(zr, zneg)); // over 4
            bool neg = !zneg;
            if (n == 2) {
                t = sub_fixed192(f3_half(ln1pHalf(a, zneg)), t);
                neg = zneg;
            }
            return fastRound(res, ff_mul(ff_norm(t, 2), zf), 0, neg, 150, rnd_mode, pfpsf);
        }
        Fixed192 t = mul_fixed192(a, r); // |z R| / 2
        Fixed192 half = {{0, 0, UINT64_C(1) << 63}};
        uint64_t none;
        FF d = ff_norm(zneg ? sub_fixed192(half, t) : add_fixed192(&none, half, t), 1); // 1/Gamma(1+z)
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
        if (!log) return fastRound(res, v, 0, xneg && !odd, 165, rnd_mode, pfpsf);
        uint64_t s[4];
        lnFF(s, v);
        bool neg = makePositive(s);
        if ((s[2] | s[3]) == 0) return false;
        FF l = ff_words(s, 4, 192);
        return fastRound(res, l, 0, neg, 172 + ((l.e < 0) ? l.e : 0), rnd_mode, pfpsf);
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
            shr_u64Array(w, 4, l, 4, 1);
            b = 0;
            for (int i = 0; i < 4; i++) b = subBorrow64(&w[i], b, w[i], g[i]);
            FF k = ff_mul(ff_words(w, 4, 192), ff_inv(ff_decimal(c, q)));
            Fixed192 kf = shr_fixed192(k.m, -k.e);
            uint64_t k4[4] = {kf.w[0], kf.w[1], kf.w[2], 0};
            b = 0;
            for (int i = 0; i < 4; i++) b = subBorrow64(&h[i], b, h[i], k4[i]);
        }
        FF m = ff_mul(ff_words(h, 4, 192), ff_decimal(c, -20));
        return fastRound(res, m, q + 20, false, 160, rnd_mode, pfpsf);
    }
    FF x;
    stirlingFixed(s, &x, c, q);
    if (!log) {
        uint64_t o[5] = {0, s[0], s[1], s[2], s[3]};
        Fixed192 y;
        int k;
        if ((s[3] > 14200) || !expCore(&y, &k, o, xneg)) return false;
        FF v = ff_norm(y, 4);
        if (xneg) v = ff_mul(v, ff_inv(ff_mul(x, sineFF(ff_decimal(fracC, q)))));
        return fastRound(res, v, k, xneg && !odd, 160, rnd_mode, pfpsf);
    }
    bool neg = false;
    if (xneg) { // -ln Gamma(|x|) - ln(|x| sine)
        uint64_t t[4], b = 0;
        lnFF(t, ff_mul(x, sineFF(ff_decimal(fracC, q))));
        for (int i = 0; i < 4; i++) b = addCarry64(&s[i], b, s[i], t[i]);
        neg = !makePositive(s);
        if ((s[2] | s[3]) == 0) return false;
    }
    FF l = ff_words(s, 4, 192);
    int safe = 184 - x.e + l.e;
    return fastRound(res, l, 0, neg, (safe > 160) ? 160 : safe, rnd_mode, pfpsf);
}

// m 10^k 2^e as a fraction below 1, for -47 <= k <= 0
PRIM_ALWAYS_INLINE Fixed192 decimalFraction(FF v, int k) {
    if (k != 0) v = ff_mul(v, ff_decimal(1, k));
    return (v.e > 0) ? (Fixed192){{0, 0, 0}} : ff_fraction(v);
}

// x = +- c 10^q; below 120, and for erf below 9
static bool fastErf(BID_UINT128 *res, bool complement, bool xneg, u128 c, int q, int sci, _IDEC_round rnd_mode,
                    _IDEC_flags *pfpsf) {
    uint64_t none;
    if (sci < 0) {
        // x 2/sqrt(pi) (1 - x^2/3 + ...), over 2
        FF xf = {{{0, 0, 0}}, 0};
        Fixed192 a = {{0, 0, 0}};
        if (sci > -40) {
            if (q < -79) return false;
            xf = ff_decimal(c, q);
            a = shr_fixed192(xf.m, -xf.e);
        }
        Fixed192 u = mul_fixed192(a, a), p;
        const int n = (int)(sizeof ERF / sizeof ERF[0]);
        int top = (sci < -8) ? 10 : n - 1;
        // 128 bits are enough from term 20 up, which is below 1/20! = 2^-61
        u128 ut = pack_128_64x64(u.w[2], u.w[1]), h = top128_fixed192(ERF[top]);
        int i = top - 1;
        for (; i >= 20; i--) h = top128_fixed192(ERF[i]) - mul_fixed128(h, ut);
        p = (top > 20) ? of128_fixed192(h) : load_fixed192(ERF[top]);
        for (; i >= 0; i--) p = sub_fixed192(load_fixed192(ERF[i]), mul_fixed192(p, u));
        FF g = ff_norm(p, 1);
        if (!complement) {
            return (sci > -30) ? fastRound(res, ff_mul(g, xf), 0, xneg, 165, rnd_mode, pfpsf)
                               : fastRound(res, ff_mul(g, ff_decimal(c, -20)), q + 20, xneg, 165, rnd_mode, pfpsf);
        }
        if (sci <= -40) return false;
        Fixed192 e = f3_half(mul_fixed192(p, a)), half = {{0, 0, UINT64_C(1) << 63}}; // erf / 4
        e = add_fixed192(&none, e, e);                                            // erf / 2
        return fastRound(res, ff_norm(xneg ? add_fixed192(&none, half, e) : sub_fixed192(half, e), 1), 0, false, 165, rnd_mode, pfpsf);
    }
    // erfc(x) = (2h/pi) x e^-x^2 sum a_k / (x^2 + h^2 k^2) - 2 / (e^(2 pi x / h) - 1), h = 0.3,
    // to a relative 2^-155. The sum is p/q, with q kept as 2^-sc per factor, and p as 2^-g too
    // so that p stays below q.
    uint64_t o[5], sq[10], o2[5], t[10];
    ofDecimal_fixed64_256(o, c, q);
    mul_u64Array(sq, o, 5, o, 5);
    for (int i = 0; i < 5; i++) o2[i] = sq[i + 4];
    Fixed192 y;
    int k;
    if ((o2[4] > 14200)) return false;
    FF x = ff_words(o, 5, 256), x2 = ff_words(o2, 5, 256);
    if (!expCore(&y, &k, o2, true)) return false;
    // d = (x^2 + 0.09 k^2) 2^-sc
    int sc = (x2.e < 8) ? 8 : x2.e + 1;
    Fixed192 xd = shr_fixed192(x2.m, sc - x2.e), qn = xd;
    int g2 = (sc == 8) ? 10 : 5;
    Fixed192 pn = shr_fixed192(load_fixed192(ERFC_A[0]), g2);
    uint64_t nine[3] = {UINT64_C(0x0a3d70a3d70a3d71), UINT64_C(0x70a3d70a3d70a3d7), UINT64_C(0x170a3d70a3d70a3d)}; // 0.09
    Fixed192 h2 = shr_fixed192(load_fixed192(nine), sc), b = {{0, 0, 0}}, step = h2, two = add_fixed192(&none, h2, h2);
    const int n = (int)(sizeof ERFC_A / sizeof ERFC_A[0]);
    for (int i = 1; i < n; i++) {
        b = add_fixed192(&none, b, step);
        step = add_fixed192(&none, step, two);
        Fixed192 d = add_fixed192(&none, xd, b);
        pn = add_fixed192(&none, mul_fixed192(pn, d), f3_small_shr(mul_fixed192(load_fixed192(ERFC_A[i]), qn), g2));
        qn = mul_fixed192(qn, d);
        int z = 64 - bitLen_u64(qn.w[2]);
        if (z > 1) { // at most 9
            qn = f3_small_shl(qn, z - 1);
            pn = f3_small_shl(pn, z - 1);
        }
    }
    FF v = ff_mul(ff_norm(pn, g2 - sc), ff_inv(ff_norm(qn, 0)));
    v = ff_mul(v, ff_mul(x, ff_norm(y, 4)));
    v = ff_mul(v, ff_norm(load_fixed192(ERFC_2H_PI), 0));
    // Below 2^-150 of v from 8.1, and below 2^-150 from 5
    if (o[4] < ((complement && !xneg) ? 9u : 5u)) {
        uint64_t w[5];
        mul_u64Array(t, o, 5, ERFC_2PI_H, 5);
        for (int i = 0; i < 5; i++) w[i] = t[i + 4];
        Fixed192 yw;
        int kw;
        if (!expCore(&yw, &kw, w, true)) return false;
        if (k - kw < 46) {
            FF g = ff_norm(yw, 4);
            Fixed192 e = decimalFraction(g, kw), one = {{~UINT64_C(0), ~UINT64_C(0), ~UINT64_C(0)}};
            g = ff_mul(g, ff_inv(ff_norm(sub_fixed192(one, e), 0))); // w / (1 - w)
            g.e++;
            if (kw != k) g = ff_mul(g, ff_decimal(1, kw - k));
            v = ff_norm(sub_fixed192(v.m, shr_fixed192(g.m, v.e - g.e)), v.e);
        }
    }
    if (complement && !xneg) return fastRound(res, v, k, false, 146, rnd_mode, pfpsf);
    // 1 - that, or 2 - that
    if (k < -60) return false;
    Fixed192 e = f3_half(decimalFraction(v, k)), half = {{0, 0, UINT64_C(1) << 63}};
    if (complement) {
        Fixed192 m = sub_fixed192((Fixed192){{0, 0, 0}}, e); // (2 - v) / 2
        return fastRound(res, ff_norm(m, 1), 0, false, 146, rnd_mode, pfpsf);
    }
    return fastRound(res, ff_norm(sub_fixed192(half, e), 1), 0, xneg, 146, rnd_mode, pfpsf);
}

#endif
