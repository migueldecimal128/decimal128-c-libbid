// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// From Intel's bid128_minmax.c, bid128_fma.c, and the NaN handling of the other operations.
#include "libbid_rules.h"

#include "RosettaCanonicalOp.h"

const char *const rule_name[RULE_COUNT] = {
    "", "which NaN is returned", "fma(0, infinity, NaN) is not invalid",
    "min and max with a NaN", "min and max of equal numbers"};

static D128 quiet(D128 x) {
    x.w[BID_HIGH_128W] &= ~(1ull << 57);
    return x;
}

// Whether min (or max) of two numbers of equal value (or magnitude, if mag) is x.
static bool takes_x(D128 x, D128 y, bool max, bool mag) {
    if (dec_is_zero(x)) return !(max && mag);
    long xe = dec_exponent(x), ye = dec_exponent(y);
    bool min_is_x;
    if (mag) min_is_x = !d128_isFinite(x) || xe == ye ? dec_is_negative(x) : !dec_is_negative(y);
    else min_is_x = (xe > ye) != dec_is_negative(x);
    return min_is_x != max;
}

Rule rule_for(int op, const D128 v[3], D128 *result, bool *invalid) {
    D128 x = v[0], y = v[1], z = v[2];
    *invalid = false;
    switch (op) {
    case OP_d128_fma_ctx:
    case OP_d128_fms_ctx: {
        if (!dec_is_nan(x) && !dec_is_nan(y) && !dec_is_nan(z)) return RULE_NONE;
        *result = quiet(dec_is_nan(y) ? y : dec_is_nan(z) ? z : x);
        *invalid = dec_is_snan(x) || dec_is_snan(y) || dec_is_snan(z);
        bool zero_inf = (dec_is_zero(x) && dec_is_inf(y)) || (dec_is_inf(x) && dec_is_zero(y));
        return zero_inf ? RULE_NAN_FMA_INVALID : RULE_NAN_CHOICE;
    }
    case OP_d128_add_ctx:
    case OP_d128_subtract_ctx:
    case OP_d128_multiply_ctx:
    case OP_d128_divide_ctx:
    case OP_d128_quantize:
    case OP_d128_remainderTrunc_ctx:
    case OP_d128_remainderNear_ctx:
        if (!dec_is_nan(x) && !dec_is_nan(y)) return RULE_NONE;
        *result = quiet(dec_is_nan(x) ? x : y);
        *invalid = dec_is_snan(x) || dec_is_snan(y);
        return RULE_NAN_CHOICE;
    case OP_d128_minimumNumber_ctx:
    case OP_d128_maximumNumber_ctx:
    case OP_d128_minimumMagnitudeNumber_ctx:
    case OP_d128_maximumMagnitudeNumber_ctx: {
        bool mag = op == OP_d128_minimumMagnitudeNumber_ctx || op == OP_d128_maximumMagnitudeNumber_ctx;
        bool max = op == OP_d128_maximumNumber_ctx || op == OP_d128_maximumMagnitudeNumber_ctx;
        if (dec_is_nan(x) || dec_is_nan(y)) {
            // A quiet NaN gives way to a number; a signaling one does not.
            bool x_wins = dec_is_nan(x) ? dec_is_snan(x) || dec_is_nan(y) : !dec_is_snan(y);
            *result = quiet(x_wins ? x : y);
            *invalid = dec_is_snan(x) || dec_is_snan(y);
            return RULE_NAN_MINMAX;
        }
        if (!dec_same_magnitude(x, y)) return RULE_NONE;
        if (!mag && !dec_is_zero(x) && dec_is_negative(x) != dec_is_negative(y)) return RULE_NONE;
        *result = takes_x(x, y, max, mag) ? x : y;
        return RULE_EQUAL_MINMAX;
    }
    default: return RULE_NONE;
    }
}
