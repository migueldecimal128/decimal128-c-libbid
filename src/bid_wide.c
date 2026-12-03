// SPDX-License-Identifier: MIT
#include "bid_wide.h"

#include <math.h>

#include "bid_wide_tables.h"

BID_UINT128 d128bid_wide_result(bool neg, u128 z, int e, Residue residue, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    U128 c = {.dw0 = (int64_t)z, .dw1 = (int64_t)(z >> 64)};
    D128 r = finalize_128_ctxnull(neg, e, c, residue, ctx.round, &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

#define BN 6
#include "bid_wide_impl.h"
#undef BN
#define BN 12
#include "bid_wide_impl.h"

// Not reached: 12 words take the result as it is, and it is never 0.
static BID_UINT128 undecided(_IDEC_flags *pfpsf) {
    *pfpsf |= 1;
    BID_UINT128 r = {{0, UINT64_C(0x7c00000000000000)}};
    return r;
}

BID_UINT128 d128bid_wide_gamma(bool log, bool xneg, u128 c, int q, u128 fracC, int fracQ, bool odd,
                               _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (gamma_6(log, xneg, c, q, fracC, fracQ, odd, rnd_mode, pfpsf, &r)) return r;
    if (gamma_12(log, xneg, c, q, fracC, fracQ, odd, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}

BID_UINT128 d128bid_wide_erf(bool complement, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 r;
    if (erfs_6(complement, xneg, c, q, rnd_mode, pfpsf, &r)) return r;
    if (erfs_12(complement, xneg, c, q, rnd_mode, pfpsf, &r)) return r;
    return undecided(pfpsf);
}
