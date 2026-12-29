// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// sin, cos and tan, and asin, acos, atan and atan2, in fixed point: decimal128-c c8ddff1, 4c4a943,
// 853412f and e54a7fb (core/src/FixedPointTrig.c), with the half-revolution kernels that sin, cos
// and tan reduce to.
#include "bid_fixed_trig.h"

#include <math.h> // floor, frexp, ldexp, sqrt (the 4-word arithmetic)

#include "bid_explog.h" // Fixed192, *_fixed192, *_u64Array, FIXED_FACT
#include "bid_trig_tables.h"

#define BASE2_FLOAT_BIT_COUNT 256
#include "bid_base2_float_body.h"

// v times 10^e10, v at least 10^-42 and below 2^128, rounded, its relative error being below
// 2^-(window + 114) (a 34-digit value is below 2^113 units).
static bool roundValue(BID_UINT128 *res, Base2Float v, int e10, int window, bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t m[5] = {0, v.w[0], v.w[1], v.w[2], v.w[3]}; // v = m / 2^(320 - v.e)
    int guess = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    u128 z;
    bool aboveHalf;
    if (!d128bid_fixed_decimal(m, 5, 320 - v.e, &guess, window, &z, &aboveHalf)) return false;
    *res = d128bid_fixed_rounded(neg, z, aboveHalf, guess - 33 + e10, rnd_mode, pfpsf);
    return true;
}

// sin t / t = 1 - t^2/3! + t^4/5! - ..., for t below 2^-9.9: ten terms leave out less than 2^-250.
static Base2Float sinOverT(Base2Float t2) {
    Base2Float one = W(of)(1), s = one;
    for (uint64_t n = 10; n >= 1; n--) s = W(sub)(one, W(divw)(W(mul)(t2, s), (2 * n) * (2 * n + 1)));
    return s;
}

// cos t = 1 - t^2/2! + t^4/4! - ...
static Base2Float cosSeries(Base2Float t2) {
    Base2Float one = W(of)(1), s = one;
    for (uint64_t n = 10; n >= 1; n--) s = W(sub)(one, W(divw)(W(mul)(t2, s), (2 * n - 1) * (2 * n)));
    return s;
}

// The 192-bit fraction a shifted left by 2, its top 2 bits being 0.
static Fixed192 shl2_fixed192(Fixed192 a) {
    return (Fixed192){{a.w[0] << 2, (a.w[1] << 2) | (a.w[0] >> 62), (a.w[2] << 2) | (a.w[1] >> 62)}};
}

static Fixed192 shl1_fixed192(Fixed192 a) { return (Fixed192){{a.w[0] << 1, (a.w[1] << 1) | (a.w[0] >> 63), (a.w[2] << 1) | (a.w[1] >> 63)}}; }

// a shifted left by z, 0 <= z < 64, its top z bits being 0.
static Fixed192 shl_fixed192(Fixed192 a, int z) {
    if (z == 0) return a;
    return (Fixed192){{a.w[0] << z, (a.w[1] << z) | (a.w[0] >> (64 - z)), (a.w[2] << z) | (a.w[1] >> (64 - z))}};
}

// 1/(2d) for d in [0.5, 1), in (0.5, 1): two Newton steps from a double, 53 -> 106 -> 212 bits.
// Each step is at most the true value (1/d (1 - (1 - dY)^2)), and the products are low, so Y never
// passes 1. The result is low by below 4 last bits.
static Fixed192 halfReciprocal(Fixed192 d) {
    double y = 0.5 / ((double)d.w[2] * 0x1p-64 + (double)d.w[1] * 0x1p-128);
    Fixed192 r = {{0, 0, (y >= 1) ? UINT64_MAX : (uint64_t)(y * 0x1p64)}}, half = {{0, 0, UINT64_C(1) << 63}};
    uint64_t none;
    for (int i = 0; i < 2; i++) { // r += 2 r (1/2 - d r)
        Fixed192 p = mul_fixed192(d, r);
        if (p.w[2] >> 63) {
            r = sub_fixed192(r, shl1_fixed192(mul_fixed192(r, sub_fixed192(p, half))));
        } else {
            r = add_fixed192(&none, r, shl1_fixed192(mul_fixed192(r, sub_fixed192(half, p))));
        }
    }
    return r;
}

