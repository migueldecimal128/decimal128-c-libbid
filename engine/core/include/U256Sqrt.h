// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_U256SQRT_H
#define DECIMAL128C_CORE_U256SQRT_H

// Exact integer floor square root over U256, for the D128 squareRoot (the D48 sqrt has
// its own, U320Sqrt). It scales the coefficient into a 75-76 digit integer R whose
// exact floor root is 38 digits, then rounds from the exact remainder.

#include "Residue.h"
#include "U128.h"
#include "U256.h"

// Exact integer floor square root over U256, shared by D128 squareRoot. Scales
// the coefficient to a 75-76 digit integer R whose exact floor root is 38
// digits, then derives the round residue from the exact remainder.
typedef struct {
    int resultQExp;
    U256 s;
    Residue residue;
} SqrtFloor;

SqrtFloor sqrtFloorScaled(U128 coeff, int qExp, int digitLen);

// Exact integer floor square root: returns the unique `s` with
// `s^2 <= R < (s+1)^2`. Integer Newton -- one unconditional step from the seed
// makes the iterate an overestimate (the integer-Newton invariant
// `x >= floor(sqrtR)`), then it descends until it stops decreasing. A
// bidirectional +/-1 pin makes the exact-floor guarantee independent of any
// seed/rounding edge case.
U256 isqrtFloor(U256 r);

#endif
