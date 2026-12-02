// SPDX-License-Identifier: MIT
#include "D128ToIntegral.h"

#include <stddef.h> // NULL

#include "D128ArithCompare.h" // d128_isLessEqual
#include "DivPow10.h"        // div_128_pow10_q128res
#include "Finalize.h"        // finalize_128_ctxnull
#include "PrimitiveTables.h" // pow10_128_dw0, fromLoHi, cmp_int_128x128
#include "Residue.h"         // residueFromDecadeWithDigitLen_128
#include "U128Arith.h"
#include "Verify.h"
#include "Round05Up.h"

// MARK: - roundToIntegral core

D128 d128_roundToIntegral(D128 x) {
    return roundToIntegral128_ctxnull(x, ROUND_TIES_TO_EVEN, NULL, true);
}
D128 d128_roundToIntegral_rnd(D128 x, Round rounding) {
    return roundToIntegral128_ctxnull(x, rounding, NULL, true);
}

// IEEE 754-2019 Section 5.3.1 `roundToIntegralTiesToEven`.
D128 d128_roundToIntegralTiesToEven(D128 x) {
    return d128_roundToIntegral_rnd(x, ROUND_TIES_TO_EVEN);
}
D128 d128_roundToIntegralTiesToAway(D128 x) {
    return d128_roundToIntegral_rnd(x, ROUND_TIES_TO_AWAY);
}
D128 d128_roundToIntegralTowardZero(D128 x) {
    return d128_roundToIntegral_rnd(x, ROUND_TOWARD_ZERO);
}
D128 d128_roundToIntegralTowardPositive(D128 x) {
    return d128_roundToIntegral_rnd(x, ROUND_TOWARD_POSITIVE);
}
D128 d128_roundToIntegralTowardNegative(D128 x) {
    return d128_roundToIntegral_rnd(x, ROUND_TOWARD_NEGATIVE);
}

D128 d128_roundToIntegralTiesToEven_ctx(D128 x, Context *ctx) {
    return roundToIntegral128_ctxnull(x, ROUND_TIES_TO_EVEN, ctx, true);
}
D128 d128_roundToIntegralTiesToAway_ctx(D128 x, Context *ctx) {
    return roundToIntegral128_ctxnull(x, ROUND_TIES_TO_AWAY, ctx, true);
}
D128 d128_roundToIntegralTowardZero_ctx(D128 x, Context *ctx) {
    return roundToIntegral128_ctxnull(x, ROUND_TOWARD_ZERO, ctx, true);
}
D128 d128_roundToIntegralTowardPositive_ctx(D128 x, Context *ctx) {
    return roundToIntegral128_ctxnull(x, ROUND_TOWARD_POSITIVE, ctx, true);
}
D128 d128_roundToIntegralTowardNegative_ctx(D128 x, Context *ctx) {
    return roundToIntegral128_ctxnull(x, ROUND_TOWARD_NEGATIVE, ctx, true);
}

D128 d128_roundToIntegralTiesToEvenSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return roundToIntegral128_ctxnull(x, ROUND_TIES_TO_EVEN, ctxnull, false);
}
D128 d128_roundToIntegralTiesToAwaySignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return roundToIntegral128_ctxnull(x, ROUND_TIES_TO_AWAY, ctxnull, false);
}
D128 d128_roundToIntegralTowardZeroSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return roundToIntegral128_ctxnull(x, ROUND_TOWARD_ZERO, ctxnull, false);
}
D128 d128_roundToIntegralTowardPositiveSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return roundToIntegral128_ctxnull(x, ROUND_TOWARD_POSITIVE, ctxnull, false);
}
D128 d128_roundToIntegralTowardNegativeSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return roundToIntegral128_ctxnull(x, ROUND_TOWARD_NEGATIVE, ctxnull, false);
}
D128 d128_roundToIntegralSignalInexact(D128 x, Context *ctx) {
    return roundToIntegral128_ctxnull(x, ctx->round, ctx, false);
}