// From s2 = s^2, below 2^-16.7: p = 1/3! - s^2/5! + ... + s^14/17! and q = 1/2! - s^2/4! + ... +
// s^14/16!, so that sin s = s - s s^2 p and vers s = 1 - cos s = s^2 q. They leave out s^19/19! and
// s^18/18!, below 2^-215 and 2^-202, and are low by below 4 last bits.
static void sinVersSeries(Fixed192 *p, Fixed192 *q, Fixed192 s2) {
    *p = load_fixed192(FIXED_FACT[17]);
    *q = load_fixed192(FIXED_FACT[16]);
    for (int i = 15; i >= 3; i -= 2) *p = sub_fixed192(load_fixed192(FIXED_FACT[i]), mul_fixed192(s2, *p));
    for (int i = 14; i >= 2; i -= 2) *q = sub_fixed192(load_fixed192(FIXED_FACT[i]), mul_fixed192(s2, *q));
}

// The rotation by an angle A of the table: from sin s and vers s = 1 - cos s to sin(A + s) and
// vers(A + s), with sin A and vers A from the table.
//   sin(A + s) = sin A - sin A vers s + sin s - vers A sin s
//   vers(A + s) = vers A + vers s - vers A vers s + sin A sin s
// Every term is in [0, 1), and the sums are too; Fixed192 arithmetic wraps, so the order is free.
static void rotate(const uint64_t sinA[3], const uint64_t versA[3], Fixed192 *sn, Fixed192 *vs) {
    Fixed192 sa = load_fixed192(sinA), va = load_fixed192(versA);
    uint64_t none;
    Fixed192 s = add_fixed192(&none, sub_fixed192(sa, mul_fixed192(sa, *vs)), sub_fixed192(*sn, mul_fixed192(va, *sn)));
    Fixed192 v = add_fixed192(&none, sub_fixed192(add_fixed192(&none, va, *vs), mul_fixed192(va, *vs)), mul_fixed192(sa, *sn));
    *sn = s;
    *vs = v;
}

// m / 2^sh times 10^e10, m three words, rounded: sh at least 0 is made at least 192 by three words
// below m. A negative sh (from a large tan or cot) leaves m / 2^sh a whole number, with no fraction
// bits to round by: d128bid_fixed_decimal, which cannot take that shift, would decline it, below 10^34 as
// within any window of 0 and above it as more than 34 digits. It is declined here.
static bool roundWords(BID_UINT128 *res, Fixed192 m, int sh, int e10, int window, bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (sh < 0) return false;
    uint64_t w[6] = {0, 0, 0, m.w[0], m.w[1], m.w[2]};
    int top = (m.w[2] != 0) ? 128 + bitLen_u64(m.w[2]) : (m.w[1] != 0) ? 64 + bitLen_u64(m.w[1]) : bitLen_u64(m.w[0]);
    int guess = (int)floor((double)(top - sh - 1) * 0.30102999566398120);
    u128 z;
    bool aboveHalf;
    if (!d128bid_fixed_decimal(w, 6, sh + 192, &guess, window, &z, &aboveHalf)) return false;
    *res = d128bid_fixed_rounded(neg, z, aboveHalf, guess - 33 + e10, rnd_mode, pfpsf);
    return true;
}

