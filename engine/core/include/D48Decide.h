// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48DECIDE_H
#define DECIMAL128C_CORE_D48DECIDE_H

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "D48.h"
#include "Round.h"
#include "U128.h"
#include "U320.h"

// D48 decision helpers: the rounding-boundary test that gates the exact rules, the
// exact-result emitter, the tiny-argument rule, the Inexact signal, and the one
// rounding of a D48 result into decimal128 (finalizeD48_ctxnull). There is no slow
// path: an ambiguous D48 result that no exact rule decides is rounded as is -- the
// documented 1-ulp gap (CrossPlatformArchitecture.md Section 12, "Transcendental
// Accuracy").

// True if a value R = coeff*10^qExp, known only to within +-e units of its last
// digit, could round differently into decimal128 than R itself: the digits that
// rounding drops (to 34 digits, or further in the subnormal range) lie within e
// of 0, of half a unit, or of a whole unit. e == 0 means R is exact.
bool d48_ambiguous(U320 coeff, int qExp, U320 e);

// Emit an exact result c*10^q (c with trailing zeros stripped) at the exponent
// closest to `preferred`: pad zeros toward it, at most to 34 digits and not
// below Etiny (IEEE 754-2019 Section 5.2 / the D128 ops' preferred-exponent rule).
D128 d48_exactWithPreferred(bool sign, U128 cIn, int qIn, int preferred, Round rounding, Context *ctxnull);

// Signal Inexact on a result whose D48 value happened to land on a decimal128
// point although the true value is not exact (its tail fell below 48 digits).
D128 d48_forceInexact(D128 d, Context *ctxnull);

// The tiny-argument rule: e^u for sciExp(u) < TINY_SCI_EXP is decided by u's
// sign (d48_onePlusTiny). exp10 and pow test their base-10 argument against
// TINY_SCI_EXP - 1 (u*ln10, ln10 < 10).
//
// onePlusTiny is the correct rounding of e^u = 1 + u + u^2/2 + ... exactly when
// -5*10^-35 < u < 5*10^-34 (below one the grid step is 10^-34, above it
// 10^-33), so |u| < 10^-35 is the widest decade that holds for both signs
// (measured in D48SwiftWorkOrder.md Phase 0).
#define TINY_SCI_EXP (-35)

// e^u for a tiny u (see TINY_SCI_EXP): 1 + u, decided by u's sign alone.
// Rounds 1+ (just above one) or 1- (just below) into decimal128.
D128 d48_onePlusTiny(bool positive, Round rounding, Context *ctxnull);

// round(v +/- tiny) for an exact value v = +/-coeff*10^qExp (coeff != 0, below
// 10^77): v moved toward +inf (`up`) or -inf by less than any ulp, rounded once into
// decimal128, Inexact (LogP1ExpM1WorkOrder.md Section 3, the nudge helper;
// d48_onePlusTiny is v = 1). v may be a decimal128 point, a midpoint, or any
// other value. coeff is first scaled to at least 35 digits, so the final round
// always drops a digit; the tiny is then a residue below coeff's last digit:
// magnitude up is coeff + (0, 1/2), magnitude down (coeff - 1) + (1/2, 1).
D128 d48_nudge_320(bool sign, int qExp, U320 coeffIn, bool up, Round rounding, Context *ctxnull);

// d48_ambiguous on a D48 result with e in units of its 48th significant digit:
// the coefficient is padded to 48 digits first, so the test does not depend on
// how many trailing zeros the D48 operation left.
bool d48_ambiguous48(D48 r, U320 e);

// Round a D48 result once into decimal128.
D128 finalizeD48_ctxnull(D48 r, Round rounding, Context *ctxnull);

#endif
