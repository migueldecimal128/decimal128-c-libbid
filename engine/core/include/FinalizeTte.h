// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_FINALIZETTE_H
#define DECIMAL128C_CORE_FINALIZETTE_H

// The reciprocals of 10^j, j in [1, 76] (recip10_128_m / recip10_128_s, in
// PrimitiveTables), for the ties-to-even roundings that divide a wide value by a power of
// ten in one multiply (d128_multiply_tte, d128_add_tte, d128_fma_tte;
// GoUbdKernelGapWorkOrder.md L1, L5, FMA).
//
// The division by d = 10^j (1 <= j <= 76) is by a reciprocal. With l = bitLen(d) - 1,
// s = max(l - 6, 0) and m = floor(2^(128+s) / d), for a dividend p < d * 2^120 and
// a = floor(p / 2^s), the estimate qe = floor(a * m / 2^128) is q = floor(p / d) or
// q - 1:
//   - a < 2^127: for s = l - 6, a < d * 2^(120-s) < 2^(l+1+120-l+6); for s = 0,
//     d <= 100 < 2^7 and a = p < 2^127.
//   - m < 2^125, since m <= 2^(128+s) / 2^l.
//   - qe <= p / d, since a <= p / 2^s and m <= 2^(128+s) / d.
//   - p / d - a * m / 2^128 < (a + m + 1) / 2^128 < 1, so q < qe + 2.
// For j <= 34 the remainder p - qe * d is in [0, 2d), below 2^128 (2 * 10^34 < 2^115),
// so it is exact from the low 128 bits alone, and one comparison with d corrects qe.
// Past j = 34 (divRemPow10_256) the divisor and the remainder take four words; the
// bound on m and the proof are unchanged. The quotients here are below
// 10^34 + 1 < 2^120, inside the bound.
//
// mul64/add64/sub64 are Go's bits.Mul64/Add64/Sub64, so the ties-to-even kernels read
// as the Go reference does.
//
// In C: the helpers are force-inlined: Go writes them into their callers by hand (its
// inliner stops at cost 80); C keeps them shared (WorkOrder section 5). A helper that
// returns two words in Swift returns the second through a pointer. shl64 gives 0 for a
// shift by 64, as Go's shifts do (C's is undefined).

#include <stdint.h>

#include "Compiler.h"        // PRIM_ALWAYS_INLINE
#include "Native128.h"       // umulFull_64_64x64, addCarry64, subBorrow64
#include "PrimitiveTables.h" // pow10_128_dw0/dw1, pow10_256_dw0..3, recip10_128_m/s
#include "Tier0.h"           // clz_int_64

// a * b as (hi, lo): Go's bits.Mul64.
PRIM_ALWAYS_INLINE uint64_t mul64(uint64_t *lo, uint64_t a, uint64_t b) {
    uint64_t hi;
    *lo = umulFull_64_64x64(&hi, a, b);
    return hi;
}

// a + b + c and its carry: Go's bits.Add64, c in {0, 1}.
PRIM_ALWAYS_INLINE uint64_t add64(uint64_t *carry, uint64_t a, uint64_t b, uint64_t c) {
    uint64_t v;
    *carry = addCarry64(&v, c, a, b);
    return v;
}

// a - b - c and its borrow: Go's bits.Sub64, c in {0, 1}.
PRIM_ALWAYS_INLINE uint64_t sub64(uint64_t *borrow, uint64_t a, uint64_t b, uint64_t c) {
    uint64_t v;
    *borrow = subBorrow64(&v, c, a, b);
    return v;
}

// The number of significant bits of w (0 for 0): Go's bits.Len64.
PRIM_ALWAYS_INLINE int bitLen_u64(uint64_t w) {
    return 64 - clz_int_64((int64_t)w);
}

// x << n, n in [0, 64]: 0 for n == 64, as Go's shift gives.
PRIM_ALWAYS_INLINE uint64_t shl64(uint64_t x, unsigned n) {
    return (n >= 64) ? 0 : x << n;
}

PRIM_ALWAYS_INLINE uint64_t p10lo(int p) { return (uint64_t)pow10_128_dw0(p); }
PRIM_ALWAYS_INLINE uint64_t p10hi(int p) { return (uint64_t)pow10_128_dw1(p); }

// pow10_4 returns 10^t, t in [0, 77], as four words.
PRIM_ALWAYS_INLINE void pow10_4(uint64_t *w0, uint64_t *w1, uint64_t *w2, uint64_t *w3, int t) {
    if (t <= 38) {
        *w0 = p10lo(t);
        *w1 = p10hi(t);
        *w2 = 0;
        *w3 = 0;
        return;
    }
    *w0 = (uint64_t)pow10_256_dw0(t - 39);
    *w1 = (uint64_t)pow10_256_dw1(t - 39);
    *w2 = (uint64_t)pow10_256_dw2(t - 39);
    *w3 = (uint64_t)pow10_256_dw3(t - 39);
}

