// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128TOINTEGRAL_H
#define DECIMAL128C_CORE_D128TOINTEGRAL_H

#include <stdbool.h>
#include <stdint.h>

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 5.3.1 roundToIntegral{*} and Section 5.4.1 convertToInteger{*}
// for int64_t and uint64_t, plus the range predicates fitsInt64 / fitsUInt64.
// roundToIntegral comes in all five directions, each as a quiet form (no flags), a
// _ctx form, and a SignalInexact form that raises inexact when the result differs from
// the operand; in the shared body, suppressInexact tells them apart. The int64_t
// out-of-range / non-finite sentinel is INT64_MIN (the Intel bid128_to_int64_*
// convention).
//
// In C: signed dword arithmetic here is intended to wrap; -fwrapv (top-level
// CMakeLists) makes signed +/-/* overflow defined two's-complement wrapping, matching
// Swift's &+/&-/&*. The lone left shift (signMask << 1) is spelled unsigned: shifting a
// negative value is UB independent of -fwrapv.

// MARK: - roundToIntegral core + quiet/ctx wrappers

// Round `x` to an integral value in the given direction.
//
// - Parameters:
//   - x: The operand. May be any `D128` (finite, zero, infinity, NaN).
//   - rounding: The rounding direction to apply.
//   - ctx: If non-nil, flags are signaled into `ctx.flags`.
//     If nil, no flags are signaled (Quiet).
//   - suppressInexact: If `true`, the `inexact` flag is not raised even
//     when rounding discards non-zero fractional digits. Matches the
//     IEEE 754-2019 Section 5.3.1 distinction between `roundToIntegral{Rule}`
//     (no inexact signal) and the `Exact` variants (signals inexact).
// - Returns: The rounded integral value, preserving the sign of `x`.
//
// NaN propagation honors signaling NaNs: when `ctx` is provided, an sNaN
// operand raises `invalidOperation` and the quieted NaN is returned;
// under Quiet, the same quieting happens but no flag is set.
//
// Non-finite inputs and inputs that are already integral (`qExp >= 0`)
// are returned unchanged.
D128 roundToIntegral128_ctxnull(D128 x, Round rounding, Context *ctxnull, bool suppressInexact);

// Returns the integral value with the same sign as `x`, rounded
// using `tiesToEven`. Equivalent to `roundToIntegral_rnd(.ROUND_TIES_TO_EVEN)`.
//
// IEEE 754-2019 Section 5.3.1 `roundToIntegralTiesToEven`.
D128 d128_roundToIntegral(D128 x);
// Returns the integral value with the same sign as `x`, rounded
// in the given direction. No exception flags are raised.
//
// This is the "value" form of IEEE 754-2019 Section 5.3.1
// `roundToIntegralTiesToEven` etc.; the "exact" form (which signals
// `inexact`) is available on `Context`.
D128 d128_roundToIntegral_rnd(D128 x, Round rounding);

// Non-Exact bare per-mode forwarders (IEEE 754-2019 §5.3.1 spec names; no flags).
D128 d128_roundToIntegralTiesToEven(D128 x);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralTiesToAway`.
D128 d128_roundToIntegralTiesToAway(D128 x);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralTowardZero`.
D128 d128_roundToIntegralTowardZero(D128 x);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralTowardPositive`.
D128 d128_roundToIntegralTowardPositive(D128 x);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralTowardNegative`.
D128 d128_roundToIntegralTowardNegative(D128 x);

// Non-Exact ctx variants (round, no inexact signal; sNaN still signals).

D128 d128_roundToIntegralTiesToEven_ctx(D128 x, Context *ctx);
D128 d128_roundToIntegralTiesToAway_ctx(D128 x, Context *ctx);
D128 d128_roundToIntegralTowardZero_ctx(D128 x, Context *ctx);
D128 d128_roundToIntegralTowardPositive_ctx(D128 x, Context *ctx);
D128 d128_roundToIntegralTowardNegative_ctx(D128 x, Context *ctx);

// IEEE 754-2019 Section 5.3.1 `roundToIntegralExact` under `tiesToEven`,
// exposed here as `roundToIntegralTiesToEvenSignalInexact`.
D128 d128_roundToIntegralTiesToEvenSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralExact` under `tiesToAway`,
// exposed here as `roundToIntegralTiesToAwaySignalInexact`.
D128 d128_roundToIntegralTiesToAwaySignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralExact` under `towardZero`,
// exposed here as `roundToIntegralTowardZeroSignalInexact`.
D128 d128_roundToIntegralTowardZeroSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralExact` under `towardPositive`,
// exposed here as `roundToIntegralTowardPositiveSignalInexact`.
D128 d128_roundToIntegralTowardPositiveSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralExact` under `towardNegative`,
// exposed here as `roundToIntegralTowardNegativeSignalInexact`.
D128 d128_roundToIntegralTowardNegativeSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.3.1 `roundToIntegralExact`, exposed here as
// `roundToIntegralSignalInexact`. Rounds to integral using the
// supplied context's ambient rounding direction and signals
// `inexact` when the result differs from `x`.
D128 d128_roundToIntegralSignalInexact(D128 x, Context *ctx);

