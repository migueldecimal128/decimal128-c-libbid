// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Rounding to an integer.
#include "bid_kernel.h"

// The general body: the specials, and coefficients of two words.
PRIM_NOINLINE static BID_UINT128 integralGeneral(BID_UINT128 x, Round round, bool signalInexact, _IDEC_flags *pfpsf) {
    if (!bid_admit(x)) {
        if (bid_isNaN(x)) {
            return bid_quiet(x, pfpsf);
        }
        x = bid_canonical(x);
    }
    int expon = (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff) - 6176;
    if (bid_isInf(x) || (expon >= 0)) {
        return x;
    }
    uint64_t sign = x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN;
    bool inexact;
    bid_u128 q = bid_dropDigits(bid_coeff(x), -expon, sign != 0, round, &inexact);
    *pfpsf |= (signalInexact && inexact) ? BID_INEXACT : 0;
    return bid_pack(sign, 6176, q);
}

// The one-word entry (decimal128-c's roundToIntegralDirect): x finite with a coefficient
// below 2^64. With k fraction digits, k <= 19 divides by 10^k with one reciprocal
// multiply; past 19 the coefficient is below half of 10^k, so the quotient is 0 and only
// the directed roundings can make it 1. An integral x is returned unchanged.
PRIM_ALWAYS_INLINE BID_UINT128 integral(BID_UINT128 x, Round round, bool signalInexact, _IDEC_flags *pfpsf) {
    uint64_t xh = x.w[BID_HIGH_128W];
    if (((xh & BID_HI49) != 0) || (bid_special(xh) != 0)) {
        return integralGeneral(x, round, signalInexact, pfpsf);
    }
    int expon = (int)((xh >> 49) & 0x3fff) - 6176;
    if (expon >= 0) {
        return x;
    }
    int k = -expon;
    uint64_t sign = xh & (uint64_t)BID_SIGN, c = x.w[BID_LOW_128W], q = 0, r = c;
    bool above = false, tie = false;
    if (k <= 19) {
        uint64_t d = p10lo(k), lo;
        q = mul64(c >> k, recip5_64_m(k), &lo) >> recip5_64_s(k);
        r = c - q * d;
        above = r > (d >> 1);
        tie = r == (d >> 1);
    }
    bool up;
    switch (round) {
    case ROUND_TIES_TO_EVEN:    up = above || (tie && ((q & 1) != 0)); break;
    case ROUND_TIES_TO_AWAY:    up = above || tie; break;
    case ROUND_TOWARD_POSITIVE: up = (r != 0) && (sign == 0); break;
    case ROUND_TOWARD_NEGATIVE: up = (r != 0) && (sign != 0); break;
    case ROUND_TOWARD_ZERO:     up = false; break;
    default:                    return integralGeneral(x, round, signalInexact, pfpsf);
    }
    *pfpsf |= (signalInexact && (r != 0)) ? BID_INEXACT : 0;
    return bid_pack(sign, 6176, (bid_u128)(q + up));
}

#define ROUND_MODE(name, signalInexact)                                                    \
    BID_UINT128 name(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);             \
    BID_UINT128 name(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {            \
        return integral(x, shim_round(rnd_mode), signalInexact, pfpsf);                    \
    }

#define FIXED(name, round)                                                                 \
    BID_UINT128 name(BID_UINT128 x, _IDEC_flags *pfpsf);                                   \
    BID_UINT128 name(BID_UINT128 x, _IDEC_flags *pfpsf) { return integral(x, round, false, pfpsf); }

ROUND_MODE(d128bid_round_integral_exact, true)
ROUND_MODE(d128bid_nearbyint, false)
FIXED(d128bid_round_integral_nearest_even, ROUND_TIES_TO_EVEN)
FIXED(d128bid_round_integral_nearest_away, ROUND_TIES_TO_AWAY)
FIXED(d128bid_round_integral_negative, ROUND_TOWARD_NEGATIVE)
FIXED(d128bid_round_integral_positive, ROUND_TOWARD_POSITIVE)
FIXED(d128bid_round_integral_zero, ROUND_TOWARD_ZERO)
