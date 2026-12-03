// SPDX-License-Identifier: MIT
// The arithmetic that the engine's math functions use. A D128 is a canonical BID value.
#include "bid_kernel.h"

#include "D128Arith.h"

#include <stddef.h>

BID_UINT128 d128bid_mul(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_div(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

static BID_UINT128 bits(D128 x) { return bid_make(x.bidLo64, x.bidHi64); }

static _IDEC_round code(Round round) {
    static const unsigned char map[5] = {0, 4, 3, 2, 1};
    return map[round];
}

static D128 done(BID_UINT128 r, _IDEC_flags f, Context *ctxnull) {
    if (ctxnull != NULL) {
        if (f & 0x01) flags_set(ctxnull->flags, EXC754_INVALID_OPERATION);
        if (f & 0x04) flags_set(ctxnull->flags, EXC754_DIVISION_BY_ZERO);
        if (f & 0x08) flags_set(ctxnull->flags, EXC754_OVERFLOW);
        if (f & 0x10) flags_set(ctxnull->flags, EXC754_UNDERFLOW);
        if (f & 0x20) flags_set(ctxnull->flags, EXC754_INEXACT);
    }
    return d128_make((int64_t)r.w[0], (int64_t)r.w[1]);
}

D128 d128_square_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    _IDEC_flags f = 0;
    return done(d128bid_mul(bits(x), bits(x), code(rounding), &f), f, ctxnull);
}

D128 d128_divide_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    _IDEC_flags f = 0;
    return done(d128bid_div(bits(x), bits(y), code(rounding), &f), f, ctxnull);
}

D128 d128_sqrt_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    _IDEC_flags f = 0;
    return done(d128bid_sqrt(bits(x), code(rounding), &f), f, ctxnull);
}

D128 d128_sqrt_tte(D128 x) { return d128_sqrt_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