// MARK: - convertToInteger64 core + wrappers

// Core implementation for all decimal-to-int64_t conversions.
//
// Implements the IEEE 754-2019 `convertToInteger` family for signed
// 64-bit integers. The invalid sentinel `INT64_MIN` matches Intel's
// `bid128_to_int64_*` convention.
//
// - Parameters:
//   - x: The operand.
//   - rounding: Round mode applied when `x` has a fractional part.
//   - suppressInexact: If `true`, the `inexact` flag is not raised even
//     when rounding discards non-zero fractional digits (used by the
//     non-`Exact` IEEE 754 variants). `invalidOperation` is always
//     raised regardless of this flag.
//   - ctx: If non-nil, flags are accumulated into `ctx.flags`. If nil,
//     no flags are signaled (Quiet).
// - Returns: The converted `int64_t`, or `INT64_MIN` if `x` is NaN,
//   infinite, or out of range.
int64_t d128ConvertToInt64_ctxnull(D128 x, Round rounding, bool suppressInexact, Context *ctxnull);

// IEEE 754-2019 Section 5.4.1 `convertToIntegerTiesToEven`.
int64_t d128_toInt64TiesToEven_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTiesToAway`.
int64_t d128_toInt64TiesToAway_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTowardZero`.
int64_t d128_toInt64TowardZero_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTowardPositive`.
int64_t d128_toInt64TowardPositive_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTowardNegative`.
int64_t d128_toInt64TowardNegative_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTiesToEven`.
int64_t d128_toInt64TiesToEvenSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTiesToAway`.
int64_t d128_toInt64TiesToAwaySignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTowardZero`.
int64_t d128_toInt64TowardZeroSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTowardPositive`.
int64_t d128_toInt64TowardPositiveSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTowardNegative`.
int64_t d128_toInt64TowardNegativeSignalInexact_ctxnull(D128 x, Context *ctxnull);

// `convertToInteger` (signed) in any rounding direction, including the GDAS
// extensions that have no IEEE 754 named operation (round-up, round-05up).
int64_t d128_toInt64_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
// `convertToIntegerExact` (signed) in any rounding direction.
int64_t d128_toInt64SignalInexact_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);

// MARK: - convertToInteger unsigned (UInt64)

// The unsigned mirror of the signed convertToInteger family: a directed form per
// rounding direction plus a SignalInexact ("Exact") twin. Rounds x to integral
// in the given direction and requires the result in [0, UINT64_MAX]; otherwise
// returns 0 and raises invalidOperation (NaN, infinity, a negative value whose
// rounded magnitude is >= 1, or a magnitude >= 2^64). A value in (-1, 0]
// (including -0) yields 0.
uint64_t d128ConvertToUInt64_ctxnull(D128 x, Round rounding, bool suppressInexact, Context *ctxnull);

// IEEE 754-2019 Section 5.4.1 `convertToIntegerTiesToEven` (unsigned).
uint64_t d128_toUInt64TiesToEven_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTiesToAway` (unsigned).
uint64_t d128_toUInt64TiesToAway_ctxnull(D128 x, Context *ctxnull);
uint64_t d128_toUInt64TowardZero_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTowardPositive` (unsigned).
uint64_t d128_toUInt64TowardPositive_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTowardNegative` (unsigned).
uint64_t d128_toUInt64TowardNegative_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTiesToEven` (unsigned).
uint64_t d128_toUInt64TiesToEvenSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTiesToAway` (unsigned).
uint64_t d128_toUInt64TiesToAwaySignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTowardZero` (unsigned).
uint64_t d128_toUInt64TowardZeroSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTowardPositive` (unsigned).
uint64_t d128_toUInt64TowardPositiveSignalInexact_ctxnull(D128 x, Context *ctxnull);
// IEEE 754-2019 Section 5.4.1 `convertToIntegerExactTowardNegative` (unsigned).
uint64_t d128_toUInt64TowardNegativeSignalInexact_ctxnull(D128 x, Context *ctxnull);

// `convertToInteger` (unsigned) in any rounding direction, including the GDAS
// extensions that have no IEEE 754 named operation (round-up, round-05up).
uint64_t d128_toUInt64_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);
// `convertToIntegerExact` (unsigned) in any rounding direction.
uint64_t d128_toUInt64SignalInexact_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);

// MARK: - Range predicates

// Rounding-independent, conservative closed-interval range checks: report
// whether x is finite and within Int64 / UInt64 range so a convertToInteger
// cannot overflow. NaN / infinity -> false; d128_fitsUInt64 accepts -0 but
// rejects negative nonzero values.
bool d128_fitsInt64(D128 x);
bool d128_fitsUInt64(D128 x);

#endif
