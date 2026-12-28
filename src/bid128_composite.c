// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Minimum and maximum, remainders, fdim and modf.
#include "bid_kernel.h"

#include "ReciprocalDivMG.h"
#include "U256Div.h"
#include "U256.h"
#include "U256Mul.h"

#define SIGN_BIT 0x8000000000000000u

int d128bid_quiet_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
int d128bid_quiet_less(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
int d128bid_quiet_greater(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sub(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_round_integral_zero(BID_UINT128 x, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_minnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_maxnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_minnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_maxnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_rem(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_fmod(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_fdim(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_modf(BID_UINT128 x, BID_UINT128 *pint, _IDEC_flags *pfpsf);

#define ABS(x) bid_make((int64_t)(x).w[BID_LOW_128W], (int64_t)((x).w[BID_HIGH_128W] & ~SIGN_BIT))

// Whether the minimum of two numbers is x.
static bool minIsX(BID_UINT128 x, BID_UINT128 y) {
    _IDEC_flags none = 0;
    if (!d128bid_quiet_equal(x, y, &none)) {
        return d128bid_quiet_less(x, y, &none);
    }
    int xe = (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff), ye = (int)((y.w[BID_HIGH_128W] >> 49) & 0x3fff);
    if (bid_isInf(x) || bid_isZero(x) || (xe == ye)) {
        return true;
    }
    // Equal values: the larger exponent if positive, the smaller if negative.
    return (xe > ye) != ((x.w[BID_HIGH_128W] >> 63) != 0);
}

// Whether the number of smaller magnitude is x.
static bool minMagIsX(BID_UINT128 x, BID_UINT128 y) {
    _IDEC_flags none = 0;
    if (!d128bid_quiet_equal(ABS(x), ABS(y), &none)) {
        return d128bid_quiet_less(ABS(x), ABS(y), &none);
    }
    if (bid_isZero(x)) {
        return true;
    }
    if (bid_isInf(x) || ((((x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W]) >> 49) & 0x3fff) == 0)) {
        return (x.w[BID_HIGH_128W] >> 63) != 0;
    }
    return (y.w[BID_HIGH_128W] >> 63) == 0;
}

static PRIM_NOINLINE BID_UINT128 minMaxRest(BID_UINT128 x, BID_UINT128 y, bool max, bool mag, _IDEC_flags *pfpsf) {
    x = bid_canonical(x);
    y = bid_canonical(y);
    if (bid_isNaN(x) || bid_isNaN(y)) {
        // A quiet NaN gives way to a number; a signaling one does not.
        if (bid_isNaN(x) && !bid_isSNaN(x) && !bid_isNaN(y)) {
            return y;
        }
        if (bid_isNaN(y) && !bid_isSNaN(y) && !bid_isNaN(x)) {
            return x;
        }
        return bid_quiet2(x, y, pfpsf);
    }
    bool takeX = (mag) ? minMagIsX(x, y) : minIsX(x, y);
    if (max && (mag || !bid_isZero(x) || !bid_isZero(y))) {
        takeX = !takeX;
    }
    return (takeX) ? x : y;
}

// One compare decides, for all but special and large values. minMaxRest has the same rules
// for equal values.
PRIM_ALWAYS_INLINE BID_UINT128 minMax(BID_UINT128 x, BID_UINT128 y, bool max, bool mag, _IDEC_flags *pfpsf) {
    if (!bid_plain(x) || !bid_plain(y)) {
        return minMaxRest(x, y, max, mag, pfpsf);
    }
    int c = (mag) ? bid_compareFinite(ABS(x), ABS(y)) : bid_compareFinite(x, y);
    if (c != CMP754_EQ) {
        return ((c == CMP754_LT) != max) ? x : y;
    }
    bool xNeg = (x.w[BID_HIGH_128W] >> 63) != 0, yNeg = (y.w[BID_HIGH_128W] >> 63) != 0;
    uint64_t xe = (x.w[BID_HIGH_128W] >> 49) & 0x3fff, ye = (y.w[BID_HIGH_128W] >> 49) & 0x3fff;
    bool takeX = true;
    if ((x.w[BID_LOW_128W] | (x.w[BID_HIGH_128W] & BID_HI49)) == 0) {
        return (max && mag) ? y : x;
    }
    if (mag) {
        takeX = (xe == ye) ? xNeg : !yNeg;
    } else if (xe != ye) {
        takeX = (xe > ye) != xNeg;
    }
    return (takeX != max) ? x : y;
}

BID_UINT128 d128bid_minnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, false, false, pfpsf);
}

BID_UINT128 d128bid_maxnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, true, false, pfpsf);
}

BID_UINT128 d128bid_minnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, false, true, pfpsf);
}

BID_UINT128 d128bid_maxnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, true, true, pfpsf);
}

// a * b modulo m, for a, b < 2^128, one of them below m.
static bid_u128 mulModulo(bid_u128 a, bid_u128 b, bid_u128 m) {
    U256 p = mul_256_128x128((int64_t)a, (int64_t)(a >> 64), (int64_t)b, (int64_t)(b >> 64));
    U128 d = {.dw0 = (int64_t)m, .dw1 = (int64_t)(m >> 64)};
    Quot128Rem128 qr = u256DivRem_128(p, d);
    return ((bid_u128)(uint64_t)qr.remDw1 << 64) | (uint64_t)qr.remDw0;
}

