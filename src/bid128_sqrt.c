// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

#include "D128Sqrt.h"

BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_sqrt_ctx(shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}
