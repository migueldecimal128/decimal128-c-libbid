// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_ARITH_H
#define DECIMAL128_C_LIBBID_ARITH_H

// Arithmetic on the stored BID words, for what the fast kernels do not take: every
// rounding mode, and every special value.

#include "bid_kernel.h"

#include "Residue.h"
#include "U256.h"

// (c + the residue) * 10^e, rounded to a BID value, with every flag. When the residue is
// not exact, c has at least 34 digits or e is below -6176.
BID_UINT128 d128bid_finish(bool neg, int e, U256 c, Residue residue, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

PRIM_ALWAYS_INLINE BID_UINT128 bid_finish128(bool neg, int e, bid_u128 c, Residue residue, _IDEC_round rnd_mode,
                                             _IDEC_flags *pfpsf) {
    U256 w = {.dw0 = (int64_t)c, .dw1 = (int64_t)(c >> 64), .dw2 = 0, .dw3 = 0};
    return d128bid_finish(neg, e, w, residue, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_addGeneral(BID_UINT128 x, BID_UINT128 y, bool isSub, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_mulGeneral(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_divGeneral(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_fmaGeneral(BID_UINT128 x, BID_UINT128 y, BID_UINT128 a, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#endif
