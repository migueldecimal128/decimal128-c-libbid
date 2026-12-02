// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48FMA_H
#define DECIMAL128C_CORE_D48FMA_H

#include <stdbool.h>

#include "D48.h"
#include "U320.h"

// D48 fused multiply-add (ties-to-even): x*y + c with one rounding.
D48 d48_fma(D48 x, D48 y, D48 c);

// prod + c for an exact wide product (sign, qExp, U320 coefficient) and a value
// c, rounded once. Also exp's range reduction x - n*ln10.
D48 d48_addWide(bool prodSign, int prodQ, U320 prodCoeff, bool cSign, int cQ, U320 cCoeff);

#endif
