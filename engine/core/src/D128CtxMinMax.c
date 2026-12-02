// SPDX-License-Identifier: MIT
#include "D128CtxMinMax.h"

#include "D128MinMax.h"
#include "Flags.h"

D128 d128_minimum_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_minimum(x, y);
}
D128 d128_maximum_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_maximum(x, y);
}
D128 d128_minimumNumber_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_minimumNumber(x, y);
}
D128 d128_maximumNumber_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_maximumNumber(x, y);
}
D128 d128_minimumMagnitude_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_minimumMagnitude(x, y);
}
D128 d128_maximumMagnitude_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_maximumMagnitude(x, y);
}
D128 d128_minimumMagnitudeNumber_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_minimumMagnitudeNumber(x, y);
}
D128 d128_maximumMagnitudeNumber_ctx(D128 x, D128 y, Context *ctx) {
    if (d128_isSNAN(x) || d128_isSNAN(y)) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    }
    return d128_maximumMagnitudeNumber(x, y);
}
