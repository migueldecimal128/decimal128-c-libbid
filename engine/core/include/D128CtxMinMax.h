// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128CTXMINMAX_H
#define DECIMAL128C_CORE_D128CTXMINMAX_H

#include "Context.h"
#include "D128.h"

// Context-aware IEEE 754-2019 Section 5.3.1 min/max. The quiet forms (d128_minimum,
// d128_maximum, ...) raise no flags. The _ctx forms add flag observability: they check
// the inputs before dispatching to the quiet form and record invalidOperation on ctx
// when either operand is a signaling NaN, then return the quiet form's result (a
// quieted NaN per IEEE).

D128 d128_minimum_ctx(D128 x, D128 y, Context *ctx);
D128 d128_maximum_ctx(D128 x, D128 y, Context *ctx);
D128 d128_minimumNumber_ctx(D128 x, D128 y, Context *ctx);
D128 d128_maximumNumber_ctx(D128 x, D128 y, Context *ctx);
D128 d128_minimumMagnitude_ctx(D128 x, D128 y, Context *ctx);
D128 d128_maximumMagnitude_ctx(D128 x, D128 y, Context *ctx);
D128 d128_minimumMagnitudeNumber_ctx(D128 x, D128 y, Context *ctx);
D128 d128_maximumMagnitudeNumber_ctx(D128 x, D128 y, Context *ctx);

#endif
