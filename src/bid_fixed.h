// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_FIXED_H
#define DECIMAL128_C_LIBBID_FIXED_H

// Fixed-point helpers for exp and log. Words are least significant first. Products keep
// the high words and drop the rest, so each is low by less than one last bit.

#include "bid_kernel.h"

#include "MulPow10.h"
#include "bid_fixed_tables.h"

typedef unsigned __int128 u128;
// A 128-bit fraction: the value is n / 2^128. The same type as u128, which stays the name for
// whole numbers (coefficients, powers of ten).
typedef u128 Fixed128;
typedef struct { uint64_t w[3]; } Fixed192; // 192 fraction bits unless said otherwise

PRIM_ALWAYS_INLINE u128 pack_128_64x64(uint64_t hi, uint64_t lo) { return ((u128)hi << 64) | lo; }
PRIM_ALWAYS_INLINE u128 powerOfTen128(int k) { return pack_128_64x64(p10hi(k), p10lo(k)); }

PRIM_ALWAYS_INLINE Fixed192 load_fixed192(const uint64_t *p) { return (Fixed192){{p[0], p[1], p[2]}}; }
PRIM_ALWAYS_INLINE Fixed128 top128_fixed192(const uint64_t *p) { return pack_128_64x64(p[2], p[1]); }
PRIM_ALWAYS_INLINE Fixed192 of128_fixed192(u128 a) { return (Fixed192){{0, (uint64_t)a, (uint64_t)(a >> 64)}}; }

PRIM_ALWAYS_INLINE Fixed192 add_fixed192(uint64_t *carry, Fixed192 a, Fixed192 b) {
    Fixed192 r;
    uint64_t c = addCarry64(&r.w[0], 0, a.w[0], b.w[0]);
    c = addCarry64(&r.w[1], c, a.w[1], b.w[1]);
    *carry = addCarry64(&r.w[2], c, a.w[2], b.w[2]);
    return r;
}

PRIM_ALWAYS_INLINE Fixed192 sub_fixed192(Fixed192 a, Fixed192 b) {
    Fixed192 r;
    uint64_t c = subBorrow64(&r.w[0], 0, a.w[0], b.w[0]);
    c = subBorrow64(&r.w[1], c, a.w[1], b.w[1]);
    subBorrow64(&r.w[2], c, a.w[2], b.w[2]);
    return r;
}

// The high 192 bits of a * b.
PRIM_ALWAYS_INLINE Fixed192 mul_fixed192(Fixed192 a, Fixed192 b) {
    uint64_t c, r1, r2, r3, r4;
    u128 t = (u128)a.w[0] * b.w[0];
    t = (u128)a.w[0] * b.w[1] + (uint64_t)(t >> 64);
    r1 = (uint64_t)t;
    t = (u128)a.w[0] * b.w[2] + (uint64_t)(t >> 64);
    r2 = (uint64_t)t;
    r3 = (uint64_t)(t >> 64);
    t = (u128)a.w[1] * b.w[0] + r1;
    c = (uint64_t)(t >> 64);
    t = (u128)a.w[1] * b.w[1] + r2 + c;
    r2 = (uint64_t)t;
    c = (uint64_t)(t >> 64);
    t = (u128)a.w[1] * b.w[2] + r3 + c;
    r3 = (uint64_t)t;
    r4 = (uint64_t)(t >> 64);
    t = (u128)a.w[2] * b.w[0] + r2;
    c = (uint64_t)(t >> 64);
    t = (u128)a.w[2] * b.w[1] + r3 + c;
    r3 = (uint64_t)t;
    c = (uint64_t)(t >> 64);
    t = (u128)a.w[2] * b.w[2] + r4 + c;
    return (Fixed192){{r3, (uint64_t)t, (uint64_t)(t >> 64)}};
}

// The high 192 bits of a * a.
PRIM_ALWAYS_INLINE Fixed192 sqr_fixed192(Fixed192 a) {
    // The products of two different words, doubled, and the squares of the words.
    u128 t = (u128)a.w[0] * a.w[1];
    uint64_t c1 = (uint64_t)t;
    t = (u128)a.w[0] * a.w[2] + (uint64_t)(t >> 64);
    uint64_t c2 = (uint64_t)t;
    t = (u128)a.w[1] * a.w[2] + (uint64_t)(t >> 64);
    uint64_t c3 = (uint64_t)t, c4 = (uint64_t)(t >> 64);
    u128 s0 = (u128)a.w[0] * a.w[0], s1 = (u128)a.w[1] * a.w[1], s2 = (u128)a.w[2] * a.w[2];
    uint64_t low;
    Fixed192 r;
    uint64_t c = addCarry64(&low, 0, c1 << 1, (uint64_t)(s0 >> 64));
    c = addCarry64(&low, c, (c2 << 1) | (c1 >> 63), (uint64_t)s1);
    c = addCarry64(&r.w[0], c, (c3 << 1) | (c2 >> 63), (uint64_t)(s1 >> 64));
    c = addCarry64(&r.w[1], c, (c4 << 1) | (c3 >> 63), (uint64_t)s2);
    r.w[2] = (uint64_t)(s2 >> 64) + (c4 >> 63) + c;
    return r;
}

// The high 128 bits of a * b.
PRIM_ALWAYS_INLINE Fixed128 mul_fixed128(Fixed128 a, Fixed128 b) {
    uint64_t a0 = (uint64_t)a, a1 = (uint64_t)(a >> 64), b0 = (uint64_t)b, b1 = (uint64_t)(b >> 64);
    u128 x = (u128)a0 * b1, y = (u128)a1 * b0;
    u128 m = (((u128)a0 * b0) >> 64) + (uint64_t)x + (uint64_t)y;
    return (u128)a1 * b1 + (x >> 64) + (y >> 64) + (m >> 64);
}

