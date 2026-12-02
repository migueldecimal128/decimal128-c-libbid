// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128EXPD48_H
#define DECIMAL128C_CORE_D128EXPD48_H

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "D48.h"
#include "Round.h"
#include "U320.h"

// exp / exp10 over the 48-digit D48 domain: range reduction, then exp(r) = exp(r/8)^8
// via the [12/12] Pade kernel (D48ExpConstants) and three squarings; exp's reduction
// uses ln10 at 90 digits in U320. Then the rounding of the result into D128
// (finalizeScaled), with the tiny-argument rule behind the boundary test.

// A D48 value z scaled by 10^n: the exp / exp10 result before the final round.
typedef struct {
    D48 z;
    int n;
} Scaled;

// exp(x) = z*10^n via range reduction + [12/12] Pade of r/8 + three squarings.
// The caller has checked sciExp(x) < 6, so n = round(x/ln10) is small.
Scaled expScaled_d48(D128 x);

// 10^xd = z*10^n for a non-integer xd with |round(xd)| <= 6200.
Scaled exp10Scaled_d48(D48 xd);

// Error bound of the D48 exp / exp10 kernels in units of the last digit: the
// measured maximum on transc_truth.txt is 42 (test_d48_bounds); x250 slack.
extern const U320 E_EXP_D48;

// +/-exp(z)^8 scaled by 10^n, rounded once into decimal128; a non-special exp /
// exp10 / pow / large-n pown result is irrational, hence Inexact. `sign` is the
// result's sign: false except for pown of a negative base to an odd large n
// (PownLargeNWorkOrder.md LN-5).
D128 finalizeScaled(bool sign, D48 e, int n, Round rounding, Context *ctxnull);

bool ambiguousScaled(Scaled s, U320 e);

// +/-10^xd when it needs no kernel: an exact integer power, or certain overflow /
// underflow. false (no result) otherwise. `sign` as for finalizeScaled.
bool exp10Trivial(bool sign, D48 xd, Round rounding, Context *ctxnull, D128 *out);

// exp(x) for a finite non-zero x. Results within 10^4 units of a rounding
// boundary go to the tiny-argument rule; one it doesn't decide is rounded as
// is (the documented 1-ulp gap, CrossPlatformArchitecture.md).
D128 expImplFNZ_d48(D128 x, Round rounding, Context *ctxnull);
D128 exp10ImplFNZ_d48(D128 x, Round rounding, Context *ctxnull);

// 10^xd for a D48 argument, rounded once (the exp10 entry; also tests).
D128 d128_exp10_from_d48(D48 xd, Round rounding, Context *ctxnull);

#endif
