// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48COMPARE_H
#define DECIMAL128C_CORE_D48COMPARE_H

// Magnitude comparison over D48: -1 / 0 / +1. The scientific exponents are compared
// first (exact for nonzero values), so any exponent gap is safe; alignment then needs
// at most 47 extra digits.

#include "D48.h"

// Magnitude comparison over D48: -1 / 0 / +1.
int d48_cmpMag(D48 x, D48 y);

#endif
