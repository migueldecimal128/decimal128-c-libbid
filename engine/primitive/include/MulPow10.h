// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_MULPOW10_H
#define DECIMAL128C_PRIMITIVE_MULPOW10_H

#include <stdint.h>

#include "U128.h"
#include "U256.h"

// The mulPow10 family (PrimitiveLayer.md D4): multiply by 10^pow10, table-driven over
// the D128_POW10 store (10^0..10^38 as two-dword entries, 10^39..10^77 as four-dword
// entries read through pow10_256_dw0..3), dispatching by result width and operand
// magnitude, and trapping where the result must fit. The Int exponent operand is
// implied by the op name.

U128 mulPow10_128_128(int64_t xDw0, int64_t xDw1, int pow10);
U256 mulPow10_256_128(int64_t xDw0, int64_t xDw1, int pow10);
U256 mulPow10_256_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int pow10);

#endif
