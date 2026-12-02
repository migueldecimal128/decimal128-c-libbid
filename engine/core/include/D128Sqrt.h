// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128SQRT_H
#define DECIMAL128C_CORE_D128SQRT_H

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 5.4.1 squareRoot. The dispatch handles the special classes;
// the finite non-zero magnitude is computed by sqrtMagnitudeFnz_ctxnull as an exact
// integer square root in the unsigned-integer domain, which yields a correctly-rounded
// result for every input. An exact (perfect-square) result is then reduced toward the
// GDAS ideal exponent floor(Q/2).

D128 d128_sqrt_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
D128 d128_sqrt_tte(D128 x);
D128 d128_sqrt_rnd(D128 x, Round rnd);
D128 d128_sqrt_ctx(D128 x, Context *ctx);

#endif