// fn of pi g, g = o / 2^sh in (0, 1/4], o of no words (at most 10) and at least 2^255, its relative
// error below 2^-rel.
static bool trigPiOfU64Array(BID_UINT128 *res, TrigPiFunction fn, bool neg, const uint64_t *o, int no, int sh, int rel,
                          _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    // sin pi g = sn / 2^(192 + zs), vers pi g = vs / 2^192
    Fixed192 sn, vs, p, q;
    int zs;
    int top = no - 1;
    while (o[top] == 0) top--;
    int bits = 64 * top + bitLen_u64(o[top]); // g in [2^(bits - 1 - sh), 2^(bits - sh))
    int zg = sh - bits; // g = G 2^-zg, G in [1/2, 1)
    if ((fn == TRIG_PI_FUNCTION_COS) && (zg >= 61)) { // 1 - (pi g)^2/2, below a tenth of a unit from 1
        *res = d128bid_nudge(neg, 1, 0, false, rnd_mode, pfpsf);
        return true;
    }
    if (zg >= 13) { // g below 2^-12: t = pi g = T 2^(2 - zg), T = (pi/4) G in [0.39, 0.79)
        Fixed192 gw;
        shr_u64Array(gw.w, 3, o, no, bits - 192); // G's 192 bits, low by below 1
        Fixed192 t = mul_fixed192(load_fixed192(TRIG_PI_OVER_4), gw), t2;
        Fixed192 tt = sqr_fixed192(t); // t^2 = tt 2^(4 - 2 zg), 2 zg - 4 at least 22
        shr_u64Array(t2.w, 3, tt.w, 3, 2 * zg - 4);
        sinVersSeries(&p, &q, t2);
        sn = sub_fixed192(t, mul_fixed192(t, mul_fixed192(t2, p)));
        vs = mul_fixed192(t2, q);
        zs = zg - 2;
    } else {
        // g = j/1024 + h, h below 2^-10, and s = pi h below 2^-8.3
        uint64_t f[4];
        shr_u64Array(f, 4, o, no, sh - 256); // g's 256 fraction bits
        unsigned j = (unsigned)(f[3] >> 54);
        Fixed192 h = {{f[1], f[2], f[3] & ((UINT64_C(1) << 54) - 1)}};
        Fixed192 s = mul_fixed192(load_fixed192(TRIG_PI_OVER_4), shl2_fixed192(h)), s2 = sqr_fixed192(s);
        sinVersSeries(&p, &q, s2);
        sn = sub_fixed192(s, mul_fixed192(s, mul_fixed192(s2, p)));
        vs = mul_fixed192(s2, q);
        rotate(TRIG_SIN[j], TRIG_VERS[j], &sn, &vs);
        zs = 0;
    }
    // Error. Table: g's 192 bits are low by below 1 last bit (2^-192), so s is by below 1 + pi/4
    // + 1; the series are low by below 4; the rotation adds 0.5 for each table value and below 1
    // for each product: sin and vers are within 16 last bits, 2^-188, and sin is at least
    // sin(pi 2^-12), above 2^-10.4: within 2^-177.6 of it. Series: T is within 3 of its last bits
    // and T at least 0.39, so sin is within 2^-188 of it, vers within 2^-190. cos = 1 - vers is
    // at least cos(pi/4), above 2^-0.6: within 2^-187.4 of it. The reciprocals are low by below 4
    // last bits of 1/2 and the products by 1: tan and cot are within 2^-177.4 of them.
    // Windows: R - 114, R being 177 or 187. An error of g below 2^-rel of it adds below 2^(1 - rel)
    // to each result (sin pi g, cos pi g, tan pi g and cot pi g change by at most 1.6 times as much
    // as g, relatively, for g in (0, 1/4]): the windows are at most rel - 116.
    int cap = rel - 116;
    if (cap < 20) return false;
    // 1 - vers; for a g below about 2^-96 vers is 0 in 192 bits, and 1 - 2^-192 stands for 1
    Fixed192 c = ((vs.w[0] | vs.w[1] | vs.w[2]) == 0) ? (Fixed192){{UINT64_MAX, UINT64_MAX, UINT64_MAX}} : sub_fixed192((Fixed192){{0, 0, 0}}, vs);
    switch (fn) {
    case TRIG_PI_FUNCTION_SIN: return roundWords(res, sn, 192 + zs, 0, (cap < 62) ? cap : 62, neg, rnd_mode, pfpsf);
    case TRIG_PI_FUNCTION_COS: return roundWords(res, c, 192, 0, (cap < 72) ? cap : 72, neg, rnd_mode, pfpsf);
    case TRIG_PI_FUNCTION_TAN: // sin / cos = 2 sin (1/(2 cos))
        return roundWords(res, mul_fixed192(sn, halfReciprocal(c)), 191 + zs, 0, (cap < 62) ? cap : 62, neg, rnd_mode, pfpsf);
    default: { // cos / sin, sin normalized to [1/2, 1) by z
        int z = 64 - bitLen_u64(sn.w[2]);
        return roundWords(res, mul_fixed192(c, halfReciprocal(shl_fixed192(sn, z))), 191 - z - zs, 0, (cap < 62) ? cap : 62, neg, rnd_mode, pfpsf);
    }
    }
}

