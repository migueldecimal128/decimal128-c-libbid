// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIVPOW10BARRETT_H
#define DECIMAL128C_PRIMITIVE_DIVPOW10BARRETT_H

// The 128- and 256-bit exact-remainder Barrett pow10 unit (D20). Divides a U128 or U256
// by 10^k (k in 1..BARRETT_POW10_MAX), returning the full quotient and the exact 64-bit
// remainder. 10^k = 2^k * 5^k: the 2^k part is a shift, the 5^k part is Barrett
// reduction over the tabulated reciprocals. The residue-classifying entries (D42) wrap
// these for the Core divPow10 dispatch.

#include <stdint.h>

#include "Quot128Rem64.h"
#include "Quot128Residue.h"
#include "Quot256Rem64.h"
#include "Quot256Residue.h"

// Largest pow10/pow5 covered by the mu table.
#define BARRETT_POW10_MAX 13

Quot128Rem64 divPow10_q128r64_128_barrett(int64_t xDw0, int64_t xDw1, int pow10);

// x / 10^pow10 (256-bit dividend) with the exact 64-bit remainder.
Quot256Rem64 divPow10_q256r64_256_barrett(
        int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int pow10);

// Residue-classifying entries (D42): divide and classify the discarded
// remainder in one call, returning Quot*Residue directly (the D17 shape).
// The q256res entry backs the Core div_256_pow10_q256res chunk loop; the
// Rem-returning entries above remain for the chunk loop and any exact-remainder
// need.

// x / 10^pow10 (128-bit dividend): quotient + classified residue.
Quot128Residue divPow10_q128res_128_barrett(int64_t xDw0, int64_t xDw1, int pow10);

// x / 10^pow10 (256-bit dividend): 256-bit quotient + classified residue.
Quot256Residue divPow10_q256res_256_barrett(
        int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int pow10);

#endif
