// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL192_H
#define DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL192_H

#include <stdint.h>

#include "Quot128Residue.h"

// 3x3 recipmul kernel for x / 10^pow10 when the stripped dividend A = x >>
// (pow10 - 1) fits 3 limbs (A < 2^191), pow10 1..77. A narrowed sibling of the
// 4x4 divPow10_q128res_256_recipmul: the reciprocal M also fits 3 limbs, so
// the reciprocal multiply is a 192*192->384 comba, 9 64*64 macs against the
// 4x4's 16 (PrimitiveLayer.md D52). Same 128-bit quotient and classified
// residue. Backs Core's div_256_pow10_q128res dispatch when bitLen(x) <= 190 +
// pow10.
Quot128Residue divPow10_q128res_192_recipmul(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                             int pow10);

#endif