// c mod 10^k, and whether c / 10^k, rounded down, is odd: k from 1 to 34, c below 10^34.
static u128 fractionOfTen(u128 c, int k, bool *odd) {
    uint64_t q0, q1, r0, r1; // c is below 10^34, so the quotient is below 2^120
    divRemPow10_recip128(&q0, &q1, &r0, &r1, (uint64_t)c, (uint64_t)(c >> 64), k);
    *odd = (q0 & 1) != 0;
    return ((u128)r1 << 64) | r0;
}

// Ten-word numbers, least significant word first.
static void shl1_640(uint64_t r[10], const uint64_t a[10]) {
    for (int i = 9; i > 0; i--) r[i] = (a[i] << 1) | (a[i - 1] >> 63);
    r[0] = a[0] << 1;
}

static bool lt_640(const uint64_t a[10], const uint64_t b[10]) {
    for (int i = 9; i >= 0; i--) {
        if (a[i] != b[i]) return a[i] < b[i];
    }
    return false;
}

static void sub_640(uint64_t r[10], const uint64_t a[10], const uint64_t b[10]) {
    uint64_t borrow = 0;
    for (int i = 0; i < 10; i++) borrow = subBorrow64(&r[i], borrow, a[i], b[i]);
}

// fn of pi g for g = G / (2^(512 + a) 10^k), G of ten words, whose error is below 2^(128 + a) of
// its last places: G scaled by 10^-k as ofDecimal_u64Array does (FixedPointExpLog.h), its relative
// error then 2^-250 more.
static bool trigPiOfFraction(BID_UINT128 *res, TrigPiFunction fn, bool neg, const uint64_t g[10], int a, int k,
                             _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int top = 9;
    while ((top >= 0) && (g[top] == 0)) top--;
    if (top < 0) return false;
    int bits = 64 * top + bitLen_u64(g[top]);
    if (bits < 256) return false; // too near a multiple of pi/2 for 192 bits
    int rel = bits - 1 - 128 - a;
    if (rel > 250) rel = 250;
    uint64_t a4[4], o[9];
    shr_u64Array(a4, 4, g, 10, bits - 256); // the top 256 bits, low by below 2^-255 of them
    if (k == 0) return trigPiOfU64Array(res, fn, neg, a4, 4, 768 + a - bits, rel, rnd_mode, pfpsf);
    int j = (15 + k) >> 4;
    uint64_t m = p10lo(16 * j - k), t5[5];
    mul_u64Array(t5, a4, 4, &m, 1);
    mul_u64Array(o, t5, 5, FIXED_P10[j], 4);
    return trigPiOfU64Array(res, fn, neg, o, 9, FIXED_P10_SHIFT[j] + 768 + a - bits, rel, rnd_mode, pfpsf);
}

