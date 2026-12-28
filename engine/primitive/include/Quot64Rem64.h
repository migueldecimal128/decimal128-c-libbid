// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_QUOT64REM64_H
#define DECIMAL128C_PRIMITIVE_QUOT64REM64_H

#include <stdint.h>

// Division result aggregate: 64-bit quotient paired with 64-bit remainder.
//
// Stored as dword limbs (PrimitiveLayer.md D23): the field list -- names,
// types, declaration order (role-major, ascending) -- is the uniform
// cross-platform surface; constructors and typed accessors are
// platform-local spellings.
//
// Cross-platform shape (CrossPlatformArchitecture.md Section 5): Swift and C
// return this struct by value. The JVM ports have no Quot64Rem64: they use
// Quot128Rem64 for the 64-bit-quotient step.
typedef struct {
    int64_t quotDw0;
    int64_t remDw0;
} Quot64Rem64;

#endif