D128 roundToIntegral128_ctxnull(D128 x, Round rounding, Context *ctxnull, bool suppressInexact) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h). The
        // fix needs the inexact flag even when the caller suppresses it.
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = roundToIntegral128_ctxnull(x, ROUND_TOWARD_ZERO, &tz, false);
        D128 r = round05Up_fromTowardZero(t, flags_isSet(&local, EXC754_INEXACT));
        if (suppressInexact) {
            flags_clear(&local, EXC754_INEXACT);
        }
        round05Up_mergeFlags_ctxnull(&local, ctxnull);
        return r;
    }
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(ctxnull, x);
    }
    // Infinities and already-integral finites (qExp >= 0) return unchanged.
    if (!d128_isFIN(x) || d128_qExp(x) >= 0) {
        return x;
    }

    bool xSign = d128_signFlag(x);

    if (d128_isZER(x)) {
        return d128_zero(xSign, 0);
    }

    int xDigitLen = d128_digitLen(x);
    int fracDigitLen = -d128_qExp(x);

    // Case A: all digits fractional (|x| < 1) -> zero or +-1.
    if (fracDigitLen >= xDigitLen) {
        Residue residue;
        if (fracDigitLen > xDigitLen) {
            residue = RESIDUE_LT_HALF;
        } else {
            U128 xU128 = d128_u128(x);
            residue = residueFromDecadeWithDigitLen_128(xU128.dw0, xU128.dw1, xDigitLen);
            verify("", residue != RESIDUE_EXACT);
        }
        bool isOdd = false;
        bool roundUp = needsRoundUp(rounding, xSign, isOdd, residue);
        D128 z = (roundUp) ? decimalFNZ_64x64(xSign, 0, 1, 0) : d128_zero(xSign, 0);
        if (!suppressInexact && ctxnull != NULL) {
            return ctxSignalInexact_ctxnull(ctxnull, z);
        }
        return z;
    }

    // Case B: mixed integral + fractional. Scale down by fracDigitLen, then let
    // finalize apply the rounding (incl. the 999..9 -> 10^N rollover).
    Quot128Residue qr = div_128_pow10_q128res(d128_u128(x), fracDigitLen);
    U128 coeff = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    Residue residue = qr.residue;
    Context *ctxForFinalize = (suppressInexact) ? NULL : ctxnull;
    return finalize_128_ctxnull(xSign, 0, coeff, residue, rounding, ctxForFinalize);
}

// MARK: - convertToInteger64 core

int64_t d128_toInt64TiesToEven_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TIES_TO_EVEN, true, ctxnull);
}
int64_t d128_toInt64TiesToAway_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TIES_TO_AWAY, true, ctxnull);
}
int64_t d128_toInt64TowardZero_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TOWARD_ZERO, true, ctxnull);
}
int64_t d128_toInt64TowardPositive_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TOWARD_POSITIVE, true, ctxnull);
}
int64_t d128_toInt64TowardNegative_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TOWARD_NEGATIVE, true, ctxnull);
}
int64_t d128_toInt64TiesToEvenSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TIES_TO_EVEN, false, ctxnull);
}
int64_t d128_toInt64TiesToAwaySignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TIES_TO_AWAY, false, ctxnull);
}
int64_t d128_toInt64TowardZeroSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TOWARD_ZERO, false, ctxnull);
}
int64_t d128_toInt64TowardPositiveSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TOWARD_POSITIVE, false, ctxnull);
}
int64_t d128_toInt64TowardNegativeSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, ROUND_TOWARD_NEGATIVE, false, ctxnull);
}
int64_t d128_toInt64_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, rounding, true, ctxnull);
}
int64_t d128_toInt64SignalInexact_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    return d128ConvertToInt64_ctxnull(x, rounding, false, ctxnull);
}

