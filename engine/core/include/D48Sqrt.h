// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48SQRT_H
#define DECIMAL128C_CORE_D48SQRT_H

// D48 square root (round-half-even) via the exact scaled integer floor root.

#include "D48.h"

// D48 square root (ties-to-even) via the exact scaled integer floor root.
D48 d48_sqrt(D48 x);

#endif
