// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL256_H
#define DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL256_H

#include <stdint.h>

#include "Quot128Residue.h"

// Single reciprocal-multiply kernel for x / 10^pow10 (256-bit dividend,
// coefficient above 128 bits), pow10 1..77, returning the 128-bit quotient and
// the classified residue. One 256*256->512 multiply plus a shift, uniform
// across the whole range (PrimitiveLayer.md D47). Backs Core's
// div_256_pow10_q128res dispatch when the high half is nonzero.
Quot128Residue divPow10_q128res_256_recipmul(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                             int pow10);

#endif
