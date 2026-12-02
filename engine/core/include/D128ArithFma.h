// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHFMA_H
#define DECIMAL128C_CORE_D128ARITHFMA_H

#include "Context.h"
#include "D128.h"
#include "Round.h"

// Fused multiply-add: x * y + a with a single rounding (IEEE 754-2019).
// `d128_fma_rnd_ctxnull` is the general body; the `_tte`, `_rnd` and `_ctx` forms are
// thin specializations. The fast path (product fits in 128 bits, exponent in range, a
// finite) makes the product an exact D128 and reuses add. The slow path keeps the
// product as a wide U256, widens a to U256, aligns, adds and finalizes once, so the
// whole fma rounds exactly once.

// `d128_fma_rnd_ctxnull` is the general body; the `_tte` (bare), `_rnd`,
// and `_ctx` forms are thin specializations.
D128 d128_fma_rnd_ctxnull(D128 x, D128 y, D128 a, Round rounding, Context *ctxnull);
D128 d128_fma_tte(D128 x, D128 y, D128 a);
D128 d128_fma_rnd(D128 x, D128 y, D128 a, Round rnd);
D128 d128_fma_ctx(D128 x, D128 y, D128 a, Context *ctx);

#endif
