// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaCanonicalOp.h"

#include <string.h>

#include "decimal.h"

// Name table generated from the CanonicalOp enum (mnemonic = identifier
// minus the OP_ prefix). op_name is the identity map; op_byName its inverse.
static const char *const OP_NAMES[OP_COUNT] = {
    "d128_add_ctx",
    "d128_subtract_ctx",
    "d128_multiply_ctx",
    "d128_divide_ctx",
    "d128_fma_ctx",
    "d128_sqrt_ctx",
    "d128_isFinite",
    "d128_isInf",
    "d128_isNaN",
    "d128_isQNaN",
    "d128_isNormal",
    "d128_isSignaling",
    "d128_isSigned",
    "d128_isSubnormal",
    "d128_isZero",
    "d128_isEqual_ctx",
    "d128_isNotEqual_ctx",
    "d128_isGreater_ctx",
    "d128_isGreaterEqual_ctx",
    "d128_isGreaterUnordered_ctx",
    "d128_isLess_ctx",
    "d128_isLessEqual_ctx",
    "d128_isLessUnordered_ctx",
    "d128_isNotGreater_ctx",
    "d128_isNotLess_ctx",
    "d128_isOrdered_ctx",
    "d128_isUnordered_ctx",
    "d128_isGreaterSignaling_ctx",
    "d128_isGreaterEqualSignaling_ctx",
    "d128_isGreaterUnorderedSignaling_ctx",
    "d128_isLessSignaling_ctx",
    "d128_isLessEqualSignaling_ctx",
    "d128_isLessUnorderedSignaling_ctx",
    "d128_isNotGreaterSignaling_ctx",
    "d128_isNotLessSignaling_ctx",
    "d128_totalOrder",
    "d128_totalOrderMag",
    "d128_compare_ctx",
    "d128_compareSignaling_ctx",
    "d128_compareTotal",
    "d128_compareTotalMag",
    "d128_abs",
    "d128_copy",
    "d128_negate",
    "d128_stripTrailingZeros",
    "d128_apply_ctx",
    "d128_copySign",
    "d128_exp_ctx",
    "d128_exp10_ctx",
    "d128_log_ctx",
    "d128_log10_ctx",
    "d128_logp1_ctx",
    "d128_log2p1_ctx",
    "d128_log10p1_ctx",
    "d128_expm1_ctx",
    "d128_exp10m1_ctx",
    "d128_exp2_ctx",
    "d128_log2_ctx",
    "d128_hypot_ctx",
    "d128_logB_ctxnull",
    "d128_nextUp_ctxnull",
    "d128_nextDown_ctxnull",
    "d128_roundToIntegralSignalInexact",
    "d128_round_integral_nearest_even",
    "d128_round_integral_nearest_away",
    "d128_round_integral_zero",
    "d128_round_integral_positive",
    "d128_round_integral_negative",
    "d128_quantize_ctx",
    "d128_remainderNear_ctx",
    "d128_remainderTrunc_ctx",
    "d128_divideInteger_ctx",
    "d128_scaleB_ctxnull",
    "d128_pown_ctx",
    "d128_pow_ctx",
    "d128_rootn_ctx",
    "d128_compound_ctx",
    "d128_maximumNumber_ctx",
    "d128_minimumNumber_ctx",
    "d128_maximumMagnitudeNumber_ctx",
    "d128_minimumMagnitudeNumber_ctx",
    "d128_minimum_ctx",
    "d128_maximum_ctx",
    "d128_minimumMagnitude_ctx",
    "d128_maximumMagnitude_ctx",
    "d128_to_int64_rnint",
    "d128_to_int64_rninta",
    "d128_to_int64_ceil",
    "d128_to_int64_floor",
    "d128_to_int64_int",
    "d128_to_int64_xrnint",
    "d128_to_int64_xrninta",
    "d128_to_int64_xceil",
    "d128_to_int64_xfloor",
    "d128_to_int64_xint",
    "d128_quantexp",
    "d128_ieeeClass",
    "d128_toString",
    "d128_toEngString",
    "d128_toExpString",
    "d128_toRawString",
    "d128_sameQuantum",
    "d128_to_uint64_rnint",
    "d128_to_uint64_rninta",
    "d128_to_uint64_ceil",
    "d128_to_uint64_floor",
    "d128_to_uint64_int",
    "d128_to_uint64_xrnint",
    "d128_to_uint64_xrninta",
    "d128_to_uint64_xceil",
    "d128_to_uint64_xfloor",
    "d128_to_uint64_xint",
    "d128_fitsInt64",
    "d128_fitsUInt64",
    "d128_square_ctx",
    "d128_from_bid64",
    "d128_from_dpd64",
    "d128_parse",
    "d128_fromInt64",
    "d128_fromUInt64",
    "d128_parse_ctx",
    "d128_roundToIntegral_ctx",
    "d128_toInt64SignalInexact_ctx",
    "d128_fms_ctx",
};