// digitLen_u128 is the number of decimal digits of (hi:lo) (0 for 0): the estimate
// from the bit length is the count or one short, and it is short exactly when the
// value less 10^t does not borrow. No data-dependent branch.
PRIM_ALWAYS_INLINE int digitLen_u128(uint64_t lo, uint64_t hi) {
    int n = (hi != 0) ? 64 + bitLen_u64(hi) : bitLen_u64(lo);
    int t = (n * 1233) >> 12;
    uint64_t b0, b1;
    sub64(&b0, lo, p10lo(t), 0);
    sub64(&b1, hi, p10hi(t), b0);
    return t + 1 - (int)b1;
}

// digitLen_u256 is the number of decimal digits of (p3:p2:p1:p0), at most 77 (0 for
// 0): the estimate from the bit length is the count or one short, and it is short
// exactly when the value less 10^t does not borrow. The bit length is taken by
// selects: the values of one band vary in which word is the top one.
PRIM_ALWAYS_INLINE int digitLen_u256(uint64_t p0, uint64_t p1, uint64_t p2, uint64_t p3) {
    int n = bitLen_u64(p0);
    n = (p1 != 0) ? 64 + bitLen_u64(p1) : n;
    n = (p2 != 0) ? 128 + bitLen_u64(p2) : n;
    n = (p3 != 0) ? 192 + bitLen_u64(p3) : n;
    int t = (n * 1233) >> 12;
    uint64_t w0, w1, w2, w3, b;
    pow10_4(&w0, &w1, &w2, &w3, t);
    sub64(&b, p0, w0, 0);
    sub64(&b, p1, w1, b);
    sub64(&b, p2, w2, b);
    sub64(&b, p3, w3, b);
    return t + 1 - (int)b;
}

// divRemPow10_recip128 returns (hi:lo) / 10^j and its remainder, for j in [1, 34]
// and a quotient below 2^120, by the reciprocal above and one correction.
PRIM_ALWAYS_INLINE void divRemPow10_recip128(uint64_t *q0, uint64_t *q1, uint64_t *r0,
                                             uint64_t *r1, uint64_t lo, uint64_t hi, int j) {
    uint64_t d0 = p10lo(j), d1 = p10hi(j);
    int s = recip10_128_s(j & 63);
    unsigned sh = (unsigned)s & 63;
    uint64_t a0 = (lo >> sh) | shl64(hi, 64 - sh);
    uint64_t a1 = hi >> sh;
    if (s >= 64) {
        a0 = hi >> sh;
        a1 = 0;
    }
    uint64_t m0 = recip10_128_m((j << 1) & 127);
    uint64_t m1 = recip10_128_m(((j << 1) | 1) & 127);
    uint64_t h00lo, h01lo, h10lo, h11lo;
    uint64_t h00hi = mul64(&h00lo, a0, m0), h01hi = mul64(&h01lo, a0, m1);
    uint64_t h10hi = mul64(&h10lo, a1, m0), h11hi = mul64(&h11lo, a1, m1);
    uint64_t midc, c2, qac, qbc;
    uint64_t mid = add64(&midc, h00hi, h01lo, 0);
    add64(&c2, mid, h10lo, 0);
    uint64_t qa = add64(&qac, h01hi, h10hi, midc);
    uint64_t qb = add64(&qbc, qa, h11lo, c2);
    uint64_t qv0 = qb;
    uint64_t qv1 = h11hi + qac + qbc;
    uint64_t rplo;
    uint64_t rphi = mul64(&rplo, qv0, d0);
    uint64_t rh = rphi + qv0 * d1 + qv1 * d0;
    uint64_t r0c, r1c, lt0, lt, qcc;
    uint64_t rv0 = sub64(&r0c, lo, rplo, 0);
    uint64_t rv1 = sub64(&r1c, hi, rh, r0c);
    sub64(&lt0, rv0, d0, 0);
    sub64(&lt, rv1, d1, lt0);
    uint64_t ge = lt ^ 1; // 1 when the remainder reaches d
    qv0 = add64(&qcc, qv0, ge, 0);
    qv1 = qv1 + qcc;
    rv0 = sub64(&r0c, rv0, d0 & (0 - ge), 0);
    rv1 = sub64(&r1c, rv1, d1 & (0 - ge), r0c);
    *q0 = qv0;
    *q1 = qv1;
    *r0 = rv0;
    *r1 = rv1;
}

