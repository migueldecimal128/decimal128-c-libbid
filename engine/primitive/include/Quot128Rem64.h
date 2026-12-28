// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_QUOT128REM64_H
#define DECIMAL128C_PRIMITIVE_QUOT128REM64_H

#include <stdint.h>

// Division result aggregate: quotient magnitude paired with remainder.
//
// Stored as dword limbs (PrimitiveLayer.md D23): the field list -- names,
// types, declaration order (role-major, ascending) -- is the uniform
// cross-platform surface; constructors and typed accessors are
// platform-local spellings.
//
// Cross-platform shape (CrossPlatformArchitecture.md Section 5): Swift and C
// return this struct by value; Java and Kotlin fill a caller-supplied mutable
// instance (fill-in, PrimitiveLayer.md Section 6.4).
typedef struct {
    int64_t quotDw0;
    int64_t quotDw1;
    int64_t remDw0;
} Quot128Rem64;

#endif