const char *op_name(int op) {
    verify("", op >= 0 && op < OP_COUNT);
    return OP_NAMES[op];
}

int op_byName(const char *s) {
    int i = 0;
    while (i < OP_COUNT) {
        if (strcmp(OP_NAMES[i], s) == 0) { return i; }
        i += 1;
    }
    return -1;
}

int op_arity(int op) {
    switch (op) {
    case OP_d128_fma_ctx:
    case OP_d128_fms_ctx:
        return 3;
    case OP_d128_add_ctx: case OP_d128_subtract_ctx: case OP_d128_multiply_ctx: case OP_d128_divide_ctx:
    case OP_d128_isEqual_ctx: case OP_d128_isNotEqual_ctx: case OP_d128_isGreater_ctx:
    case OP_d128_isGreaterEqual_ctx: case OP_d128_isGreaterUnordered_ctx: case OP_d128_isLess_ctx:
    case OP_d128_isLessEqual_ctx: case OP_d128_isLessUnordered_ctx: case OP_d128_isNotGreater_ctx:
    case OP_d128_isNotLess_ctx: case OP_d128_isOrdered_ctx: case OP_d128_isUnordered_ctx:
    case OP_d128_isGreaterSignaling_ctx: case OP_d128_isGreaterEqualSignaling_ctx:
    case OP_d128_isGreaterUnorderedSignaling_ctx: case OP_d128_isLessSignaling_ctx:
    case OP_d128_isLessEqualSignaling_ctx: case OP_d128_isLessUnorderedSignaling_ctx:
    case OP_d128_isNotGreaterSignaling_ctx: case OP_d128_isNotLessSignaling_ctx:
    case OP_d128_totalOrder: case OP_d128_totalOrderMag:
    case OP_d128_compare_ctx: case OP_d128_compareSignaling_ctx:
    case OP_d128_compareTotal: case OP_d128_compareTotalMag:
    case OP_d128_copySign:
    case OP_d128_quantize: case OP_d128_remainderNear_ctx: case OP_d128_remainderTrunc_ctx:
    case OP_d128_divideInteger_ctx: case OP_d128_scaleB:
    case OP_d128_pown_ctx: case OP_d128_pow_ctx: case OP_d128_rootn_ctx: case OP_d128_compound_ctx:
    case OP_d128_maximumNumber_ctx: case OP_d128_minimumNumber_ctx:
    case OP_d128_maximumMagnitudeNumber_ctx: case OP_d128_minimumMagnitudeNumber_ctx:
    case OP_d128_minimum_ctx: case OP_d128_maximum_ctx:
    case OP_d128_minimumMagnitude_ctx: case OP_d128_maximumMagnitude_ctx:
    case OP_d128_sameQuantum:
        return 2;
    default:
        verify("", op >= 0 && op < OP_COUNT);
        return 1;
    }
}
