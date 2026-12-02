// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_U320SQRT_H
#define DECIMAL128C_CORE_U320SQRT_H

// Exact integer floor square root for the D48 sqrt, separate from U256Sqrt's
// sqrtFloorScaled, which d128_sqrt keeps using. Scales the coefficient into a 95-96
// digit integer R whose exact floor root is 48 digits, then classifies the exact
// remainder. The root is the Newton isqrt_320 kernel (U320Isqrt).

#include "Residue.h"
#include "U320.h"

// Exact integer floor square root for the D48 sqrt (Swift Core/U320Sqrt.swift;
// kept separate from the shared U256 sqrtFloorScaled, which d128_sqrt keeps
// using unchanged).
typedef struct {
    int resultQExp;
    U320 s;
    Residue residue;
} SqrtFloor48;

SqrtFloor48 sqrtFloorScaled48(U192 coeff, int qExp, int digitLen);

#endif