bool d128bid_fixed_trig(TrigFunction fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    // |x| / pi = c 10^q / pi = y / (2^512 10^k): y low by below X 2^-512 of a unit, below 2^128 last
    // places.
    u128 x = c;
    for (int i = q; i > 0; i -= 19) {
        uint64_t t = p10lo((i < 19) ? i : 19);
        x *= t; // below 2^128
    }
    int k = (q < 0) ? -q : 0;
    uint64_t y[10], xw[2] = {(uint64_t)x, (uint64_t)(x >> 64)};
    mul_u64Array(y, TRIG_INV_PI, 8, xw, 2);
    if (k > 34) { // |x| below 1/10: g = |x| / pi
        TrigPiFunction kn = (fn == TRIG_FUNCTION_SIN) ? TRIG_PI_FUNCTION_SIN : (fn == TRIG_FUNCTION_COS) ? TRIG_PI_FUNCTION_COS : TRIG_PI_FUNCTION_TAN;
        return trigPiOfFraction(res, kn, (fn == TRIG_FUNCTION_COS) ? false : xneg, y, 0, k, rnd_mode, pfpsf);
    }
    // |x| / pi = m + N / D, D = 10^k 2^512, m odd or even: the integer part of y, below 2^112,
    // split exactly by 10^k
    bool odd;
    u128 yi = pack_128_64x64(y[9], y[8]), ri = 0;
    if (k == 0) {
        odd = (y[8] & 1) != 0;
    } else {
        ri = fractionOfTen(yi, k, &odd);
    }
    u128 ten = bid_ten(k);
    uint64_t n[10] = {y[0], y[1], y[2], y[3], y[4], y[5], y[6], y[7], (uint64_t)ri, (uint64_t)(ri >> 64)};
    uint64_t d[10] = {0, 0, 0, 0, 0, 0, 0, 0, (uint64_t)ten, (uint64_t)(ten >> 64)}, n2[10], n4[10], g[10];
    // sin pi (m + f) = (-1)^m sin pi f, cos likewise; tan has the period 1
    bool neg = (fn == TRIG_FUNCTION_SIN) ? (xneg != odd) : (fn == TRIG_FUNCTION_COS) ? odd : xneg;
    shl1_640(n2, n);
    if (lt_640(d, n2)) { // f above 1/2: sin pi (1 - f) = sin pi f, cos and tan change sign
        sub_640(n, d, n);
        shl1_640(n2, n);
        if (fn != TRIG_FUNCTION_SIN) neg = !neg;
    }
    shl1_640(n4, n2);
    bool near = !lt_640(d, n4); // f at most 1/4
    TrigPiFunction kn;
    switch (fn) {
    case TRIG_FUNCTION_SIN: kn = near ? TRIG_PI_FUNCTION_SIN : TRIG_PI_FUNCTION_COS; break;
    case TRIG_FUNCTION_COS: kn = near ? TRIG_PI_FUNCTION_COS : TRIG_PI_FUNCTION_SIN; break;
    default: kn = near ? TRIG_PI_FUNCTION_TAN : TRIG_PI_FUNCTION_COT; break;
    }
    if (near) return trigPiOfFraction(res, kn, neg, n, 0, k, rnd_mode, pfpsf);
    sub_640(g, d, n2); // 1/2 - f, times 2
    return trigPiOfFraction(res, kn, neg, g, 1, k, rnd_mode, pfpsf);
}

bool d128bid_fixed_trig_near_zero(TrigFunction fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    // The series in x itself, each 4-word step within 2^-252 of it: R above 244, so the window
    // can be 130, as for the hyperbolic functions near 0. It must be that wide for a short x,
    // whose first terms can be exact in 34 digits: cos 1E-15 = 1 - 5E-31 + 4.2E-62.
    Base2Float x = W(pow10)(W(of128)(c), q), x2 = W(sqr)(x), v;
    switch (fn) {
    case TRIG_FUNCTION_SIN: v = W(mul)(x, sinOverT(x2)); break;
    case TRIG_FUNCTION_COS: v = cosSeries(x2); break;
    default: v = W(div)(W(mul)(x, sinOverT(x2)), cosSeries(x2)); break;
    }
    return roundValue(res, v, 0, 130, (fn == TRIG_FUNCTION_COS) ? false : xneg, rnd_mode, pfpsf);
}

// ---- The inverse functions: the angle of a point (x, y), from atan((2j + 1)/128) and one division.

// The terms of the arctangent series: for r below 2^-6.9 (the table's steps), 14 leave out below
// r^31/31 < 2^-216 of r; for t below 2^-11 (the small arguments), 9 leave out below t^20 < 2^-220.
#define ATAN_TABLE_TERMS 14
#define ATAN_SMALL_TERMS 9

