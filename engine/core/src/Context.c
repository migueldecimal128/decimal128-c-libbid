// SPDX-License-Identifier: MIT
#include "Context.h"

#include <stddef.h> // NULL

D128 ctxSignalInexact_ctxnull(Context *ctx, D128 d) {
    flags_set(ctx->flags, EXC754_INEXACT);
    return d;
}

D128 ctxSignalInexactOverflow_ctxnull(Context *ctx, D128 d) {
    flags_set(ctx->flags, EXC754_OVERFLOW);
    flags_set(ctx->flags, EXC754_INEXACT);
    return d;
}

D128 ctxSignalInexactUnderflow_ctxnull(Context *ctx, D128 d) {
    flags_set(ctx->flags, EXC754_UNDERFLOW);
    flags_set(ctx->flags, EXC754_INEXACT);
    return d;
}

D128 ctxSignalDivByZero_ctxnull(Context *ctxnull, bool sign) {
    if (ctxnull != NULL) {
        flags_set(ctxnull->flags, EXC754_DIVISION_BY_ZERO);
    }
    return (sign) ? D128_NEG_INFINITY : D128_POS_INFINITY;
}

D128 ctxSignalInvalidOperation_ctxnull(Context *ctxnull, InvalidCause cause, D128 result) {
    (void)cause;
    if (ctxnull != NULL) {
        flags_set(ctxnull->flags, EXC754_INVALID_OPERATION);
    }
    return result;
}

D128 ctxSignalSNanOperandFound_ctxnull(Context *ctxnull, D128 nan) {
    verify("", d128_isNAN(nan));
    D128 quietedNaN = (d128_isSNAN(nan)) ? d128_quieted(nan) : nan;
    if (ctxnull != NULL) {
        flags_set(ctxnull->flags, EXC754_INVALID_OPERATION);
    }
    return quietedNaN;
}

D128 ctxNanOperand2_ctxnull(Context *ctxnull, D128 x, D128 y) {
    verify("", d128_isNAN(x) || d128_isNAN(y));
    bool takeY = !d128_isNAN(x) || (d128_isSNAN(y) && !d128_isSNAN(x));
    D128 theNaN = (takeY) ? y : x;
    verify("", d128_isNAN(theNaN));
    bool isSignaling = d128_isSNAN(x) || d128_isSNAN(y);
    if (!isSignaling) {
        return theNaN;
    }
    return ctxSignalSNanOperandFound_ctxnull(ctxnull, theNaN);
}

D128 ctxNanOperand1_ctxnull(Context *ctxnull, D128 x) {
    verify("", d128_isNAN(x));
    if (d128_isQNAN(x)) {
        return x;
    }
    return ctxSignalSNanOperandFound_ctxnull(ctxnull, x);
}
