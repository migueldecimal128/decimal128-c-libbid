// SPDX-License-Identifier: MIT
#include "D128Exp.h"

#include <stddef.h> // NULL

#include "D128ExpD48.h" // expImplFNZ_d48, exp10ImplFNZ_d48
#include "Verify.h"
#include "Round05Up.h"

static D128 expDispatch(D128 x, bool isExp10, Round rounding, Context *ctxnull);

// exp(x) = e^x and exp10(x) = 10^x. The finite non-zero magnitude is computed in
// the 48-digit D48 domain (D128ExpD48.c), then rounded once into D128 with the
// caller's rounding. Correctly rounded except in the documented 1-ulp gap for
// arguments very close to 0 in directed modes (CrossPlatformArchitecture.md
// §12, "Transcendental Accuracy").

D128 d128_exp_tte(D128 x) { return d128_exp_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp_rnd(D128 x, Round rnd) { return d128_exp_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp_ctx(D128 x, Context *ctx) { return d128_exp_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return expDispatch(x, false, rounding, ctxnull);
}
D128 d128_exp10_tte(D128 x) { return d128_exp10_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL); }
D128 d128_exp10_rnd(D128 x, Round rnd) { return d128_exp10_rnd_ctxnull(x, rnd, NULL); }
D128 d128_exp10_ctx(D128 x, Context *ctx) { return d128_exp10_rnd_ctxnull(x, ctx->round, ctx); }

D128 d128_exp10_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_exp10_rnd_ctxnull(x, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    return expDispatch(x, true, rounding, ctxnull);
}

static D128 expDispatch(D128 x, bool isExp10, Round rounding, Context *ctxnull) {
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) {
            return d128_fromInt64(1); // exp(+-0) = 1 exactly
        }
        return (isExp10) ? exp10ImplFNZ_d48(x, rounding, ctxnull) : expImplFNZ_d48(x, rounding, ctxnull);
    }
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    verify("", d128_isINF(x));
    if (d128_signFlag(x)) {
        return d128_zero(false, 0); // exp(-inf) = +0
    }
    return D128_POS_INFINITY; // exp(+inf) = +inf
}