// atan r = r - r r^2 (1/3 - r^2/5 + ...), from r and r^2, low by below 4 last bits.
static Fixed192 atanSeries(Fixed192 r, Fixed192 r2, int terms) {
    Fixed192 p = load_fixed192(TRIG_ODD_INV[terms]);
    for (int k = terms - 1; k >= 1; k--) p = sub_fixed192(load_fixed192(TRIG_ODD_INV[k]), mul_fixed192(r2, p));
    return sub_fixed192(r, mul_fixed192(r, mul_fixed192(r2, p)));
}

static Fixed192 shr_fixed192(Fixed192 a, int s) { // s at least 0
    Fixed192 r;
    shr_u64Array(r.w, 3, a.w, 3, s);
    return r;
}

// c 10^q, c nonzero and q from -80 to 76, as m 2^(e - 192), m's top bit set: within 2^-189 of it.
static void decimalToBinary(Fixed192 *m, int *e, u128 c, int q) {
    if (q < 0) { // c 10^q = p / 2^sh, p at least 2^255 (c at least 1, 10^q's words normalized)
        uint64_t p[7];
        int sh = ofDecimal_u64Array(p, c, q), top = 6;
        while (p[top] == 0) top--;
        int bits = 64 * top + bitLen_u64(p[top]);
        shr_u64Array(m->w, 3, p, 7, bits - 192);
        *e = bits - sh;
        return;
    }
    if ((q == 0) && ((uint64_t)(c >> 64) == 0) && ((uint64_t)c == 1)) { // 1, as atan's x
        *m = (Fixed192){{0, 0, UINT64_C(1) << 63}};
        *e = 1;
        return;
    }
    uint64_t w[9] = {0}; // the value is w / 2^192: three zero words, then c 10^q
    u128 t = bid_ten((q < 38) ? q : 38);
    uint64_t cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)}, tw[2] = {(uint64_t)t, (uint64_t)(t >> 64)};
    mul_u64Array(w + 3, cw, 2, tw, 2);
    if (q > 38) {
        uint64_t u[4] = {w[3], w[4], w[5], w[6]};
        t = bid_ten(q - 38);
        tw[0] = (uint64_t)t;
        tw[1] = (uint64_t)(t >> 64);
        mul_u64Array(w + 3, u, 4, tw, 2);
    }
    int top = 8;
    while (w[top] == 0) top--;
    int bits = 64 * top + bitLen_u64(w[top]);
    shr_u64Array(m->w, 3, w, 9, bits - 192);
    *e = bits - 192;
}

// atan(y/x) for y/x from 2^-12 to 1 (and a little beyond, from a rounded y or x), x in [1/4, 1/2)
// and y at most x, in 192 fraction bits: j from the doubles of y/x, c = (2j + 1)/128 and
// atan(y/x) = atan c + atan r, r = (y - c x)/(x + c y), |r| at most 1/128 and a little.
static Fixed192 atanOfTable(Fixed192 y, Fixed192 x) {
    double t = ((double)y.w[2] + (double)y.w[1] * 0x1p-64) / ((double)x.w[2] + (double)x.w[1] * 0x1p-64);
    unsigned j = (unsigned)(t * 64);
    if (j > 63) j = 63;
    Fixed192 c = {{0, 0, (uint64_t)(2 * j + 1) << 57}};
    Fixed192 num = sub_fixed192(y, mul_fixed192(c, x));
    bool below = (num.w[2] >> 63) != 0; // y/x below c
    if (below) { num = sub_fixed192((Fixed192){{0, 0, 0}}, num); }
    uint64_t none;
    Fixed192 den = add_fixed192(&none, x, mul_fixed192(c, y)); // in [1/4, 1)
    int s = 1;
    if ((den.w[2] >> 63) == 0) {
        den = shl1_fixed192(den);
        s = 2;
    }
    Fixed192 r = shl_fixed192(mul_fixed192(num, halfReciprocal(den)), s), a = atanSeries(r, sqr_fixed192(r), ATAN_TABLE_TERMS);
    return below ? sub_fixed192(load_fixed192(TRIG_ATAN_MID[j]), a) : add_fixed192(&none, load_fixed192(TRIG_ATAN_MID[j]), a);
}

