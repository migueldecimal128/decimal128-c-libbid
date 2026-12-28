// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_KERNEL_H
#define DECIMAL128_C_LIBBID_KERNEL_H

// For the kernels that work on the stored BID words, with no conversion: the sign is
// bit 63 of the high word, the biased exponent is bits 49 to 62, and the coefficient's
// high 49 bits are below. The design is csharp-bid's.

#include "bid128_internal.h"

#include "Compiler.h"
#include "D128ArithCompare.h"
#include "DivPow10WordReciprocal.h" // udiv128_pow10: divides by 10^k with reciprocal multiplies
#include "FinalizeTte.h"

#define BID_SIGN INT64_MIN
#define BID_HI49 ((UINT64_C(1) << 49) - 1)
#define BID_EXP_MASK (INT64_C(0x3FFF) << 49)
#define BID_INEXACT 0x20u

PRIM_ALWAYS_INLINE BID_UINT128 bid_make(int64_t lo, int64_t hi) {
    BID_UINT128 r = BID128_INIT_LOW_HIGH((uint64_t)lo, (uint64_t)hi);
    return r;
}

// 1 when bits 61 and 62 are both set (infinity, NaN, and the large-coefficient form,
// which is never canonical), and 0 otherwise.
PRIM_ALWAYS_INLINE uint64_t bid_special(uint64_t hi) { return ((hi & (hi << 1)) >> 62) & 1; }

// Whether x is finite and canonical. The kernels take nothing else.
PRIM_ALWAYS_INLINE bool bid_admit(BID_UINT128 x) {
    uint64_t c1 = x.w[BID_HIGH_128W] & BID_HI49;
    return (bid_special(x.w[BID_HIGH_128W]) == 0) && ((c1 < p10hi(34)) || ((c1 == p10hi(34)) && (x.w[BID_LOW_128W] < p10lo(34))));
}

// The unbiased exponent of a finite x.
PRIM_ALWAYS_INLINE int bid_qExp(BID_UINT128 x) { return (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff) - 6176; }

#define BID_INVALID 0x01u
#define BID_INF_HI UINT64_C(0x7800000000000000)
#define BID_NAN_HI UINT64_C(0x7c00000000000000)
#define BID_SNAN_HI UINT64_C(0x7e00000000000000)
#define BID_STEERING UINT64_C(0x6000000000000000)

PRIM_ALWAYS_INLINE bool bid_isNaN(BID_UINT128 x) { return (x.w[BID_HIGH_128W] & BID_NAN_HI) == BID_NAN_HI; }
PRIM_ALWAYS_INLINE bool bid_isSNaN(BID_UINT128 x) { return (x.w[BID_HIGH_128W] & BID_SNAN_HI) == BID_SNAN_HI; }
PRIM_ALWAYS_INLINE bool bid_isInf(BID_UINT128 x) { return (x.w[BID_HIGH_128W] & BID_NAN_HI) == BID_INF_HI; }
PRIM_ALWAYS_INLINE bool bid_isFinite(BID_UINT128 x) { return (x.w[BID_HIGH_128W] & BID_INF_HI) != BID_INF_HI; }

// The biased exponent of a finite x, in either form.
PRIM_ALWAYS_INLINE int bid_biased(uint64_t hi) {
    return (int)(((hi & BID_STEERING) == BID_STEERING) ? ((hi >> 47) & 0x3fff) : ((hi >> 49) & 0x3fff));
}

// Whether x is zero. A finite value that is not canonical is a zero.
PRIM_ALWAYS_INLINE bool bid_isZero(BID_UINT128 x) {
    if (bid_admit(x)) {
        return (x.w[BID_LOW_128W] | (x.w[BID_HIGH_128W] & BID_HI49)) == 0;
    }
    return bid_isFinite(x);
}

// x made canonical.
PRIM_ALWAYS_INLINE BID_UINT128 bid_canonical(BID_UINT128 x) {
    if (bid_admit(x)) {
        return x;
    }
    uint64_t sign = x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN;
    if (bid_isFinite(x)) {
        return bid_make(0, (int64_t)(sign | ((uint64_t)bid_biased(x.w[BID_HIGH_128W]) << 49)));
    }
    if (bid_isInf(x)) {
        return bid_make(0, (int64_t)(sign | BID_INF_HI));
    }
    uint64_t hi = x.w[BID_HIGH_128W] & ((UINT64_C(1) << 46) - 1);
    bool fits = (hi < p10hi(33)) || ((hi == p10hi(33)) && (x.w[BID_LOW_128W] < p10lo(33)));
    uint64_t kind = x.w[BID_HIGH_128W] & BID_SNAN_HI;
    return fits ? bid_make((int64_t)x.w[BID_LOW_128W], (int64_t)(sign | kind | hi)) : bid_make(0, (int64_t)(sign | kind));
}

