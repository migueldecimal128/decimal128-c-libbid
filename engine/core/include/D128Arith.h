// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITH_H
#define DECIMAL128C_CORE_D128ARITH_H

// The arithmetic that the math functions use: the library's own (src/bid_engine.c).

#include "Context.h"
#include "D128.h"

D128 d128_square_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_divide_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
D128 d128_sqrt_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_sqrt_tte(D128 x);

#endif