// The angle of the point (x, y) or, if left, (-x, y), x = xm 2^(ex - 192) and y = ym 2^(ey - 192)
// above 0, xm and ym with their top bits set, each within 2^-186 of it; in radians, or divided by
// pi if pi; times 10^e10, with the sign neg, rounded.
static bool angleRound(BID_UINT128 *res, bool pi, bool neg, bool left, Fixed192 ym, int ey, Fixed192 xm, int ex, int e10,
                       _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    bool swap = (ey > ex) || ((ey == ex) && ((ym.w[2] > xm.w[2]) || ((ym.w[2] == xm.w[2]) && ((ym.w[1] > xm.w[1]) ||
                                                                      ((ym.w[1] == xm.w[1]) && (ym.w[0] > xm.w[0]))))));
    if (swap) { // the angle is pi/2 less atan(x/y)
        Fixed192 tm = ym;
        ym = xm;
        xm = tm;
        int te = ey;
        ey = ex;
        ex = te;
    }
    int d = ey - ex, zt; // y/x below 2^(d + 1)
    Fixed192 phi;              // atan(y/x) = phi 2^-(192 + zt)
    if (d <= -12) {      // below 2^-11: the series alone, on y/x normalized
        Fixed192 t = mul_fixed192(ym, halfReciprocal(xm)); // ym / (2 xm) in (1/4, 1)
        int s = ((t.w[2] >> 63) != 0) ? 0 : 1;
        t = shl_fixed192(t, s);
        zt = s - d - 1; // y/x = t 2^-zt, zt at least 11
        phi = atanSeries(t, shr_fixed192(sqr_fixed192(t), 2 * zt), ATAN_SMALL_TERMS);
    } else {
        phi = atanOfTable(shr_fixed192(ym, 1 - d), shr_fixed192(xm, 1));
        zt = 0;
    }
    Fixed192 v;
    int sh;
    if (!swap && !left) {
        v = phi;
        sh = 192 + zt;
    } else { // 190 fraction bits: TRIG_PI_OVER_4 is pi in them
        Fixed192 pi190 = load_fixed192(TRIG_PI_OVER_4), p = shr_fixed192(phi, zt + 2);
        v = swap ? sub_fixed192(shr_fixed192(pi190, 1), p) : p;
        if (left) v = sub_fixed192(pi190, v);
        sh = 190;
    }
    if (pi) v = mul_fixed192(v, load_fixed192(TRIG_INV_PI + 5)); // 1/pi in 192 bits, low by below 1
    // Error. y/x is within 2^-185 of it (each part within 2^-186), and atan changes relatively less
    // than its argument; the series and the reductions add below 8 last bits of 2^-192 and of the
    // table value, and phi is at least atan 2^-12 on the table: phi is within 2^-172.9 of it. After
    // a subtraction from pi/2 or pi, at least pi/4, below 2^-185; the product by 1/pi adds 2^-189:
    // R is at least 172, and the window, R - 114, 56 leaves a margin.
    return roundWords(res, v, sh, e10, 56, neg, rnd_mode, pfpsf);
}

bool d128bid_fixed_angle(bool pi, bool neg, bool left, u128 yc, u128 xc, int q, int e10, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                     BID_UINT128 *res) {
    Fixed192 ym, xm;
    int ey, ex;
    decimalToBinary(&ym, &ey, yc, q);
    decimalToBinary(&xm, &ex, xc, 0);
    return angleRound(res, pi, neg, left, ym, ey, xm, ex, e10, rnd_mode, pfpsf);
}

// 1/(2 sqrt v) for v in [1/4, 1), in (1/2, 1]: two Newton steps from a double, 53 -> 106 -> 212 bits,
// s += 2 s (1/4 - v s^2). Within 4 last bits.
static Fixed192 halfRootReciprocal(Fixed192 v) {
    double y = 0.5 / sqrt((double)v.w[2] * 0x1p-64 + (double)v.w[1] * 0x1p-128);
    Fixed192 s = {{0, 0, (y >= 1) ? UINT64_MAX : (uint64_t)(y * 0x1p64)}}, quarter = {{0, 0, UINT64_C(1) << 62}};
    uint64_t none;
    for (int i = 0; i < 2; i++) {
        Fixed192 e = sub_fixed192(mul_fixed192(v, sqr_fixed192(s)), quarter); // v s^2 - 1/4, small
        if ((e.w[2] >> 63) != 0) {
            s = add_fixed192(&none, s, shl1_fixed192(mul_fixed192(s, sub_fixed192((Fixed192){{0, 0, 0}}, e))));
        } else {
            s = sub_fixed192(s, shl1_fixed192(mul_fixed192(s, e)));
        }
    }
    return s;
}

