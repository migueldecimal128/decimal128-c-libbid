// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128COMPOUND_H
#define DECIMAL128C_CORE_D128COMPOUND_H

// IEEE 754-2019 Section 9.2 compound(x, n) = (1+x)^n for x >= -1 and integer n.
// Form t = 1+x, reject x < -1, then raise t to the n -- never from a t rounded to 34
// digits, whose error the power multiplies by |n| (CompoundD48OnePlusXWorkOrder.md).
// Three cases by the digit span of 1 + x:
//   - at most 34 digits: t is an exact D128, so the D128 add and pown are already
//     correctly rounded (the fast path, and the common case for rates);
//   - 35..48 digits: t is exact in D48;
//   - more than 48: t is 1 + x rounded to odd at 48 digits, which keeps the side
//     of the dropped part for the final rounding in the directed modes.
// Past the fast path, t^n runs on pown's D48 bodies (n = 2 and n = -1 included,
// CX-3) and is rounded once; n = 1 is the single D128 add. x = -1 (t = 0) and the
// special classes are handled directly; a zero result carries the preferred
// exponent |n| * min(0, Q(x)), clamped to the exponent range.

#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754-2019 Section 9.2 compound(x, n) = (1 + x)^n for x >= -1 and integer
// n. Correctly rounded, except within the documented 1-ulp gap
// (CrossPlatformArchitecture.md, "Transcendental accuracy").
D128 d128_compound_rnd_ctxnull(D128 x, int n, Round rounding, Context *ctxnull);
D128 d128_compound_tte(D128 x, int n);
D128 d128_compound_rnd(D128 x, int n, Round rnd);
D128 d128_compound_ctx(D128 x, int n, Context *ctx);

#endif
