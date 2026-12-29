// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Functions that read or change the exponent, or step to a neighboring value.
#include "bid_kernel.h"

#include <limits.h>
#include <stddef.h>

int d128bid_quiet_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
int d128bid_quiet_less(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

#define SIGN_BIT 0x8000000000000000u
#define SPECIAL 0x7800000000000000u
#define STEERING 0x6000000000000000u

static int biasedExponent(uint64_t hi) {
    return (int)(((hi & STEERING) == STEERING) ? ((hi >> 47) & 0x3fff) : ((hi >> 49) & 0x3fff));
}

static bool isSpecial(uint64_t hi) { return (hi & SPECIAL) == SPECIAL; }

BID_UINT128 d128bid_quantize(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_scalbnRest(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_scalbln(BID_UINT128 x, long n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
int d128bid_ilogb(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_logb(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_frexp(BID_UINT128 x, int *exp);
BID_UINT128 d128bid_nextup(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_nextdown(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_nextafter(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_nexttoward(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

// The general body: the specials, coefficients of two words, and changes of quantum
// past 19 digits.
PRIM_NOINLINE static BID_UINT128 quantizeGeneral(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) {
        if (bid_isNaN(x) || bid_isNaN(y)) {
            return bid_quiet2(x, y, pfpsf);
        }
        x = bid_canonical(x);
        y = bid_canonical(y);
        if (bid_isInf(x) || bid_isInf(y)) {
            return (bid_isInf(x) && bid_isInf(y)) ? x : bid_invalid(pfpsf);
        }
    }
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_BIT;
    int target = biasedExponent(y.w[BID_HIGH_128W]);
    int gap = biasedExponent(x.w[BID_HIGH_128W]) - target;
    bid_u128 c = bid_coeff(x);
    if (gap < 0) {
        bool inexact;
        c = bid_dropDigits(&inexact, c, -gap, sign != 0, shim_round(rnd_mode));
        *pfpsf |= inexact ? BID_INEXACT : 0;
    } else if ((gap > 0) && (c != 0)) {
        if ((gap > 33) || (bid_digits(c) + gap > 34)) {
            return bid_invalid(pfpsf);
        }
        c *= bid_ten(gap);
    }
    return bid_pack(sign, target, c);
}

// The one-word entry (decimal128-c's inline quantize): x and y finite, x's coefficient
// below 2^64, and a change of quantum of at most 19 digits. To a coarser quantum the
// coefficient is divided by 10^k with one reciprocal multiply and rounded; to a finer one
// it is multiplied by 10^k when the product stays below 2^112, so below 10^34. A finite y
// whose coefficient is not canonical has its exponent in the same place, and only its
// exponent is read. Everything else goes to quantizeGeneral.
BID_UINT128 d128bid_quantize(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t xh = x.w[BID_HIGH_128W], yh = y.w[BID_HIGH_128W];
    if (((xh & BID_HI49) == 0) && ((bid_special(xh) | bid_special(yh)) == 0)) {
        int target = (int)((yh >> 49) & 0x3fff);
        int gap = (int)((xh >> 49) & 0x3fff) - target;
        uint64_t sign = xh & SIGN_BIT, c = x.w[BID_LOW_128W];
        if ((gap < 0) && (gap >= -19)) {
            int k = -gap;
            uint64_t d = p10lo(k), lo;
            uint64_t q = mul64(&lo, c >> k, recip5_64_m(k)) >> recip5_64_s(k);
            uint64_t r = c - q * d, half = d >> 1;
            bool up;
            switch (shim_round(rnd_mode)) {
            case ROUND_TIES_TO_EVEN:    up = (r > half) || ((r == half) && ((q & 1) != 0)); break;
            case ROUND_TIES_TO_AWAY:    up = r >= half; break;
            case ROUND_TOWARD_POSITIVE: up = (r != 0) && (sign == 0); break;
            case ROUND_TOWARD_NEGATIVE: up = (r != 0) && (sign != 0); break;
            default:                    up = false; break;
            }
            *pfpsf |= (r != 0) ? BID_INEXACT : 0;
            return bid_pack(sign, target, (bid_u128)(q + up)); // q + up <= (2^64 - 1) / 10 + 1
        }
        if ((gap >= 0) && (gap <= 19)) {
            bid_u128 p = (bid_u128)c * p10lo(gap);
            if ((uint64_t)(p >> 112) == 0) {
                return bid_pack(sign, target, p);
            }
        }
    }
    return quantizeGeneral(x, y, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_scalbnRest(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const int maxExpon = 12287;
    if (bid_isNaN(x)) {
        return bid_quiet(x, pfpsf);
    }
    x = bid_canonical(x);
    if (bid_isInf(x)) {
        return x;
    }
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_BIT;
    int64_t expon = (int64_t)biasedExponent(x.w[BID_HIGH_128W]) + n;
    unsigned __int128 coeff = ((unsigned __int128)(x.w[BID_HIGH_128W] & 0x0001ffffffffffffu) << 64) | x.w[BID_LOW_128W];
    if (coeff == 0) {
        expon = (expon < 0) ? 0 : (expon > maxExpon) ? maxExpon : expon;
    } else if (expon > maxExpon) {
        // Pad with zeros while there is room. libbid stops one digit early just below
        // 10^33, and overflows (LIBBID_QUIRKS.md, D7).
        while (coeff < bid_ten(33) && expon > maxExpon) {
            coeff *= 10;
            expon--;
        }
        if (expon > maxExpon) {
            expon = INT_MAX;
        }
    }
    return d128bid_getBid128(sign, (int)expon, coeff, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_scalbln(BID_UINT128 x, long n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int n1 = (n > INT_MAX) ? INT_MAX : (n < INT_MIN) ? INT_MIN : (int)n;
    return d128bid_scalbnRest(x, n1, rnd_mode, pfpsf);
}

int d128bid_ilogb(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || (bid_coeff(x) == 0)) {
        *pfpsf |= BID_INVALID;
        return bid_isInf(x) ? INT_MAX : INT_MIN;
    }
    return bid_qExp(x) + bid_digits(bid_coeff(x)) - 1;
}

BID_UINT128 d128bid_logb(BID_UINT128 x, _IDEC_flags *pfpsf) {
    BID_UINT128 inf = BID128_INIT_LOW_HIGH(0, BID_INF_HI);
    if (bid_isNaN(x)) {
        return bid_quiet(x, pfpsf);
    }
    if (bid_isInf(x)) {
        return inf;
    }
    if (bid_isZero(x)) {
        *pfpsf |= 0x04; // divide by zero
        inf.w[BID_HIGH_128W] |= SIGN_BIT;
        return inf;
    }
    int e = bid_qExp(x) + bid_digits(bid_coeff(x)) - 1;
    return bid_pack((e < 0) ? SIGN_BIT : 0, 6176, (bid_u128)((e < 0) ? -e : e));
}

BID_UINT128 d128bid_frexp(BID_UINT128 x, int *exp) {
    uint64_t hi = x.w[BID_HIGH_128W];
    *exp = 0;
    if (isSpecial(hi)) {
        // Returned as it came, except that a signaling NaN is made quiet.
        if ((hi & 0x7e00000000000000u) == 0x7e00000000000000u) {
            x.w[BID_HIGH_128W] = hi & 0xfdffffffffffffffu;
        }
        return x;
    }
    if (bid_isZero(x)) {
        BID_UINT128 res = BID128_INIT_LOW_HIGH(0, (hi & SIGN_BIT) | ((uint64_t)biasedExponent(hi) << 49));
        return res;
    }
    int digits = bid_digits(bid_coeff(x));
    *exp = biasedExponent(hi) - 6176 + digits;
    BID_UINT128 res = BID128_INIT_LOW_HIGH(x.w[BID_LOW_128W], (hi & 0x8001ffffffffffffu) | ((uint64_t)(6176 - digits) << 49));
    return res;
}

// The neighbor of a canonical x that is not a NaN.
PRIM_ALWAYS_INLINE BID_UINT128 step(BID_UINT128 x, bool up) {
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_BIT;
    bool toZero = (sign != 0) == up;
    if (bid_isInf(x)) {
        return (toZero) ? bid_pack(sign, 12287, bid_ten(34) - 1) : x;
    }
    bid_u128 c = bid_coeff(x);
    if (c == 0) {
        return bid_pack((up) ? 0 : SIGN_BIT, 0, 1);
    }
    // At 34 digits, or at the smallest exponent.
    int e = biasedExponent(x.w[BID_HIGH_128W]);
    int room = 34 - bid_digits(c);
    room = (room < e) ? room : e;
    c *= bid_ten(room);
    e -= room;
    if (toZero) {
        if ((c == bid_ten(33)) && (e > 0)) {
            c = bid_ten(34);
            e--;
        }
        return bid_pack(sign, e, c - 1);
    }
    c++;
    if (c == bid_ten(34)) {
        c = bid_ten(33);
        e++;
        if (e > 12287) {
            BID_UINT128 inf = BID128_INIT_LOW_HIGH(0, sign | BID_INF_HI);
            return inf;
        }
    }
    return bid_pack(sign, e, c);
}

static BID_UINT128 next(BID_UINT128 x, bool up, _IDEC_flags *pfpsf) {
    return bid_isNaN(x) ? bid_quiet(x, pfpsf) : step(bid_canonical(x), up);
}

BID_UINT128 d128bid_nextup(BID_UINT128 x, _IDEC_flags *pfpsf) { return next(x, true, pfpsf); }
BID_UINT128 d128bid_nextdown(BID_UINT128 x, _IDEC_flags *pfpsf) { return next(x, false, pfpsf); }

BID_UINT128 d128bid_nextafter(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        return bid_quiet2(x, y, pfpsf);
    }
    x = bid_canonical(x);
    BID_UINT128 r = x;
    _IDEC_flags none = 0;
    bool equal = d128bid_quiet_equal(x, y, &none);
    if (equal) {
        r.w[BID_HIGH_128W] = (r.w[BID_HIGH_128W] & ~SIGN_BIT) | (y.w[BID_HIGH_128W] & SIGN_BIT);
    } else {
        r = step(x, d128bid_quiet_less(x, y, &none));
    }
    if (!bid_isInf(x) && bid_isInf(r)) {
        *pfpsf |= 0x28; // overflow, inexact
    }
    if (!equal && !bid_isInf(r) && (biasedExponent(r.w[BID_HIGH_128W]) == 0) && (bid_coeff(r) < bid_ten(33))) {
        *pfpsf |= 0x30; // underflow, inexact
    }
    return r;
}

BID_UINT128 d128bid_nexttoward(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return d128bid_nextafter(x, y, pfpsf);
}