// |x| against |y|: CMP754_LT, CMP754_EQ or CMP754_GT, for nonzero canonical values.
int d128bid_compareScaled(uint64_t x0, uint64_t x1, int xe, uint64_t y0, uint64_t y1, int ye);

PRIM_ALWAYS_INLINE int bid_compareMag(BID_UINT128 x, BID_UINT128 y) {
    uint64_t x0 = x.w[BID_LOW_128W], x1 = x.w[BID_HIGH_128W] & BID_HI49;
    uint64_t y0 = y.w[BID_LOW_128W], y1 = y.w[BID_HIGH_128W] & BID_HI49;
    if (((x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W]) & (uint64_t)BID_EXP_MASK) == 0) {
        return ((x0 == y0) && (x1 == y1)) ? CMP754_EQ
            : ((x1 > y1) || ((x1 == y1) && (x0 > y0))) ? CMP754_GT : CMP754_LT;
    }
    // Both coefficients of one word, as decimal128-c ecd96a5: inline, by one 64-by-64-bit
    // multiply of the coefficient with the larger exponent by 10^gap, gap capped at 19 (a
    // larger gap with a nonzero coefficient decides by itself). Out of line, these pairs
    // cost POWER9 one-word speed.
    if ((x1 | y1) == 0) {
        int xe = bid_qExp(x), ye = bid_qExp(y);
        bool swap = xe < ye;
        int gap = (swap) ? ye - xe : xe - ye;
        uint64_t a = (swap) ? y0 : x0, b = (swap) ? x0 : y0;
        int above = (swap) ? CMP754_LT : CMP754_GT, below = (swap) ? CMP754_GT : CMP754_LT;
        if ((gap > 19) && (a != 0)) {
            return above;
        }
        uint64_t lo;
        uint64_t hi = mul64(a, p10lo((gap < 19) ? gap : 19), &lo);
        return ((hi != 0) || (lo > b)) ? above : (lo < b) ? below : CMP754_EQ;
    }
    return d128bid_compareScaled(x0, x1, bid_qExp(x), y0, y1, bid_qExp(y));
}

// A quicker test than bid_admit, false also for the few values from 10^34 - 4e18 up.
PRIM_ALWAYS_INLINE bool bid_plain(BID_UINT128 x) {
    return (bid_special(x.w[BID_HIGH_128W]) == 0) && ((x.w[BID_HIGH_128W] & BID_HI49) < UINT64_C(0x1ED09BEAD87C0));
}

// Of two finite, canonical values.
PRIM_ALWAYS_INLINE int bid_compareFinite(BID_UINT128 x, BID_UINT128 y) {
    uint64_t x0 = x.w[BID_LOW_128W], x1 = x.w[BID_HIGH_128W] & BID_HI49;
    uint64_t y0 = y.w[BID_LOW_128W], y1 = y.w[BID_HIGH_128W] & BID_HI49;
    bool xNeg = (x.w[BID_HIGH_128W] >> 63) != 0, yNeg = (y.w[BID_HIGH_128W] >> 63) != 0;
    if ((x0 | x1) == 0) {
        return ((y0 | y1) == 0) ? CMP754_EQ : (yNeg) ? CMP754_GT : CMP754_LT;
    }
    if (((y0 | y1) == 0) || (xNeg != yNeg)) {
        return (xNeg) ? CMP754_LT : CMP754_GT;
    }
    int mag = bid_compareMag(x, y);
    return (xNeg) ? CMP754_LT + CMP754_GT - mag : mag;
}

typedef unsigned __int128 bid_u128;

PRIM_ALWAYS_INLINE bid_u128 bid_coeff(BID_UINT128 x) { return ((bid_u128)(x.w[BID_HIGH_128W] & BID_HI49) << 64) | x.w[BID_LOW_128W]; }
PRIM_ALWAYS_INLINE bid_u128 bid_ten(int k) { return ((bid_u128)p10hi(k) << 64) | p10lo(k); } // k is 0 to 38
// c / 10^k, k from 0 to 19, with c mod 10^k in *rem: reciprocal multiplies, no divide.
PRIM_ALWAYS_INLINE bid_u128 bid_divPow10(bid_u128 c, int k, uint64_t *rem) {
    uint64_t hi, lo;
    udiv128by64_pow10((uint64_t)(c >> 64), (uint64_t)c, k, &hi, &lo, rem);
    return ((bid_u128)hi << 64) | lo;
}