// 10^gap modulo m, for large gaps: five bits of gap at a time.
static PRIM_NOINLINE bid_u128 pow10Modulo(int gap, bid_u128 m) {
    int shift = 0;
    while ((gap >> shift) > 31) {
        shift += 5;
    }
    bid_u128 t = bid_ten(gap >> shift) % m;
    while (shift > 0) {
        shift -= 5;
        for (int i = 0; i < 5; i++) {
            t = mulModulo(t, t, m);
        }
        t = mulModulo(bid_ten((gap >> shift) & 31), t, m);
    }
    return t;
}

// (h:l) modulo d, for a normalized d, its reciprocal v, and h below d.
PRIM_ALWAYS_INLINE bid_u128 reduce(bid_u128 h, uint64_t l, bid_u128 d, uint64_t v) {
    Quot64Rem128 r = divRem_q64r128_192x128x64_v_mg((int64_t)(h >> 64), (int64_t)h, (int64_t)l, (int64_t)(d >> 64),
                                                    (int64_t)d, (int64_t)v);
    return ((bid_u128)(uint64_t)r.remDw1 << 64) | (uint64_t)r.remDw0;
}

// c * 10^gap modulo m; c is below 2^113, and m from 2 to below 2^118.
PRIM_ALWAYS_INLINE bid_u128 scaledModulo(bid_u128 c, int gap, bid_u128 m) {
    uint64_t m1 = (uint64_t)(m >> 64);
    if (m1 == 0) {
        c = ((c >> 64) == 0) ? (uint64_t)c % (uint64_t)m : c % m;
    }
    if ((c == 0) || ((gap == 0) && (c < m))) {
        return c;
    }
    if (gap > 190) {
        return mulModulo(c, pow10Modulo(gap, m), m);
    }
    // One reciprocal, and then 19 digits at a time, all shifted left by s.
    int s = (m1 != 0) ? clz_int_64((int64_t)m1) : 64 + clz_int_64((int64_t)m);
    bid_u128 d = m << s;
    uint64_t v = vReciprocal_64_128_mgNewton((uint64_t)(d >> 64), (uint64_t)d);
    if (c >= m) { // m has two words, so s is below 64, and at least 10
        bid_u128 low = c << s;
        c = reduce(((bid_u128)(uint64_t)(c >> (128 - s)) << 64) | (uint64_t)(low >> 64), (uint64_t)low, d, v);
    } else {
        c <<= s;
    }
    for (; gap > 0; gap -= 19) {
        uint64_t t = p10lo((gap < 19) ? gap : 19);
        bid_u128 low = (bid_u128)(uint64_t)c * t;
        bid_u128 high = (bid_u128)(uint64_t)(c >> 64) * t + (uint64_t)(low >> 64);
        c = reduce(high, (uint64_t)low, d, v);
    }
    return c >> s;
}

// x - n * y, always exact: n is x / y toward zero or, if near, to the nearest integer,
// ties to even.
PRIM_ALWAYS_INLINE BID_UINT128 remainder(BID_UINT128 x, BID_UINT128 y, bool near, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) {
        if (bid_isNaN(x) || bid_isNaN(y)) {
            return bid_quiet2(x, y, pfpsf);
        }
        x = bid_canonical(x);
        y = bid_canonical(y);
        if (bid_isInf(x)) {
            return bid_invalid(pfpsf);
        }
        if (bid_isInf(y)) {
            return x;
        }
    }
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_BIT;
    bid_u128 a = bid_coeff(x), b = bid_coeff(y);
    int xe = (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff), ye = (int)((y.w[BID_HIGH_128W] >> 49) & 0x3fff);
    int e = (xe < ye) ? xe : ye;
    if (b == 0) {
        return bid_invalid(pfpsf);
    }
    if (a == 0) {
        return bid_pack(sign, e, 0);
    }
    // x below a tenth of y, so also below half.
    if ((ye > xe) && (xe + bid_digits(a) + 1 < ye + bid_digits(b))) {
        return x;
    }
    if (ye > e) {
        b *= bid_ten(ye - e); // below 10^35
    }
    // Modulo 2 b, which also tells whether the quotient is odd.
    bid_u128 r = scaledModulo(a, xe - e, 2 * b);
    bool odd = r >= b;
    r -= odd ? b : 0;
    if (near && ((2 * r > b) || ((2 * r == b) && odd))) {
        r = b - r;
        sign ^= SIGN_BIT;
    }
    return bid_pack(sign, e, r);
}

BID_UINT128 d128bid_rem(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) { return remainder(x, y, true, pfpsf); }
BID_UINT128 d128bid_fmod(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) { return remainder(x, y, false, pfpsf); }

// x - y if x > y or either is a NaN, and +0 otherwise.
BID_UINT128 d128bid_fdim(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    _IDEC_flags none = 0;
    if (!bid_isNaN(x) && !bid_isNaN(y) && !d128bid_quiet_greater(x, y, &none)) {
        BID_UINT128 zero = BID128_INIT_LOW_HIGH(0, 0x3040000000000000u);
        return zero;
    }
    return d128bid_sub(x, y, rnd_mode, pfpsf);
}

// Both parts get x's sign. The fraction of an infinity is a zero with the top exponent.
BID_UINT128 d128bid_modf(BID_UINT128 x, BID_UINT128 *pint, _IDEC_flags *pfpsf) {
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_BIT;
    BID_UINT128 whole = d128bid_round_integral_zero(x, pfpsf);
    BID_UINT128 part = BID128_INIT_LOW_HIGH(0, 0x5ffe000000000000u);
    if ((x.w[BID_HIGH_128W] & 0x7c00000000000000u) != 0x7800000000000000u) {
        part = d128bid_sub(x, whole, 0, pfpsf);
    }
    whole.w[BID_HIGH_128W] |= sign;
    part.w[BID_HIGH_128W] |= sign;
    *pint = whole;
    return part;
}
