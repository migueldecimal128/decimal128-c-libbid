// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_QUOT256RESIDUE_H
#define DECIMAL128C_PRIMITIVE_QUOT256RESIDUE_H

#include <stdint.h>

#include "Residue.h"

// Result aggregate for the `div_*_pow10_q256res_*` family: a 256-bit
// quotient magnitude paired with the `Residue` categorizing the digits
// shifted out to the right (the remainder).
//
// Stored as dword limbs (PrimitiveLayer.md D23): the field list -- names,
// types, declaration order (role-major, ascending; non-limb scalars
// last) -- is the uniform cross-platform surface; constructors and typed
// accessors are platform-local spellings.
//
// Primitive-owned by the D11 shape rule since D17 made `Residue` a
// 2-bit Int: every field is a regime scalar. Cross-platform shape
// (CrossPlatformArchitecture.md Section 5): Swift and C return this struct by
// value; Java and Kotlin value-return under verified escape analysis,
// with measured fallback to fill-in.
typedef struct {
    int64_t quotDw0;
    int64_t quotDw1;
    int64_t quotDw2;
    int64_t quotDw3;
    Residue residue;
} Quot256Residue;

#endif