// c / 10^k, k from 0 to 38, 19 digits at a time; *exact says whether nothing was left over.
PRIM_ALWAYS_INLINE bid_u128 bid_divPow10Wide(bid_u128 c, int k, bool *exact) {
    uint64_t rem, left = 0;
    for (; k > 19; k -= 19) {
        c = bid_divPow10(c, 19, &rem);
        left |= rem;
    }
    c = bid_divPow10(c, k, &rem);
    *exact = (left | rem) == 0;
    return c;
}

// Whether 5 divides c, and then c / 5 in *q: the inverse of 5 modulo 2^128 and one compare.
PRIM_ALWAYS_INLINE bool bid_divExact5(bid_u128 c, bid_u128 *q) {
    bid_u128 t = c * (((bid_u128)inv5pow_128(3) << 64) | inv5pow_128(2));
    if (t > ~(bid_u128)0 / 5) return false;
    *q = t;
    return true;
}

PRIM_ALWAYS_INLINE int bid_digits(bid_u128 c) { return digitLen_u128((uint64_t)c, (uint64_t)(c >> 64)); }

// sign is 0 or the sign bit, and the exponent is biased.
PRIM_ALWAYS_INLINE BID_UINT128 bid_pack(uint64_t sign, int biased, bid_u128 c) {
    BID_UINT128 r = BID128_INIT_LOW_HIGH((uint64_t)c, sign | ((uint64_t)biased << 49) | (uint64_t)(c >> 64));
    return r;
}

// The default NaN, with invalid raised.
PRIM_ALWAYS_INLINE BID_UINT128 bid_invalid(_IDEC_flags *pfpsf) {
    *pfpsf |= BID_INVALID;
    BID_UINT128 r = BID128_INIT_LOW_HIGH(0, BID_NAN_HI);
    return r;
}

// The result of an operation on a NaN.
PRIM_ALWAYS_INLINE BID_UINT128 bid_quiet(BID_UINT128 x, _IDEC_flags *pfpsf) {
    *pfpsf |= bid_isSNaN(x) ? BID_INVALID : 0;
    x = bid_canonical(x);
    x.w[BID_HIGH_128W] &= ~(BID_SNAN_HI ^ BID_NAN_HI);
    return x;
}

// The same when x, or y, or both are: x if it is a NaN, otherwise y.
PRIM_ALWAYS_INLINE BID_UINT128 bid_quiet2(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    *pfpsf |= bid_isSNaN(y) ? BID_INVALID : 0;
    return bid_quiet(bid_isNaN(x) ? x : y, pfpsf);
}

// c / 10^k as an integer, rounded; c < 10^34 and k > 0.
PRIM_ALWAYS_INLINE bid_u128 bid_dropDigits(bid_u128 c, int k, bool negative, Round round, bool *inexact) {
    uint64_t q0 = 0, q1 = 0;
    int half = -1; // the discarded part against one half: -1 below, 0 equal, 1 above
    *inexact = c != 0;
    if (((uint64_t)(c >> 64) == 0) && (k <= 19)) {
        // One word: one reciprocal multiply, as decimal128-c's inline quantize divides.
        uint64_t c0 = (uint64_t)c, d = p10lo(k), lo;
        q0 = mul64(c0 >> k, recip5_64_m(k), &lo) >> recip5_64_s(k);
        uint64_t r = c0 - q0 * d;
        *inexact = r != 0;
        half = (r == (d >> 1)) ? 0 : (r > (d >> 1)) ? 1 : -1;
    } else if (k <= 34) {
        uint64_t r0, r1;
        divRemPow10_recip128((uint64_t)c, (uint64_t)(c >> 64), k, &q0, &q1, &r0, &r1);
        uint64_t d0 = p10lo(k), d1 = p10hi(k);
        uint64_t h0 = (d0 >> 1) | (d1 << 63), h1 = d1 >> 1;
        *inexact = (r0 | r1) != 0;
        half = ((r0 == h0) && (r1 == h1)) ? 0 : ((r1 > h1) || ((r1 == h1) && (r0 > h0))) ? 1 : -1;
    }
    bool up;
    switch (round) {
    case ROUND_TIES_TO_EVEN:
        up = (half > 0) || ((half == 0) && ((q0 & 1) != 0));
        break;
    case ROUND_TIES_TO_AWAY:
        up = half >= 0;
        break;
    case ROUND_TOWARD_POSITIVE:
        up = *inexact && !negative;
        break;
    case ROUND_TOWARD_NEGATIVE:
        up = *inexact && negative;
        break;
    default:
        up = false;
        break;
    }
    return (((bid_u128)q1 << 64) | q0) + up;
}

#endif
