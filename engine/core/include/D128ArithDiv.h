// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHDIV_H
#define DECIMAL128C_CORE_D128ARITHDIV_H

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754 divide, divideInteger, and remainderTrunc / remainderNear.
// `d128_divide_rnd_ctxnull` is the general divide body; the `_tte`, `_rnd` and `_ctx`
// forms fold in rounding/context. divideInteger and the remainders never round: the
// result is exact or NaN.

D128 d128_divide_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_divide_tte(D128 x, D128 y);
D128 d128_divide_rnd(D128 x, D128 y, Round rnd);
D128 d128_divide_ctx(D128 x, D128 y, Context *ctx);

// divideInteger never rounds -- `trunc(x/y)` is exact (or NaN/Inf), so there
// is no `_rnd`/`_tte` rung. `_ctxnull` is the general body; `_ctx` forwards
// with a flag sink, and the bare form forwards with none. Mirrors remainder.
D128 d128_divideInteger(D128 x, D128 y);
D128 d128_divideInteger_ctx(D128 x, D128 y, Context *ctx);
D128 d128_divideInteger_ctxnull(D128 x, D128 y, Context *ctxnull);

D128 d128_remainderTrunc(D128 x, D128 y);
D128 d128_remainderTrunc_ctx(D128 x, D128 y, Context *ctx);
D128 d128_remainderTrunc_ctxnull(D128 x, D128 y, Context *ctxnull);

D128 d128_remainderNear(D128 x, D128 y);
D128 d128_remainderNear_ctx(D128 x, D128 y, Context *ctx);
D128 d128_remainderNear_ctxnull(D128 x, D128 y, Context *ctxnull);

#endif