// divRemPow10_256 returns (p3:p2:p1:p0) / 10^j and the remainder, for j in [1, 76] and
// a quotient below 2^120: the reciprocal above, with the divisor and the remainder in
// four words, and one correction.
PRIM_ALWAYS_INLINE void divRemPow10_256(uint64_t *q0, uint64_t *q1, uint64_t *r0, uint64_t *r1, uint64_t *r2,
                                        uint64_t *r3, uint64_t p0, uint64_t p1, uint64_t p2,
                                        uint64_t p3, int j) {
    uint64_t d0, d1, d2, d3;
    pow10_4(&d0, &d1, &d2, &d3, j);
    // a = p >> s, below 2^127: words w and w + 1 of p shifted by sh (s < 248, so
    // w <= 3; the words past p3 are zero).
    int s = recip10_128_s(j & 127);
    unsigned w = (unsigned)s >> 6, sh = (unsigned)s & 63;
    uint64_t uw0 = (w == 0) ? p0 : (w == 1) ? p1 : (w == 2) ? p2 : p3;
    uint64_t uw1 = (w == 0) ? p1 : (w == 1) ? p2 : (w == 2) ? p3 : 0;
    uint64_t uw2 = (w == 0) ? p2 : (w == 1) ? p3 : 0;
    uint64_t a0 = (uw0 >> sh) | shl64(uw1, 64 - sh);
    uint64_t a1 = (uw1 >> sh) | shl64(uw2, 64 - sh);
    uint64_t m0 = recip10_128_m((j << 1) & 255);
    uint64_t m1 = recip10_128_m(((j << 1) | 1) & 255);
    uint64_t h00lo, h01lo, h10lo, h11lo;
    uint64_t h00hi = mul64(&h00lo, a0, m0), h01hi = mul64(&h01lo, a0, m1);
    uint64_t h10hi = mul64(&h10lo, a1, m0), h11hi = mul64(&h11lo, a1, m1);
    uint64_t midc, c2, qac, qbc;
    uint64_t mid = add64(&midc, h00hi, h01lo, 0);
    add64(&c2, mid, h10lo, 0);
    uint64_t qa = add64(&qac, h01hi, h10hi, midc);
    uint64_t qb = add64(&qbc, qa, h11lo, c2);
    uint64_t qv0 = qb;
    uint64_t qv1 = h11hi + qac + qbc;
    // r = p - q * d, modulo 2^256.
    uint64_t tlo, g1lo, g2lo, e1lo, e2lo;
    uint64_t thi = mul64(&tlo, qv0, d0), g1hi = mul64(&g1lo, qv0, d1), g2hi = mul64(&g2lo, qv0, d2);
    uint64_t e1hi = mul64(&e1lo, qv1, d0), e2hi = mul64(&e2lo, qv1, d1);
    uint64_t x1c, x2c;
    uint64_t x1 = add64(&x1c, thi, g1lo, 0);
    uint64_t x2 = add64(&x2c, g1hi, g2lo, x1c);
    uint64_t x3 = g2hi + qv0 * d3 + x2c;
    x1 = add64(&x1c, x1, e1lo, 0);
    x2 = add64(&x2c, x2, e1hi, x1c);
    x3 = x3 + x2c;
    x2 = add64(&x2c, x2, e2lo, 0);
    x3 = x3 + e2hi + qv1 * d2 + x2c;
    uint64_t r0c, r1c, r2c, r3c, lt, qcc;
    uint64_t rv0 = sub64(&r0c, p0, tlo, 0);
    uint64_t rv1 = sub64(&r1c, p1, x1, r0c);
    uint64_t rv2 = sub64(&r2c, p2, x2, r1c);
    uint64_t rv3 = sub64(&r3c, p3, x3, r2c);
    sub64(&lt, rv0, d0, 0);
    sub64(&lt, rv1, d1, lt);
    sub64(&lt, rv2, d2, lt);
    sub64(&lt, rv3, d3, lt);
    uint64_t ge = lt ^ 1; // 1 when the remainder reaches d
    qv0 = add64(&qcc, qv0, ge, 0);
    qv1 = qv1 + qcc;
    uint64_t mask = 0 - ge;
    rv0 = sub64(&r0c, rv0, d0 & mask, 0);
    rv1 = sub64(&r1c, rv1, d1 & mask, r0c);
    rv2 = sub64(&r2c, rv2, d2 & mask, r1c);
    rv3 = sub64(&r3c, rv3, d3 & mask, r2c);
    *q0 = qv0;
    *q1 = qv1;
    *r0 = rv0;
    *r1 = rv1;
    *r2 = rv2;
    *r3 = rv3;
}

#endif
