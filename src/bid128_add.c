// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

#include "D128ArithAdd.h"

BID_UINT128 __bid128_add(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 __bid128_add(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 sum = d128_add_ctx(shim_decode(x), shim_decode(y), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(sum);
}
