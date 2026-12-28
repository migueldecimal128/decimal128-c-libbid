// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Multiply, on the stored BID words for ties-to-even (see bid128_addsub.c).

#include <stdint.h>

#include "bid_arith.h"


// The engine's kernel (d128_multiply_slow_tte, D128ArithMul.c): the exact product, biased
// by half of 10^j, and one reciprocal division. It is inexact unless the remainder is
// that half.
static PRIM_NOINLINE BID_UINT128 mulRest(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    int prodQExp = bid_qExp(x) + bid_qExp(y);
    if ((!bid_admit(x) || !bid_admit(y))) {
        return d128bid_mulGeneral(x, y, 0, pfpsf);
    }
    int64_t signBit = ((int64_t)x.w[BID_HIGH_128W] ^ (int64_t)y.w[BID_HIGH_128W]) & BID_SIGN; // the product's sign, at bit 49
    int qExp = prodQExp;                                             // the product's exponent

    // The product, four words.
    uint64_t x0 = x.w[BID_LOW_128W], x1 = (x.w[BID_HIGH_128W] & BID_HI49);
    uint64_t y0 = y.w[BID_LOW_128W], y1 = (y.w[BID_HIGH_128W] & BID_HI49);
    uint64_t g00, g01, g10, g11;
    uint64_t p0 = umulFull_64_64x64(x0, y0, &g00);
    uint64_t f01 = umulFull_64_64x64(x0, y1, &g01);
    uint64_t f10 = umulFull_64_64x64(x1, y0, &g10);
    uint64_t f11 = umulFull_64_64x64(x1, y1, &g11);
    uint64_t p1, p2, p3;
    uint64_t k1 = addCarry64(0, g00, f01, &p1);
    uint64_t k2 = addCarry64(0, p1, f10, &p1);
    k1 = addCarry64(k1, g01, g10, &p2);
    k2 = addCarry64(k2, p2, f11, &p2);
    p3 = g11 + k1 + k2;

    // The digits of p, by the bit length and a borrow compare.
    int j = digitLen_u256(p0, p1, p2, p3) - 34;
    if (j <= 0) {
        // Fewer than 35 digits: exact.
        if ((qExp < -6176) || (qExp > 6111)) {
            return d128bid_mulGeneral(x, y, 0, pfpsf);
        }
        return bid_make((int64_t)p0, (int64_t)((uint64_t)(qExp + 6176) << 49) | signBit | (int64_t)p1);
    }
    if (qExp + j < -6176) {
        // The subnormal range removes more digits than the precision does.
        return d128bid_mulGeneral(x, y, 0, pfpsf);
    }

    // Biased by half of d = 10^j.
    uint64_t d0 = (uint64_t)pow10_128_dw0(j), d1 = (uint64_t)pow10_128_dw1(j);
    uint64_t c = addCarry64(0, p0, (d0 >> 1) | (d1 << 63), &p0);
    c = addCarry64(c, p1, d1 >> 1, &p1);
    c = addCarry64(c, p2, 0, &p2);
    p3 += c;

    // a = floor(p / 2^s), below 2^127.
    unsigned s = (unsigned)recip10_128_s(j & 63);
    uint64_t u0 = p0, u1 = p1, u2 = p2;
    if (s >= 64) {
        u0 = p1;
        u1 = p2;
        u2 = p3;
    }
    unsigned sh = s & 63;
    // Go's shift by 64 gives 0; C's is undefined, so a zero shift keeps the word.
    uint64_t a0 = (u0 >> sh) | ((sh != 0) ? u1 << (64 - sh) : 0);
    uint64_t a1 = (u1 >> sh) | ((sh != 0) ? u2 << (64 - sh) : 0);

    // qe = floor(a * m / 2^128).
    uint64_t m0 = recip10_128_m((j << 1) & 127);
    uint64_t m1 = recip10_128_m(((j << 1) | 1) & 127);
    uint64_t h00, h01, h10, h11, mid, z;
    umulFull_64_64x64(a0, m0, &h00);
    uint64_t l01 = umulFull_64_64x64(a0, m1, &h01);
    uint64_t l10 = umulFull_64_64x64(a1, m0, &h10);
    uint64_t l11 = umulFull_64_64x64(a1, m1, &h11);
    uint64_t c1 = addCarry64(0, h00, l01, &mid);
    uint64_t c2 = addCarry64(0, mid, l10, &z);
    uint64_t q0, q1;
    c1 = addCarry64(c1, h01, h10, &q0);
    c2 = addCarry64(c2, q0, l11, &q0);
    q1 = h11 + c1 + c2;

    // r = p - qe * d, exact in 128 bits; one correction when r >= d.
    uint64_t rh, rl;
    rl = umulFull_64_64x64(q0, d0, &rh);
    rh += q0 * d1 + q1 * d0;
    c = subBorrow64(0, p0, rl, &rl);
    subBorrow64(c, p1, rh, &rh);
    uint64_t lt = subBorrow64(0, rl, d0, &z);
    lt = subBorrow64(lt, rh, d1, &z);
    uint64_t ge = lt ^ 1; // 1 when r >= d
    c = addCarry64(0, q0, ge, &q0);
    q1 += c;
    c = subBorrow64(0, rl, d0 & (0 - ge), &rl);
    subBorrow64(c, rh, d1 & (0 - ge), &rh);
    if ((rl | rh) == 0) {
        q0 &= ~(uint64_t)1; // a tie: the even neighbour
    }

    int exp = qExp + j;
    if ((q0 == (uint64_t)pow10_128_dw0(34)) && (q1 == (uint64_t)pow10_128_dw1(34))) {
        // Rounded up to 10^34: one digit too many.
        q0 = (uint64_t)pow10_128_dw0(33);
        q1 = (uint64_t)pow10_128_dw1(33);
        exp = exp + 1;
    }
    if (exp > 6111) {
        return d128bid_mulGeneral(x, y, 0, pfpsf);
    }
    if (((rl != ((d0 >> 1) | (d1 << 63))) || (rh != (d1 >> 1)))) { *pfpsf |= BID_INEXACT; }
    return bid_make((int64_t)q0, (int64_t)((uint64_t)(exp + 6176) << 49) | signBit | (int64_t)q1);
}

BID_UINT128 d128bid_mul(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_mul(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    // First, in every rounding mode: coefficients of one word, and a product below 2^112
    // in range.
    uint64_t hi;
    uint64_t lo = umulFull_64_64x64(x.w[BID_LOW_128W], y.w[BID_LOW_128W], &hi);
    int e = (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff) + (int)((y.w[BID_HIGH_128W] >> 49) & 0x3fff) - 6176;
    if ((((x.w[BID_HIGH_128W] | y.w[BID_HIGH_128W]) << 15) | (hi >> 48) | bid_special(x.w[BID_HIGH_128W]) | bid_special(y.w[BID_HIGH_128W])
         | (uint64_t)((unsigned)e > 12287u)) == 0) {
        return bid_make((int64_t)lo, (int64_t)(((uint64_t)e << 49) | ((x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W]) & (uint64_t)BID_SIGN) | hi));
    }
    return (rnd_mode == 0) ? mulRest(x, y, pfpsf) : d128bid_mulGeneral(x, y, rnd_mode, pfpsf);
}
