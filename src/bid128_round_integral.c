// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

#include "D128ToIntegral.h"

static BID_UINT128 integral(BID_UINT128 x, Round round, bool suppressInexact, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(round, &flags);
    D128 r = roundToIntegral128_ctxnull(shim_decode(x), round, &ctx, suppressInexact);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

#define ROUND_MODE(name, suppressInexact)                                                  \
    BID_UINT128 name(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);             \
    BID_UINT128 name(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {            \
        return integral(x, shim_round(rnd_mode), suppressInexact, pfpsf);                  \
    }

#define FIXED(name, round)                                                                 \
    BID_UINT128 name(BID_UINT128 x, _IDEC_flags *pfpsf);                                   \
    BID_UINT128 name(BID_UINT128 x, _IDEC_flags *pfpsf) { return integral(x, round, true, pfpsf); }

ROUND_MODE(__bid128_round_integral_exact, false)
ROUND_MODE(__bid128_nearbyint, true)
FIXED(__bid128_round_integral_nearest_even, ROUND_TIES_TO_EVEN)
FIXED(__bid128_round_integral_nearest_away, ROUND_TIES_TO_AWAY)
FIXED(__bid128_round_integral_negative, ROUND_TOWARD_NEGATIVE)
FIXED(__bid128_round_integral_positive, ROUND_TOWARD_POSITIVE)
FIXED(__bid128_round_integral_zero, ROUND_TOWARD_ZERO)
