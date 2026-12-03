// SPDX-License-Identifier: MIT
// sin, cos and tan: special and tiny values. The rest is in bid_wide_impl.h.
#include "bid_wide.h"

BID_UINT128 d128bid_sin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_cos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_tan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// c * 10^q, and less or more by a relative 10^-38 at most. c is nonzero.
static BID_UINT128 nudged(bool neg, u128 c, int q, bool more, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int k = 36 - bid_digits(c);
    u128 z = c;
    for (int i = 0; i < k; i++) z *= 10;
    return d128bid_wide_result(neg, more ? z : z - 1, q - k, more ? RESIDUE_LT_HALF : RESIDUE_GT_HALF, rnd_mode, pfpsf);
}

static BID_UINT128 trig(WideTrig fn, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    if (bid_isInf(x)) {
        *pfpsf |= BID_INVALID;
        return bid_make(0, (int64_t)BID_NAN_HI);
    }
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    uint64_t sign = x.w[1] & (uint64_t)BID_SIGN;
    int q = bid_qExp(x);
    if (c == 0) {
        if (fn == WIDE_SIN) return x;
        if (fn == WIDE_COS) return bid_pack(0, 6176, 1);
        return bid_pack(sign, (q - 40 < -6176) ? 0 : q - 40 + 6176, 0); // an exponent 40 lower, as libbid
    }
    // |x| below 10^-20: x - x^3/6, x + x^3/3, or 1 - x^2/2
    if (q + bid_digits(c) <= -20) {
        if (fn == WIDE_COS) return nudged(false, 1, 0, false, rnd_mode, pfpsf);
        return nudged(sign != 0, c, q, fn == WIDE_TAN, rnd_mode, pfpsf);
    }
    return d128bid_wide_trig(fn, sign != 0, c, q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_sin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(WIDE_SIN, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_cos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(WIDE_COS, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_tan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(WIDE_TAN, x, rnd_mode, pfpsf); }
