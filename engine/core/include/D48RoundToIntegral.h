// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48ROUNDTOINTEGRAL_H
#define DECIMAL128C_CORE_D48ROUNDTOINTEGRAL_H

#include <stdint.h>

#include "D48.h"

// D48 round-to-integral (ties-to-away and toward-negative) and the exact D48 -> int64_t
// conversion used by the integer-exponent math kernels.

// Rounds x to an integral value, ties away from zero (the exp range reduction).
D48 d48_roundToIntegralTiesToAway(D48 x);

// floor(x): positive truncates toward zero; negative with any remainder steps
// one more negative (magnitude + 1).
D48 d48_roundToIntegralTowardNegative(D48 x);

// Returns x's exact integer value when x is an exact integer in int64_t range;
// otherwise the sentinel `INT64_MIN`.
int64_t d48_toLongOrMin(D48 x);

#endif
