// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U256MUL_H
#define DECIMAL128C_PRIMITIVE_U256MUL_H

#include <stdint.h>

#include "U256.h"

// The U256 mul family (PrimitiveLayer.md Section 4.2), in the D9 full segment grammar.
// The limb forms (operand-major, ascending per D23) are the uniform-API
// implementations; ops trap where the result must fit. mul_256_128x64 has no core
// consumer (the D21 test), so it is Primitive-interior only (PrimitiveLayer.md Section
// 3.4), consumed by mulPow10_256_256.
//
// In C: the wide products are built from 64x64->128 partial products summed by carry
// columns. Two backends (PrimitiveLayer.md Section 8.2): the native bodies accumulate
// the carry columns in unsigned __int128; the synth bodies (MSVC) form each 64x64->128
// partial with the umulFull leaf and track the column carry-out explicitly across
// dwords.

U256 mul_256_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1);
// Returns `x * y`, trapping if the result exceeds 2^256.
U256 mul_256_256x64(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int64_t y);
U256 mul_256_256x128(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1);
U256 mul_256_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3);

// Returns `x * y`; the result fits in 192 bits by construction.
//
// Primitive-interior helper (Section 3.4, D21 test): no core consumes it, so it
// has no limb form and is `internal` -- invisible outside the module.
U256 mul_256_128x64(int64_t xDw0, int64_t xDw1, int64_t y);

#endif
