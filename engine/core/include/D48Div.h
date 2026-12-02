// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48DIV_H
#define DECIMAL128C_CORE_D48DIV_H

// D48 divide (round-half-even): the numerator is scaled so the quotient lands in
// [10^47, 10^49) -- 48 or 49 digits -- and the full U320 quotient goes to
// d48_finalize_320, which scales the 49-digit case down. So the result always has
// exactly 48 digits, exact quotients included. The division is the 320/160 MG kernel.

#include "D48.h"

// D48 divide (round-half-even); y must be nonzero.
D48 d48_divide(D48 x, D48 y);

#endif
