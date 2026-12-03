// SPDX-License-Identifier: MIT
// pow. Correctly rounded, where libbid's is not always. Zeros, infinities and NaNs give
// what libbid gives.
#include "bid_kernel.h"

#include "D128ArithCompare.h"
#include "D128NonComputational.h"
#include "D128Pow.h"
#include "D128ToIntegral.h"

static D128 powSpecial(D128 x, D128 y, Context *ctx) {
    if (d128_isZER(x) && d128_isFNZ(y) && !d128_signFlag(y)) {
        // A zero with exponent 0, negative if x is and y is an odd integer.
        D128 whole = d128_roundToIntegralTowardZero(y);
        bool isOdd = d128_isEqual(whole, y) && d128_qExp(whole) == 0 && (d128_u128(whole).dw0 & 1) != 0;
        return d128_zero(d128_signFlag(x) && isOdd, 0);
    }
    if (d128_isSNAN(y) && d128_isEqual(x, d128_fromInt64(1))) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
        return d128_fromInt64(1);
    }
    return d128_pow_ctx(x, y, ctx);
}

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = powSpecial(bid_toEngine(x), bid_toEngine(y), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}
