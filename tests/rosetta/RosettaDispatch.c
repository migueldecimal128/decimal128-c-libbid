// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaDispatch.h"

#include <limits.h>
#include <string.h>

#include "RosettaCanonicalOp.h"
#include "RosettaDialect.h"
#include "RosettaRender.h"
#include "RosettaText.h"
#include "libbid_rules.h"

static int rnd(Round r) {
    switch (r) {
    case ROUND_TIES_TO_EVEN: return BID_ROUNDING_TO_NEAREST;
    case ROUND_TOWARD_NEGATIVE: return BID_ROUNDING_DOWN;
    case ROUND_TOWARD_POSITIVE: return BID_ROUNDING_UP;
    case ROUND_TOWARD_ZERO: return BID_ROUNDING_TO_ZERO;
    case ROUND_TIES_TO_AWAY: return BID_ROUNDING_TIES_AWAY;
    default: return -1;
    }
}

static const int provided[] = {
    OP_d128_add_ctx, OP_d128_subtract_ctx, OP_d128_multiply_ctx, OP_d128_divide_ctx, OP_d128_fma_ctx,
    OP_d128_fms_ctx, OP_d128_sqrt_ctx, OP_d128_quantize, OP_d128_remainderTrunc_ctx,
    OP_d128_remainderNear_ctx, OP_d128_minimumNumber_ctx, OP_d128_maximumNumber_ctx,
    OP_d128_minimumMagnitudeNumber_ctx, OP_d128_maximumMagnitudeNumber_ctx, OP_d128_exp_ctx,
    OP_d128_log_ctx, OP_d128_log10_ctx, OP_d128_roundToIntegralSignalInexact, OP_d128_logB,
    OP_d128_nextUp, OP_d128_nextDown, OP_d128_scaleB, OP_d128_abs, OP_d128_copy, OP_d128_negate,
    OP_d128_copySign, OP_d128_sameQuantum, OP_d128_ieeeClass, OP_d128_compareTotal,
    OP_d128_compareTotalMag, OP_d128_compare_ctx, OP_d128_compareSignaling_ctx, OP_d128_exp2_ctx,
    OP_d128_log2_ctx, OP_d128_hypot_ctx,
};

const char *rdisp_absent(const RosettaCase *tc) {
    if (rnd(rr_roundFromName(tc->rounding)) < 0) return "rounding mode not in libbid";
    for (size_t i = 0; i < sizeof provided / sizeof *provided; i++)
        if (provided[i] == tc->canonicalOp) return NULL;
    return "operation not supported by this harness";
}

// decTest gives -1, 0, 1, or a NaN.
static Comparison754 expected_comparison(const char *s) {
    D128 d = rd_decodeExpectedDec(s, SRC_DECTEST);
    if (dec_is_nan(d)) return CMP754_UNORDERED;
    if (dec_is_zero(d)) return CMP754_EQ;
    return dec_is_negative(d) ? CMP754_LT : CMP754_GT;
}

static Comparison754 comparison(int lt, int eq, int gt, int unordered) {
    if (lt + eq + gt + unordered != 1) return CMP754_INCONSISTENT;
    return lt ? CMP754_LT : eq ? CMP754_EQ : gt ? CMP754_GT : CMP754_UNORDERED;
}

static int to_int(const char *s) {
    long long n = strtoll(s, NULL, 10);
    return n > INT_MAX ? INT_MAX : n < INT_MIN ? INT_MIN : (int)n;
}

