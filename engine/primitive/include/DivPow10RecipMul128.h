// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL128_H
#define DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL128_H

// Single reciprocal-multiply kernel for x / 10^pow10 (128-bit dividend), pow10 1..38,
// returning the quotient and a classified residue: one 128x128->256 multiply plus a
// shift, uniform across the whole range. Backs the Core divPow10 dispatch for
// pow10 >= 2 (pow10 == 1 keeps the divide-by-10 magic). M = ceil(2^S / 5^k) with
// S = S128 + 128: multiplying the 2^(k-1)-stripped dividend by M and shifting right by
// S yields 2*(x / 10^k) -- stripping one bit short of 2^k deliberately keeps the
// half-ulp bit as the LSB. Both tables are 1-based (index 0 unused).

#include <stdint.h>

#include "Quot128Residue.h"

// Single reciprocal-multiply kernel for x / 10^pow10 (128-bit dividend), pow10
// 1..38, returning the quotient and the classified residue. One 128*128->256
// multiply plus a shift, uniform across the whole range. Backs Core's divPow10
// dispatch for pow10 >= 2 (pow10 == 1 keeps the divide-by-10 magic).
Quot128Residue divPow10_q128res_128_recipmul(int64_t xDw0, int64_t xDw1, int pow10);

#endif