// r[0 .. na+nb) = a * b
PRIM_ALWAYS_INLINE void mul_u64Array(uint64_t *r, const uint64_t *a, int na, const uint64_t *b, int nb) {
    for (int i = 0; i < na + nb; i++) r[i] = 0;
    for (int i = 0; i < na; i++) {
        uint64_t c = 0;
        for (int j = 0; j < nb; j++) {
            u128 t = (u128)a[i] * b[j] + r[i + j] + c;
            r[i + j] = (uint64_t)t;
            c = (uint64_t)(t >> 64);
        }
        r[i + nb] = c;
    }
}

// r[0 .. 2n) = a * a, as mul_u64Array(r, a, n, a, n) gives it: the products of two different words
// once, doubled, then the squares of the words.
PRIM_ALWAYS_INLINE void sqr_u64Array(uint64_t *r, const uint64_t *a, int n) {
    for (int i = 0; i < 2 * n; i++) r[i] = 0;
    for (int i = 0; i < n; i++) {
        uint64_t c = 0;
        for (int j = i + 1; j < n; j++) {
            u128 t = (u128)a[i] * a[j] + r[i + j] + c;
            r[i + j] = (uint64_t)t;
            c = (uint64_t)(t >> 64);
        }
        r[i + n] = c;
    }
    uint64_t top = 0, c = 0;
    for (int i = 0; i < 2 * n; i++) {
        uint64_t w = r[i];
        r[i] = (w << 1) | top;
        top = w >> 63;
    }
    for (int i = 0; i < n; i++) {
        u128 s = (u128)a[i] * a[i];
        c = addCarry64(&r[2 * i], c, r[2 * i], (uint64_t)s);
        c = addCarry64(&r[2 * i + 1], c, r[2 * i + 1], (uint64_t)(s >> 64));
    }
}

// r[0 .. n) = a[0 .. na) >> s
PRIM_ALWAYS_INLINE void shr_u64Array(uint64_t *r, int n, const uint64_t *a, int na, int s) {
    int ws = s >> 6, bs = s & 63;
    for (int i = 0; i < n; i++) {
        uint64_t lo = (i + ws < na) ? a[i + ws] : 0, hi = (i + ws + 1 < na) ? a[i + ws + 1] : 0;
        r[i] = (bs == 0) ? lo : ((lo >> bs) | (hi << (64 - bs)));
    }
}

PRIM_ALWAYS_INLINE void neg_u64Array(uint64_t *a, int n) {
    uint64_t b = 0;
    for (int i = 0; i < n; i++) {
        uint64_t v;
        b = subBorrow64(&v, b, 0, a[i]);
        a[i] = v;
    }
}

// c * 10^q for c < 10^34 and -80 <= q < 0, as p / 2^(the return value).
PRIM_ALWAYS_INLINE int ofDecimal_u64Array(uint64_t p[7], u128 c, int q) {
    int j = (15 - q) >> 4;
    uint64_t m = p10lo(16 * j + q), cw[3];
    u128 t = (u128)(uint64_t)c * m;
    cw[0] = (uint64_t)t;
    t = (u128)(uint64_t)(c >> 64) * m + (uint64_t)(t >> 64);
    cw[1] = (uint64_t)t;
    cw[2] = (uint64_t)(t >> 64);
    mul_u64Array(p, cw, 3, FIXED_P10[j], 4);
    return FIXED_P10_SHIFT[j];
}

// The inexact result (z + the fraction) * 10^e, where 10^33 <= z < 10^34 and the exponent
// is in range. The fraction is not 0 or exactly a half.
PRIM_ALWAYS_INLINE BID_UINT128 fixed_result(u128 z, bool half, bool neg, int e, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    // libbid's modes: 0 to nearest, 1 down, 2 up, 3 to zero, 4 to nearest with ties away
    bool up = ((rnd == 0) || (rnd == 4)) ? half : ((rnd == 2) ? !neg : ((rnd == 1) && neg));
    z += up;
    if (z == 10 * powerOfTen128(33)) {
        z = powerOfTen128(33);
        e++;
    }
    *pfpsf |= BID_INEXACT;
    return bid_make((int64_t)z, (int64_t)(((uint64_t)neg << 63) | ((uint64_t)(e + 6176) << 49) | (uint64_t)(z >> 64)));
}

// Rounds m / 2^sh, where sh >= 192, m has n words (at most 9), 10^d is a guess at its leading digit,
// and the error is below 2^-window of a unit in the last place. False when undecided, unless window is 0.
bool d128bid_fixed_round(BID_UINT128 *res, const uint64_t *m, int n, int sh, int d, bool neg, int window,
                         _IDEC_round rnd, _IDEC_flags *pfpsf);

// The same before rounding: 10^33 <= z < 10^34, z 10^(d - 33), and whether the fraction after
// z is above a half.
bool d128bid_fixed_decimal(u128 *z, bool *half, const uint64_t *m, int n, int sh, int *d, int window);

// For |c * 10^q| < 2^-40 and q >= -80, when 192 bits do not decide: e^x, 2^x, 10^x, e^x - 1, ln(1 + x),
// log2(1 + x) or log10(1 + x) with 512 bits.
typedef enum { FIXED_EXP, FIXED_EXP2, FIXED_EXP10, FIXED_EXPM1, FIXED_LOG, FIXED_LOG2, FIXED_LOG10 } FixedFn;
bool d128bid_fixed_slow(BID_UINT128 *res, FixedFn fn, bool neg, u128 c, int q, _IDEC_round rnd, _IDEC_flags *pfpsf);

#endif
