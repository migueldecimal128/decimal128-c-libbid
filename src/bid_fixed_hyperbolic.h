// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_FIXED_HYPERBOLIC_H
#define DECIMAL128_C_LIBBID_FIXED_HYPERBOLIC_H

// sinh, cosh and tanh on the fixed-point e^x of bid_explog.h (expCore), asinh, acosh and atanh on
// its ln(1 + v) (lnCore), with short series near 0 and a 4-word binary floating point
// (bid_wide_arith_impl.h) between them. Ported from decimal128-c e8ef54e (FixedPointHyperbolic.c).
// It returns true with the correctly rounded result in *res and its flags in *pfpsf when its error
// bound decides the rounding, and false, with no result and no flags, when it does not; the caller
// then takes the wide-precision kernel (d128bid_wide_hyper).

#include "bid_wide.h"

// fn of x = (-1)^neg c 10^q, for the x that d128bid_wide_hyper takes and with |x| at least 10^-20
// (bid128_trig.c nudges smaller ones); tanh's |x| is below 100.
bool d128bid_fixed_hyper(WideHyper fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                         BID_UINT128 *res);

#endif
