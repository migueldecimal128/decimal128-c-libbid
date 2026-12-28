// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_CANONICALOP_H
#define DECIMAL128C_ROSETTA_CANONICALOP_H

// Rosetta -- the canonical operation enum (the stage-2 dispatch key, Rosetta.md
// §6/§13). Stage-1 (per-source include maps) resolves a source token to one
// CanonicalOp; stage-2 (RosettaDispatch) switches on it. The case identifiers
// ARE the function-name mnemonics; here they carry an OP_ prefix so they don't
// collide with the real d128_* Core symbols. Integer values are not load-bearing
// (pure dispatch discriminant) -- the order matches the Swift enum for parity.
//
// op_name(op) is the identity map to the mnemonic string; op_byName(s) is its
// inverse (the resolver the native parser uses), returning -1 if unknown.

typedef enum {
    OP_d128_add_ctx,
    OP_d128_subtract_ctx,
    OP_d128_multiply_ctx,
    OP_d128_divide_ctx,
    OP_d128_fma_ctx,
    OP_d128_sqrt_ctx,
    OP_d128_isFinite,
    OP_d128_isInf,
    OP_d128_isNaN,
    OP_d128_isQNaN,
    OP_d128_isNormal,
    OP_d128_isSignaling,
    OP_d128_isSigned,
    OP_d128_isSubnormal,
    OP_d128_isZero,
    OP_d128_isEqual_ctx,
    OP_d128_isNotEqual_ctx,
    OP_d128_isGreater_ctx,
    OP_d128_isGreaterEqual_ctx,
    OP_d128_isGreaterUnordered_ctx,
    OP_d128_isLess_ctx,
    OP_d128_isLessEqual_ctx,
    OP_d128_isLessUnordered_ctx,
    OP_d128_isNotGreater_ctx,
    OP_d128_isNotLess_ctx,
    OP_d128_isOrdered_ctx,
    OP_d128_isUnordered_ctx,
    OP_d128_isGreaterSignaling_ctx,
    OP_d128_isGreaterEqualSignaling_ctx,
    OP_d128_isGreaterUnorderedSignaling_ctx,
    OP_d128_isLessSignaling_ctx,
    OP_d128_isLessEqualSignaling_ctx,
    OP_d128_isLessUnorderedSignaling_ctx,
    OP_d128_isNotGreaterSignaling_ctx,
    OP_d128_isNotLessSignaling_ctx,
    OP_d128_totalOrder,
    OP_d128_totalOrderMag,
    OP_d128_compare_ctx,
    OP_d128_compareSignaling_ctx,
    OP_d128_compareTotal,
    OP_d128_compareTotalMag,
    OP_d128_abs,
    OP_d128_copy,
    OP_d128_negate,
    OP_d128_stripTrailingZeros,
    OP_d128_apply_ctx,
    OP_d128_copySign,
    OP_d128_exp_ctx,
    OP_d128_exp10_ctx,
    OP_d128_log_ctx,
    OP_d128_log10_ctx,
    OP_d128_logp1_ctx,
    OP_d128_log2p1_ctx,
    OP_d128_log10p1_ctx,
    OP_d128_expm1_ctx,
    OP_d128_exp10m1_ctx,
    OP_d128_exp2_ctx,
    OP_d128_log2_ctx,
    OP_d128_hypot_ctx,
    OP_d128_logB,
    OP_d128_nextUp,
    OP_d128_nextDown,
    OP_d128_roundToIntegralSignalInexact,
    OP_d128_round_integral_nearest_even,
    OP_d128_round_integral_nearest_away,
    OP_d128_round_integral_zero,
    OP_d128_round_integral_positive,
    OP_d128_round_integral_negative,
    OP_d128_quantize,
    OP_d128_remainderNear_ctx,
    OP_d128_remainderTrunc_ctx,
    OP_d128_divideInteger_ctx,
    OP_d128_scaleB,
    OP_d128_pown_ctx,
    OP_d128_pow_ctx,
    OP_d128_rootn_ctx,
    OP_d128_compound_ctx,
    OP_d128_maximumNumber_ctx,
    OP_d128_minimumNumber_ctx,
    OP_d128_maximumMagnitudeNumber_ctx,
    OP_d128_minimumMagnitudeNumber_ctx,
    OP_d128_minimum_ctx,
    OP_d128_maximum_ctx,
    OP_d128_minimumMagnitude_ctx,
    OP_d128_maximumMagnitude_ctx,
    OP_d128_to_int64_rnint,
    OP_d128_to_int64_rninta,
    OP_d128_to_int64_ceil,
    OP_d128_to_int64_floor,
    OP_d128_to_int64_int,
    OP_d128_to_int64_xrnint,
    OP_d128_to_int64_xrninta,
    OP_d128_to_int64_xceil,
    OP_d128_to_int64_xfloor,
    OP_d128_to_int64_xint,
    OP_d128_quantexp,
    OP_d128_ieeeClass,
    OP_d128_toString,
    OP_d128_toEngString,
    OP_d128_toExpString,
    OP_d128_toRawString,
    OP_d128_sameQuantum,
    OP_d128_to_uint64_rnint,
    OP_d128_to_uint64_rninta,
    OP_d128_to_uint64_ceil,
    OP_d128_to_uint64_floor,
    OP_d128_to_uint64_int,
    OP_d128_to_uint64_xrnint,
    OP_d128_to_uint64_xrninta,
    OP_d128_to_uint64_xceil,
    OP_d128_to_uint64_xfloor,
    OP_d128_to_uint64_xint,
    OP_d128_fitsInt64,
    OP_d128_fitsUInt64,
    OP_d128_square_ctx,
    OP_d128_from_bid64,
    OP_d128_from_dpd64,
    OP_d128_parse,
    // Intel-only conversions (RosettaCoveragePartitionWorkOrder.md Phase 1):
    // fromInt64/fromUInt64 exact; parse_ctx = rounding parse with flags;
    // roundToIntegral_ctx / toInt64SignalInexact_ctx take their direction from
    // the case's rounding mode.
    OP_d128_fromInt64,
    OP_d128_fromUInt64,
    OP_d128_parse_ctx,
    OP_d128_roundToIntegral_ctx,
    OP_d128_toInt64SignalInexact_ctx,
    // Cairo `*-`, the fused a*b - c. Test-only: not a core or wrapper entry
    // point; the arm composes it from fma (CairoVectorsWorkOrder.md C-4, D-1).
    OP_d128_fms_ctx,
    OP_COUNT
} CanonicalOp;

// The mnemonic string for op (without the OP_ prefix). Aborts on a bad value.
const char *op_name(int op);

// The CanonicalOp whose name is s, or -1 if unknown.
int op_byName(const char *s);

// The operand count every case of op must carry (Rosetta.md §9, R-7). A case
// whose count differs fails, naming the line, unless it is skip-listed.
int op_arity(int op);

#endif
