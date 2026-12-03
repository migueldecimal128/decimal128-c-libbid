// SPDX-License-Identifier: MIT
// Rounding to an integer.
#include "bid_kernel.h"

PRIM_ALWAYS_INLINE BID_UINT128 integral(BID_UINT128 x, Round round, bool signalInexact, _IDEC_flags *pfpsf) {
    if (!bid_admit(x)) {
        if (bid_isNaN(x)) {
            return bid_quiet(x, pfpsf);
        }
        x = bid_canonical(x);
    }
    int expon = (int)((x.w[1] >> 49) & 0x3fff) - 6176;
    if (bid_isInf(x) || (expon >= 0)) {
        return x;
    }
    uint64_t sign = x.w[1] & (uint64_t)BID_SIGN;
    bool inexact;
    bid_u128 q = bid_dropDigits(bid_coeff(x), -expon, sign != 0, round, &inexact);
    *pfpsf |= (signalInexact && inexact) ? BID_INEXACT : 0;
    return bid_pack(sign, 6176, q);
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