DispatchResult rdisp_run(const RosettaCase *tc, Context *ctx) {
    static const char *const classes[] = {"sNaN", "NaN", "-Infinity", "-Normal", "-Subnormal",
                                          "-Zero", "+Zero", "+Subnormal", "+Normal", "+Infinity"};
    D128 v[3] = {{{0}}};
    for (int i = 0; i < tc->numOperands; i++)
        if (!(i == 1 && tc->canonicalOp == OP_d128_scaleB)) // its second is a plain integer
            v[i] = rd_decodeOperand(tc->operands[i], tc->source, ctx);
    D128 x = v[0], y = v[1], z = v[2], r;
    DispatchResult out = {.supported = true};
    bool invalid;
    Flags flags = *ctx->flags; // from reading the operands
    if (tc->canonicalOp == OP_d128_fms_ctx && !dec_is_nan(z)) v[2].w[BID_HIGH_128W] ^= 1ull << 63;
    out.rule = rule_for(tc->canonicalOp, v, &out.ruleResult, &invalid);
    if (out.rule != RULE_NONE) {
        if (invalid) flags_set(&flags, EXC754_INVALID_OPERATION);
        flags_exceptionLetters(out.ruleFlags, &flags);
    }
    int m = rnd(ctx->round);
    _IDEC_flags f = 0;
    switch (tc->canonicalOp) {
    case OP_d128_add_ctx: r = bid128_add(x, y, m, &f); break;
    case OP_d128_subtract_ctx: r = bid128_sub(x, y, m, &f); break;
    case OP_d128_multiply_ctx: r = bid128_mul(x, y, m, &f); break;
    case OP_d128_divide_ctx: r = bid128_div(x, y, m, &f); break;
    case OP_d128_fma_ctx: r = bid128_fma(x, y, z, m, &f); break;
    case OP_d128_fms_ctx: // x * y - z. The sign of a NaN is kept, as Cairo expects.
        if (!dec_is_nan(z)) z.w[BID_HIGH_128W] ^= 1ull << 63;
        r = bid128_fma(x, y, z, m, &f);
        break;
    case OP_d128_sqrt_ctx: r = bid128_sqrt(x, m, &f); break;
    case OP_d128_quantize: r = bid128_quantize(x, y, m, &f); break;
    case OP_d128_remainderTrunc_ctx: r = bid128_fmod(x, y, &f); break;
    case OP_d128_remainderNear_ctx: r = bid128_rem(x, y, &f); break;
    case OP_d128_minimumNumber_ctx: r = bid128_minnum(x, y, &f); break;
    case OP_d128_maximumNumber_ctx: r = bid128_maxnum(x, y, &f); break;
    case OP_d128_minimumMagnitudeNumber_ctx: r = bid128_minnum_mag(x, y, &f); break;
    case OP_d128_maximumMagnitudeNumber_ctx: r = bid128_maxnum_mag(x, y, &f); break;
    case OP_d128_exp_ctx: r = bid128_exp(x, m, &f); break;
    case OP_d128_log_ctx: r = bid128_log(x, m, &f); break;
    case OP_d128_log10_ctx: r = bid128_log10(x, m, &f); break;
    case OP_d128_exp2_ctx: r = bid128_exp2(x, m, &f); break;
    case OP_d128_log2_ctx: r = bid128_log2(x, m, &f); break;
    case OP_d128_hypot_ctx: r = bid128_hypot(x, y, m, &f); break;
    case OP_d128_roundToIntegralSignalInexact: r = bid128_round_integral_exact(x, m, &f); break;
    case OP_d128_logB: r = bid128_logb(x, &f); break;
    case OP_d128_nextUp: r = bid128_nextup(x, &f); break;
    case OP_d128_nextDown: r = bid128_nextdown(x, &f); break;
    case OP_d128_scaleB: r = bid128_scalbn(x, to_int(tc->operands[1]), m, &f); break;
    case OP_d128_abs: r = bid128_abs(x); break;
    case OP_d128_copy: r = bid128_copy(x); break;
    case OP_d128_negate: r = bid128_negate(x); break;
    case OP_d128_copySign: r = bid128_copySign(x, y); break;
    case OP_d128_sameQuantum:
        out.observed = rv_bool(bid128_sameQuantum(x, y) != 0);
        out.expected = rv_bool(strcmp(tc->resultStr, "1") == 0);
        return out;
    case OP_d128_ieeeClass:
        out.observed = rv_str(classes[bid128_class(x)]);
        out.expected = rv_str(tc->resultStr);
        return out;
    case OP_d128_compareTotal:
        out.observed = rv_int(bid128_totalOrder(y, x) - bid128_totalOrder(x, y));
        out.expected = rv_int(to_int(tc->resultStr));
        return out;
    case OP_d128_compareTotalMag:
        out.observed = rv_int(bid128_totalOrderMag(y, x) - bid128_totalOrderMag(x, y));
        out.expected = rv_int(to_int(tc->resultStr));
        return out;
    case OP_d128_compare_ctx: {
        int lt = bid128_quiet_less(x, y, &f), eq = bid128_quiet_equal(x, y, &f);
        int gt = bid128_quiet_greater(x, y, &f), un = bid128_quiet_unordered(x, y, &f);
        out.observed = rv_cmp(comparison(lt, eq, gt, un));
        out.expected = rv_cmp(expected_comparison(tc->resultStr));
        break;
    }
    case OP_d128_compareSignaling_ctx: {
        int lt = bid128_signaling_less(x, y, &f), gt = bid128_signaling_greater(x, y, &f);
        int le = bid128_signaling_less_equal(x, y, &f), ge = bid128_signaling_greater_equal(x, y, &f);
        out.observed = rv_cmp(comparison(lt, le && ge, gt, !le && !ge));
        out.expected = rv_cmp(expected_comparison(tc->resultStr));
        break;
    }
    default: impossible("operation");
    }
    if (f & BID_INVALID_EXCEPTION) flags_set(ctx->flags, EXC754_INVALID_OPERATION);
    if (f & BID_ZERO_DIVIDE_EXCEPTION) flags_set(ctx->flags, EXC754_DIVISION_BY_ZERO);
    if (f & BID_OVERFLOW_EXCEPTION) flags_set(ctx->flags, EXC754_OVERFLOW);
    if (f & BID_UNDERFLOW_EXCEPTION) flags_set(ctx->flags, EXC754_UNDERFLOW);
    if (f & BID_INEXACT_EXCEPTION) flags_set(ctx->flags, EXC754_INEXACT);
    if (tc->canonicalOp == OP_d128_compare_ctx || tc->canonicalOp == OP_d128_compareSignaling_ctx) return out;
    out.observed = rv_dec(r);
    out.expected = rv_dec(rd_decodeExpectedDec(tc->resultStr, tc->source));
    return out;
}
