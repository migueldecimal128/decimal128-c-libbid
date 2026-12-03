// SPDX-License-Identifier: MIT
// Correctly rounded, where libbid's are not always. Zeros, infinities and NaNs give
// what libbid gives.
#include "bid_kernel.h"

#include "D128ArithCompare.h"
#include "D128Exp.h"
#include "D128Log.h"
#include "D128LogP1ExpM1.h"
#include "D128NonComputational.h"
#include "D128Pow.h"
#include "D128Rootn.h"
#include "D128ToIntegral.h"

#define UNARY(name, op)                                                                    \
    BID_UINT128 name(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);             \
    BID_UINT128 name(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {            \
        Flags flags = flags_make();                                                        \
        Context ctx = context_make(shim_round(rnd_mode), &flags);                          \
        D128 r = op(bid_toEngine(x), &ctx);                                                 \
        *pfpsf |= shim_flags(flags);                                                       \
        return bid_ofEngine(r);                                                             \
    }

static D128 exp10Special(D128 x, Context *ctx) {
    if (d128_isINF(x) && d128_signFlag(x)) {
        return d128_zero(false, -6176);
    }
    return d128_exp10_ctx(x, ctx);
}

static D128 cbrtSpecial(D128 x, Context *ctx) {
    if (d128_isZER(x)) {
        return d128_zero(d128_signFlag(x), -6176);
    }
    return d128_rootn_ctx(x, 3, ctx);
}

static D128 log1pSpecial(D128 x, Context *ctx) {
    if (d128_isZER(x)) {
        // As libbid, which computes x * -x + x: -0 when rounding down.
        int32_t q = (d128_qExp(x) < 0) ? 2 * d128_qExp(x) : d128_qExp(x);
        return d128_zero(d128_signFlag(x) || (ctx->round == ROUND_TOWARD_NEGATIVE), q);
    }
    return d128_lnp1_ctx(x, ctx);
}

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

UNARY(d128bid_exp10, exp10Special)
UNARY(d128bid_expm1, d128_expm1_ctx)
UNARY(d128bid_log10, d128_log10_ctx)
UNARY(d128bid_log1p, log1pSpecial)
UNARY(d128bid_cbrt, cbrtSpecial)

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = powSpecial(bid_toEngine(x), bid_toEngine(y), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}
