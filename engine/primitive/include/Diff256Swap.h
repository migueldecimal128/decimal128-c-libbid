// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIFF256SWAP_H
#define DECIMAL128C_PRIMITIVE_DIFF256SWAP_H

#include <stdbool.h>
#include <stdint.h>

// Result aggregate for the 256-bit subAbs family (PrimitiveLayer.md D2): the
// absolute difference |x - y| paired with a flag reporting whether the
// operands were swapped (i.e. y > x).
//
// Stored as dword limbs (PrimitiveLayer.md D23): the field list -- names,
// types, declaration order (role-major, ascending; non-limb scalars
// last) -- is the uniform cross-platform surface; constructors and typed
// accessors are platform-local spellings.
//
// Cross-platform shape (CrossPlatformArchitecture.md Section 5): Swift and C
// return this struct by value; Java and Kotlin value-return under
// verified escape analysis, with measured fallback to fill-in.
typedef struct {
    int64_t diffDw0;
    int64_t diffDw1;
    int64_t diffDw2;
    int64_t diffDw3;
    bool swap;
} Diff256Swap;

#endif
