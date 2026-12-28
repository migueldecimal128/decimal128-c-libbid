// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "bid_wide.h"

#include "bid_arith.h"

#include <math.h>

#include "bid_wide_tables.h"

BID_UINT128 d128bid_wide_result(bool neg, u128 z, int e, Residue residue, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return bid_finish128(neg, e, z, residue, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_nudge(bool neg, u128 c, int q, bool above, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int pad = 34 - bid_digits(c);
    c *= bid_ten(pad);
    q -= pad;
    if (above) return d128bid_wide_result(neg, c, q, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    if (c == ten33()) {
        c = 10 * ten33();
        q--;
    }
    return d128bid_wide_result(neg, c - 1, q, RESIDUE_GT_HALF, rnd_mode, pfpsf);
}

#define BN 6
#include "bid_wide_impl.h"
#undef BN
#define BN 12
#include "bid_wide_impl.h"

// Not reached: 12 words take the result as it is, and it is never 0.
static BID_UINT128 undecided(_IDEC_flags *pfpsf) {
    *pfpsf |= 1;
    BID_UINT128 r = BID128_INIT_LOW_HIGH(0, UINT64_C(0x7c00000000000000));
    return r;
}

BID_UINT128 d128bid_wide_gamma(bool log, bool xneg, u128 c, int q, u128 fracC, int fracQ, bool odd,
                               _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (gamma_w6(log, xneg, c, q, fracC, fracQ, odd, rnd_mode, pfpsf, &r)) return r;
    if (gamma_w12(log, xneg, c, q, fracC, fracQ, odd, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_erf(bool complement, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (erfs_w6(complement, xneg, c, q, rnd_mode, pfpsf, &r)) return r;
    if (erfs_w12(complement, xneg, c, q, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_trig(WideTrig fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (trig_w6(fn, xneg, c, q, rnd_mode, pfpsf, &r)) return r;
    if (trig_w12(fn, xneg, c, q, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_angle(WideArc fn, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, _IDEC_round rnd_mode,
                               _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (angle_w6(fn, neg, left, yc, yq, xc, xq, rnd_mode, pfpsf, &r)) return r;
    if (angle_w12(fn, neg, left, yc, yq, xc, xq, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_hyper(WideHyper fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (hyper_w6(fn, neg, c, q, rnd_mode, pfpsf, &r)) return r;
    if (hyper_w12(fn, neg, c, q, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_pow(bool resultNeg, u128 c, int q, bool yneg, u128 yc, int yq, _IDEC_round rnd_mode,
                             _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (pow_w6(resultNeg, c, q, yneg, yc, yq, rnd_mode, pfpsf, &r)) return r;
    if (pow_w12(resultNeg, c, q, yneg, yc, yq, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_exp(FixedFn fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (power_w6(fn, neg, c, q, rnd_mode, pfpsf, &r)) return r;
    if (power_w12(fn, neg, c, q, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}
