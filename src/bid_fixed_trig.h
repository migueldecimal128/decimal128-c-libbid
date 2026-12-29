// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_FIXED_TRIG_H
#define DECIMAL128_C_LIBBID_FIXED_TRIG_H

// sin, cos, tan, asin, acos, atan and atan2 in fixed point, ported from decimal128-c c8ddff1,
// 4c4a943, 853412f and e54a7fb (core/src/FixedPointTrig.c). sin and cos of pi g come from a table
// of step 1/1024 and short series in 192 bits (for g below 2^-12 the series alone, on pi g
// normalized), tan and cot as sin times a Newton reciprocal of cos and the reverse. The inverse
// functions are the angle of a point (x, y), from a table of atan((2j + 1)/128), j from 0 to 63,
// one division and a short series (for y/x below 2^-11 the series alone); asin and acos through the
// root of 1 - a^2 by a Newton reciprocal root. Each returns true with the correctly rounded result
// in *res and its flags in *pfpsf when its error bound decides the rounding, and false, with no
// result and no flags, when it does not; the caller then takes the base-2 float kernel
// (d128bid_base2FloatTrig, d128bid_base2FloatAngle).

#include "bid_base2_float_kernel.h"

// The half-revolution kernels: sin, cos, tan and cot of pi g, for g in (0, 1/4].
typedef enum { TRIG_PI_FUNCTION_SIN, TRIG_PI_FUNCTION_COS, TRIG_PI_FUNCTION_TAN, TRIG_PI_FUNCTION_COT } TrigPiFunction;

// sin, cos or tan of x = (-1)^xneg c 10^q, |x| at least 10^-20 and, for q above 0, c 10^q below
// 2^128: |x| / pi with 512 bits of 1/pi, its integer part split off exactly and its fraction folded
// to g in (0, 1/4], then the half-revolution kernels. The bits a fraction loses near a multiple of
// pi/2 narrow the rounding window, so that a result it cannot decide goes to the wide-precision
// kernel.
bool d128bid_fixed_trig(BID_UINT128 *res, TrigFunction fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode,
                        _IDEC_flags *pfpsf);

// The same for |x| from 10^-20 to below 10^-3, in a 4-word binary floating point and a window of
// 130 bits, for the short x whose series' first terms are exact in 34 digits and so leave the result
// too near a rounding boundary for d128bid_fixed_trig.
bool d128bid_fixed_trig_near_zero(BID_UINT128 *res, TrigFunction fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode,
                                  _IDEC_flags *pfpsf);

// The angle of the point (xc, yc 10^q) or, if left, (-xc, yc 10^q), yc and xc nonzero, in radians
// or, if pi, in half-revolutions, times 10^e10, with the sign neg. q from -73 to 73.
bool d128bid_fixed_angle(BID_UINT128 *res, bool pi, bool neg, bool left, u128 yc, u128 xc, int q, int e10,
                         _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// asin (or acos, if acos) of a = (-1)^neg c 10^q, |a| from 10^-74 to below 1, in radians or, if pi,
// in half-revolutions.
bool d128bid_fixed_arc_sin_cos(BID_UINT128 *res, bool acos, bool pi, bool neg, u128 c, int q, _IDEC_round rnd_mode,
                               _IDEC_flags *pfpsf);

// asin (if asin) or atan of t = (yc / xc) 10^q, |t| from 10^-41 to below 10^-3, with the sign neg, in
// a 4-word binary floating point and a window of 130 bits, for the short t that leave the result
// too near a rounding boundary for d128bid_fixed_angle and d128bid_fixed_arc_sin_cos.
bool d128bid_fixed_arc_near_zero(BID_UINT128 *res, bool asin, bool neg, u128 yc, u128 xc, int q,
                                 _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#endif
