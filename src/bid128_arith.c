// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

#include "D128ArithAdd.h"
#include "D128ArithDiv.h"
#include "D128ArithFma.h"
#include "D128ArithMul.h"
#include "D128ArithSub.h"
#include "D128Sqrt.h"

#define BINARY(name, op)                                                                                        \
    BID_UINT128 name(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);                   \
    BID_UINT128 name(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {                  \
        Flags flags = flags_make();                                                                             \
        Context ctx = context_make(shim_round(rnd_mode), &flags);                                               \
        D128 r = op(shim_decode(x), shim_decode(y), &ctx);                                                      \
        *pfpsf |= shim_flags(flags);                                                                            \
        return shim_encode(r);                                                                                  \
    }

BINARY(d128bid_add, d128_add_ctx)
BINARY(d128bid_sub, d128_subtract_ctx)
BINARY(d128bid_mul, d128_multiply_ctx)
BINARY(d128bid_div, d128_divide_ctx)

BID_UINT128 d128bid_fma(BID_UINT128 x, BID_UINT128 y, BID_UINT128 z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_fma(BID_UINT128 x, BID_UINT128 y, BID_UINT128 z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_fma_ctx(shim_decode(x), shim_decode(y), shim_decode(z), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_sqrt_ctx(shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}