bool d128bid_fixed_arc_sin_cos(bool acos, bool pi, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    Fixed192 am, vm;
    int ea, ev;
    decimalToBinary(&am, &ea, c, q);
    // 1 - a^2 = vm 2^(ev - 192)
    if (q + bid_digits(c) == 0) { // a from 1/10 to 1: (1 - a)(1 + a), 1 - a exact
        u128 one = bid_ten(-q);
        Fixed192 um, wm;
        int eu, ew;
        decimalToBinary(&um, &eu, one - c, q);
        decimalToBinary(&wm, &ew, one + c, q);
        vm = mul_fixed192(um, wm);
        ev = eu + ew;
        if ((vm.w[2] >> 63) == 0) {
            vm = shl1_fixed192(vm);
            ev--;
        }
    } else { // a below 1/10, a^2 below 1/100; for an a below about 2^-96, a^2 is 0 in 192 bits, and
             // 1 - 2^-192 stands for 1
        Fixed192 a2 = shr_fixed192(sqr_fixed192(am), -2 * ea);
        vm = ((a2.w[0] | a2.w[1] | a2.w[2]) == 0) ? (Fixed192){{UINT64_MAX, UINT64_MAX, UINT64_MAX}} : sub_fixed192((Fixed192){{0, 0, 0}}, a2);
        ev = 0;
    }
    // its root, rm 2^(er - 192): v in [1/4, 1) times 2^(an even power)
    if ((ev & 1) != 0) {
        vm = shr_fixed192(vm, 1);
        ev++;
    }
    Fixed192 rm = shl1_fixed192(mul_fixed192(vm, halfRootReciprocal(vm))); // 2 v / (2 sqrt v), in [1/2, 1)
    int er = ev / 2;
    if ((rm.w[2] >> 63) == 0) { // only for a v of 1/4 less its last bits
        rm = shl1_fixed192(rm);
        er--;
    }
    // asin a = atan2(a, root), acos a = atan2(root, a)
    if (acos) return angleRound(res, pi, false, neg, rm, er, am, ea, 0, rnd_mode, pfpsf);
    return angleRound(res, pi, neg, false, am, ea, rm, er, 0, rnd_mode, pfpsf);
}

bool d128bid_fixed_arc_near_zero(bool asin, bool neg, u128 yc, u128 xc, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    // As d128bid_fixed_trig_near_zero: the series in t = y/x itself, for a short t whose first terms can
    // be exact in 34 digits (asin 6E-16 = 6E-16 + 3.6E-47 + ...). t below 10^-3: 13 terms leave out
    // below t^28 < 2^-279 of it; each 4-word step is within 2^-252, so R is above 244 and the window
    // 130.
    Base2Float t = W(div)(W(pow10)(W(of128)(yc), q), W(of128)(xc)), t2 = W(sqr)(t), one = W(of)(1), s;
    if (asin) { // asin t = t (1 + t^2/6 (1 + 9 t^2/20 (1 + ...))), the ratios (2k - 1)^2 / (2k (2k + 1))
        s = one;
        for (uint64_t k = 13; k >= 1; k--) s = W(add)(one, W(divw)(W(mulw)(W(mul)(t2, s), (2 * k - 1) * (2 * k - 1)), (2 * k) * (2 * k + 1)));
    } else { // atan t = t (1 - t^2/3 + t^4/5 - ...)
        s = W(divw)(one, 27);
        for (uint64_t k = 12;; k--) {
            s = W(sub)(W(divw)(one, 2 * k + 1), W(mul)(t2, s));
            if (k == 0) break;
        }
    }
    return roundValue(res, W(mul)(t, s), 0, 130, neg, rnd_mode, pfpsf);
}
