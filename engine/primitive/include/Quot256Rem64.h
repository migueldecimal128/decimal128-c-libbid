// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_QUOT256REM64_H
#define DECIMAL128C_PRIMITIVE_QUOT256REM64_H

#include <stdint.h>

#include "Compiler.h" // PRIM_ALWAYS_INLINE

// Result aggregate for the 256-bit division kernels: a 256-bit quotient
// magnitude paired with a 64-bit remainder.
//
// Stored as dword limbs (PrimitiveLayer.md D23): the field list -- names,
// types, declaration order (role-major, ascending) -- is the uniform
// cross-platform surface; constructors and typed accessors are
// platform-local spellings.
//
// Cross-platform shape (CrossPlatformArchitecture.md Section 5): Swift and C
// return this struct by value; Java and Kotlin value-return an immutable
// instance.
typedef struct {
    int64_t quotDw0;
    int64_t quotDw1;
    int64_t quotDw2;
    int64_t quotDw3;
    int64_t remDw0;
} Quot256Rem64;

PRIM_ALWAYS_INLINE Quot256Rem64 quot256Rem64_make(int64_t quotDw0, int64_t quotDw1, int64_t quotDw2,
                                                  int64_t quotDw3, int64_t remDw0) {
    Quot256Rem64 r = {.quotDw0 = quotDw0, .quotDw1 = quotDw1, .quotDw2 = quotDw2, .quotDw3 = quotDw3,
                      .remDw0 = remDw0};
    return r;
}

#endif
