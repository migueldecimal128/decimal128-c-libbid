// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_BARRETTSTEP_H
#define DECIMAL128C_PRIMITIVE_BARRETTSTEP_H

// Single Barrett-reduction step for a 64-bit dividend chunk (D10).

#include <stdint.h>

#include "Quot64Rem64.h"
#include "Tier0.h" // umulHi_64_64x64

// Single Barrett-reduction step for a 64-bit dividend chunk (D10).
//
// Given dividend `dw`, denominator `denom`, and precomputed reciprocal
// `mu = floor(2^64 / denom)`, returns `(q, r)` with `dw = q * denom + r`
// and `0 <= r < denom`.
//
// `qHat = (dw * mu) >> 64` is never above the true quotient and at most 1
// below it, so a single conditional subtract corrects `q` and `r` exactly.
// Requires `dw < 2^64` and a `mu`/`denom` pair satisfying the contract
// above (e.g. a tabulated `5^k` denominator); a wider dividend could need
// more than one correction.
static inline Quot64Rem64 divRem_q64r64_64x64x64_mu_barrettStep(int64_t dw, int64_t denom,
                                                                int64_t mu) {
    uint64_t udw = (uint64_t)dw, udenom = (uint64_t)denom;
    uint64_t qHat = (uint64_t)umulHi_64_64x64(dw, mu);
    uint64_t rHat = udw - qHat * udenom;
    // rHat - udenom, with the borrow flag (portable: unsigned wraps, MSVC-safe).
    uint64_t rMinusDenom = rHat - udenom;
    int underflow = (rHat < udenom);
    uint64_t q = qHat + ((underflow) ? 0 : 1);
    uint64_t r = (underflow) ? rHat : rMinusDenom;
    Quot64Rem64 result = {.quotDw0 = (int64_t)q, .remDw0 = (int64_t)r};
    return result;
}

#endif
