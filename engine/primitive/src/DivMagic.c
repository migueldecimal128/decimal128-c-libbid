// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "DivMagic.h"

#include "Residue.h"
#include "U128Arith.h"    // shr_128_128, mul_128_128x128, sub_128_128x128
#include "U256Mul.h" // mul_256_128x128

Quot128Residue div1e1_q128res_128_magic(int64_t xDw0, int64_t xDw1) {
    // magic = 0xCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCCD, shift = 3.
    const int64_t magicLo = (int64_t)0xCCCCCCCCCCCCCCCDULL;
    const int64_t magicHi = (int64_t)0xCCCCCCCCCCCCCCCCULL;
    const int shift = 3;

    // High 128 bits of x * magic, then >> 3, is the quotient.
    U256 prod = mul_256_128x128(xDw0, xDw1, magicLo, magicHi);
    U128 quot = shr_128_128(prod.dw2, prod.dw3, shift);
    U128 prod10 = mul_128_128x128(quot.dw0, quot.dw1, 10, 0);
    U128 diff = sub_128_128x128(xDw0, xDw1, prod10.dw0, prod10.dw1);
    Residue residue = residueFromDecimalDigit((int)diff.dw0);

    Quot128Residue result = {.quotDw0 = quot.dw0, .quotDw1 = quot.dw1, .residue = residue};
    return result;
}