int64_t d128ConvertToInt64_ctxnull(D128 x, Round rounding, bool suppressInexact, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: round to an integral value in round-05up, then convert
        // that value, which is exact. A value that rounds out of range is
        // invalid only, so the rounding step's inexact is dropped then.
        Flags local = flags_make();
        Context c05 = context_make(ROUND_05_UP, &local);
        D128 t = roundToIntegral128_ctxnull(x, ROUND_05_UP, &c05, false);
        Flags conv = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &conv);
        int64_t r = d128ConvertToInt64_ctxnull(t, ROUND_TOWARD_ZERO, true, &tz);
        if (flags_isSet(&conv, EXC754_INVALID_OPERATION)) {
            round05Up_mergeFlags_ctxnull(&conv, ctxnull);
            return r;
        }
        if (suppressInexact) {
            flags_clear(&local, EXC754_INEXACT);
        }
        round05Up_mergeFlags_ctxnull(&local, ctxnull);
        return r;
    }
    if (d128_isFIN(x)) {
        int64_t signMask = (int64_t)d128_signMask(x); // 0 (pos) or -1 (neg)
        bool sign = d128_signFlag(x);
        int qExp = d128_qExp(x);
        int64_t dw0 = x.ubdLo64;

        if (d128_isZER(x)) {
            return 0;
        }

        if (qExp == 0) {
            U128 coeff = d128_u128(x);
            if (cmp_int_128x128(coeff.dw0, coeff.dw1, 0, 1) < 0) { // coeff < 2^64
                int64_t w0 = coeff.dw0;
                if (w0 >= 0) {
                    return (w0 ^ signMask) - signMask;
                }
                if (w0 == INT64_MIN && sign) {
                    return INT64_MIN;
                }
            }
            // falls through to signalInvalid
        } else if (qExp > 0) {
            int digitLen = d128_digitLen(x);
            if (digitLen + qExp <= 19) {
                int64_t scaled = dw0 * pow10_128_dw0(qExp);
                if (scaled >= 0) {
                    return (scaled ^ signMask) - signMask;
                }
            }
            // falls through to signalInvalid
        } else {
            int xDigitLen = d128_digitLen(x);
            int fracDigitLen = -qExp;

            if (fracDigitLen >= xDigitLen) {
                Residue residue;
                if (fracDigitLen > xDigitLen) {
                    residue = RESIDUE_LT_HALF;
                } else {
                    U128 xU128 = d128_u128(x);
                    residue = residueFromDecadeWithDigitLen_128(xU128.dw0, xU128.dw1, xDigitLen);
                    verify("", residue != RESIDUE_EXACT);
                }
                bool isOdd = false;
                bool roundUp = needsRoundUp(rounding, sign, isOdd, residue);
                int64_t ret;
                if (!roundUp) {
                    ret = 0;
                } else {
                    ret = (int64_t)((uint64_t)signMask << 1) | 1; // 0->1, -1->-1
                }
                if (!suppressInexact && ctxnull != NULL) {
                    (void)ctxSignalInexact_ctxnull(ctxnull, x);
                }
                return ret;
            }

            int intDigitLen = xDigitLen - fracDigitLen;
            if (intDigitLen <= 19) {
                Quot128Residue qr = div_128_pow10_q128res(d128_u128(x), fracDigitLen);
                Residue residue = qr.residue;
                verify("", qr.quotDw1 == 0);
                int64_t r0Initial = qr.quotDw0;
                bool isOdd = (r0Initial & 1) != 0;
                bool roundUp = needsRoundUp(rounding, sign, isOdd, residue);
                int64_t r0 = (roundUp) ? r0Initial + 1 : r0Initial;

                if (r0 >= 0 || (r0 == INT64_MIN && sign)) {
                    int64_t ret = (r0 ^ signMask) - signMask;
                    if (!suppressInexact && residue != RESIDUE_EXACT && ctxnull != NULL) {
                        (void)ctxSignalInexact_ctxnull(ctxnull, x);
                    }
                    return ret;
                }
            }
            // falls through to signalInvalid
        }
    }

    // NaN, Infinity, or out-of-range finite.
    (void)ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_CONVERT_NON_FINITE_TO_INTEGER, D128_QNAN0);
    return INT64_MIN;
}

// true iff x is finite and INT64_MIN <= x <= INT64_MAX.
bool d128_fitsInt64(D128 x) {
    if (!d128_isFinite(x)) {
        return false;
    }
    D128 lo = d128_fromInt64(INT64_MIN);
    D128 hi = d128_fromInt64(INT64_MAX);
    return (d128_isLessEqual(lo, x) && d128_isLessEqual(x, hi));
}

// `true` iff `x` is finite, non-negative in value, and `x <= UINT64_MAX`.
// Non-negativity is `isZero || !isNegative` (cheap bit tests -- no compare
// against a constructed zero), so negative zero (`-0`) fits (it converts to
// `0`); only a negative *nonzero* value is rejected.
bool d128_fitsUInt64(D128 x) {
    if (!d128_isFinite(x)) {
        return false;
    }
    bool nonNegative = (d128_isZER(x) || !d128_isNegative(x));
    D128 hi = d128_fromUInt64(UINT64_MAX);
    return (nonNegative && d128_isLessEqual(x, hi));
}

// MARK: - Convert to UInt64 (convertToInteger family)

