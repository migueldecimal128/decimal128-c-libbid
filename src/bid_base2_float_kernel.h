// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_BASE2_FLOAT_KERNEL_H
#define DECIMAL128_C_LIBBID_BASE2_FLOAT_KERNEL_H

#include "bid_fixed.h"

#include "Finalize.h"

// (z + the residue) * 10^e, rounded, with every flag.
BID_UINT128 d128bid_wide_result(bool neg, u128 z, int e, Residue residue, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// z * 10^e10 and a fraction after it that is neither 0 nor a half, rounded, with every flag (decimal128-c's
// roundFixed): for the fixed-point paths, whose results can be subnormal.
PRIM_ALWAYS_INLINE BID_UINT128 d128bid_fixed_rounded(bool neg, u128 z, bool aboveHalf, int e10, _IDEC_round rnd_mode,
                                                     _IDEC_flags *pfpsf) {
    return d128bid_wide_result(neg, z, e10, aboveHalf ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rnd_mode, pfpsf);
}

// A result very slightly above (or below) c * 10^q in magnitude, by less than a tenth of a unit in the 34th digit.
BID_UINT128 d128bid_nudge(bool neg, u128 c, int q, bool above, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// x^y for x = c 10^q other than 1, with |y ln x| below 2^15. Not for an exact result or one half way
// between two.
BID_UINT128 d128bid_base2FloatPow(bool resultNeg, u128 c, int q, bool yneg, u128 yc, int yq, _IDEC_round rnd_mode,
                             _IDEC_flags *pfpsf);

// fn is one of the FIXED_EXPs, and |x| = c 10^q is below 10^5, and for FIXED_EXPM1 not below 2^-16. Not for an
// exact result.
BID_UINT128 d128bid_base2FloatExp(FixedFn fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// |x| = c * 10^q, nonzero. For gamma: at a negative x, frac = fracC * 10^fracQ is the
// distance to the nearest integer, not 0, and odd says whether floor |x| is odd.
BID_UINT128 d128bid_base2FloatGamma(bool log, bool xneg, u128 c, int q, u128 fracC, int fracQ, bool odd,
                               _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_base2FloatErf(bool complement, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// Not for |x| below 10^-21.
typedef enum { TRIG_FUNCTION_SIN, TRIG_FUNCTION_COS, TRIG_FUNCTION_TAN } TrigFunction;
BID_UINT128 d128bid_base2FloatTrig(TrigFunction fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// Every result is inexact; y / x is not below 10^-41 unless y is 0 or left is true.
typedef enum { ARC_FUNCTION_ATAN2, ARC_FUNCTION_ASIN, ARC_FUNCTION_ACOS } ArcFunction;
BID_UINT128 d128bid_base2FloatAngle(ArcFunction fn, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, _IDEC_round rnd_mode,
                               _IDEC_flags *pfpsf);

// Not for |x| below 10^-21, exact results, or where there is none.
typedef enum { HYPERBOLIC_FUNCTION_SINH, HYPERBOLIC_FUNCTION_COSH, HYPERBOLIC_FUNCTION_TANH, HYPERBOLIC_FUNCTION_ASINH, HYPERBOLIC_FUNCTION_ACOSH, HYPERBOLIC_FUNCTION_ATANH } HyperbolicFunction;
BID_UINT128 d128bid_base2FloatHyperbolic(HyperbolicFunction fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#endif