// IEEE 754-2019 Section 5.4.1 `convertToInteger` for unsigned 64-bit integers.
//
// Rounds `x` to an integral value in `rounding`'s direction, then requires the
// result to lie in `[0, UINT64_MAX]`. Rounding first makes the range test
// exact and *direction-dependent*: e.g. a value in `(-1, 0]` rounds to `0`
// (valid) while `-0.7` toward-negative rounds to `-1` (invalid), and
// `2^64 - 0.5` fits toward-zero but overflows toward-positive.
//
// - Parameters:
//   - x: The operand.
//   - rounding: Round mode applied when `x` has a fractional part.
//   - suppressInexact: If `true`, `inexact` is not raised even when rounding
//     discards a non-zero fraction (the non-`Exact` IEEE 754 variants).
//     `invalidOperation` is always raised on the out-of-range/non-finite path,
//     and -- matching IEEE's mutual exclusion -- `inexact` is never raised there.
//   - ctxnull: If non-nil, flags accumulate into `ctxnull.flags`; if nil, no
//     flags are signaled (Quiet).
// - Returns: The converted `uint64_t`, or `0` if `x` is NaN, infinite, or out of
//   range.
uint64_t d128ConvertToUInt64_ctxnull(D128 x, Round rounding, bool suppressInexact, Context *ctxnull) {
    // Naming follows the Intel libbid op surface (bid128_to_uint64_rnint ->
    // toUInt64TiesToEven, _int -> TowardZero, _ceil -> TowardPositive, _floor ->
    // TowardNegative, _x* -> the SignalInexact variants).
    // Round to integral QUIETLY (no flags yet), then range-check the result.
    // Round-05up needs no route of its own here: d128_roundToIntegral_rnd routes
    // it, and every later step is exact.
    // NaN/infinity survive as non-finite and are rejected by fitsUInt64, so the
    // out-of-range branch is the single INVALID signal (an sNaN is quieted here
    // without a separate signal -- the invalid it deserves is raised below).
    D128 t = d128_roundToIntegral_rnd(x, rounding);
    if (!d128_fitsUInt64(t)) {
        (void)ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_CONVERT_NON_FINITE_TO_INTEGER, D128_QNAN0);
        return 0;
    }
    // In range. For the Exact variants, signal inexact iff a fraction was
    // discarded -- i.e. the integral result differs in value from the operand.
    // isEqual compares values (not cohorts), so 5.00 -> 5 is exact.
    if (!suppressInexact && ctxnull != NULL && !d128_isEqual(t, x)) {
        (void)ctxSignalInexact_ctxnull(ctxnull, x);
    }
    // t is an integral value in [0, UINT64_MAX]; its magnitude is coeff * 10^qExp
    // with qExp >= 0, and it is < 2^64, so the product stays in the low dword.
    U128 cu = d128_u128(t);
    int qExp = d128_qExp(t);
    // A zero coefficient is zero at any exponent, and a zero can carry a large
    // qExp (e.g. 0E+100) that fitsUInt64 still accepts -- short-circuit before
    // scaling, since pow10_128_dw0 is only defined over the coefficient's digit
    // range. A NONZERO value that fitsUInt64 has qExp <= 19, always in range.
    if (cu.dw0 == 0 && cu.dw1 == 0) {
        return 0;
    }
    uint64_t mag = (qExp == 0) ? cu.dw0 : (cu.dw0 * pow10_128_dw0(qExp));
    return mag;
}

uint64_t d128_toUInt64TiesToEven_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TIES_TO_EVEN, true, ctxnull);
}
uint64_t d128_toUInt64TiesToAway_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TIES_TO_AWAY, true, ctxnull);
}
// IEEE 754-2019 Section 5.4.1 `convertToIntegerTowardZero` (unsigned).
//
// Truncate `x` toward zero to a `uint64_t`; `0` + `invalidOperation` when NaN,
// infinite, negative (magnitude >= 1), or `>= 2^64`.
uint64_t d128_toUInt64TowardZero_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TOWARD_ZERO, true, ctxnull);
}
uint64_t d128_toUInt64TowardPositive_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TOWARD_POSITIVE, true, ctxnull);
}
uint64_t d128_toUInt64TowardNegative_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TOWARD_NEGATIVE, true, ctxnull);
}
uint64_t d128_toUInt64TiesToEvenSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TIES_TO_EVEN, false, ctxnull);
}
uint64_t d128_toUInt64TiesToAwaySignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TIES_TO_AWAY, false, ctxnull);
}
uint64_t d128_toUInt64TowardZeroSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TOWARD_ZERO, false, ctxnull);
}
uint64_t d128_toUInt64TowardPositiveSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TOWARD_POSITIVE, false, ctxnull);
}
uint64_t d128_toUInt64TowardNegativeSignalInexact_ctxnull(D128 x, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, ROUND_TOWARD_NEGATIVE, false, ctxnull);
}
uint64_t d128_toUInt64_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, rounding, true, ctxnull);
}
uint64_t d128_toUInt64SignalInexact_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    return d128ConvertToUInt64_ctxnull(x, rounding, false, ctxnull);
}

// MARK: - Range predicates

// d128_fitsInt64 / d128_fitsUInt64 report whether x is finite and lies within
// the target integer type's range, so a convertToInt64 / UInt64 cannot overflow.
// The comparison is on the real value against the closed interval [MIN, MAX].
// Because MIN and MAX are integers, MIN <= x <= MAX implies both floor(x) and
// ceil(x) are in range, so the converted result stays in range under EVERY
// rounding direction -- no rounding parameter is needed. A value strictly
// between MAX and MAX+1 therefore reports false even though truncation alone
// would fit: the conservative, rounding-independent guarantee. NaN / infinity
// report false; d128_fitsUInt64 also rejects negatives.
