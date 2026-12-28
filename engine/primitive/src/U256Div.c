// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "U256Div.h"

#include "Residue.h"            // residueFromRemainderDivisor_128
#include "U128Arith.h"          // cmp_int_128x128, isZero_bool_128
#include "U128DivRem.h"         // divRem_q128r128_128x128, divRem_q128r64_192x64
#include "U256.h"               // U256 type
#include "U256DivMG.h"          // div_256_128_q128r128_mg, div_256_128_q256r128_mg
#include "U256DivRem64.h"       // divRem_q256r64_256x64
#include "Verify.h"

Quot256Rem128 u256DivRem128(U256 x, U128 y) {
    if (y.dw1 == 0) { // divisor fits in 64 bits
        Quot256Rem64 qr = divRem_q256r64_256x64(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0);
        Quot256Rem128 r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1, .quotDw2 = qr.quotDw2,
                           .quotDw3 = qr.quotDw3, .remDw0 = qr.remDw0, .remDw1 = 0};
        return r;
    }
    if (isZero_bool_128(x.dw2, x.dw3)) { // x fits in 128 bits
        if (cmp_int_128x128(x.dw0, x.dw1, y.dw0, y.dw1) < 0) {
            Quot256Rem128 r = {.quotDw0 = 0, .quotDw1 = 0, .quotDw2 = 0, .quotDw3 = 0,
                               .remDw0 = x.dw0, .remDw1 = x.dw1};
            return r;
        }
        Quot128Rem128 qr = divRem_q128r128_128x128(x.dw0, x.dw1, y.dw0, y.dw1);
        Quot256Rem128 r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1, .quotDw2 = 0,
                           .quotDw3 = 0, .remDw0 = qr.remDw0, .remDw1 = qr.remDw1};
        return r;
    }
    // x > 2^128 and y > 2^64: Möller–Granlund reciprocal divide, full quotient
    // (the sqrt caller consumes the whole U256 quotient; the <=128-bit
    // divide path is intercepted earlier in u256DivRem_128).
    return div_256_128_q256r128_mg(x, y);
}

Quot128Rem128 u256DivRem_128(U256 x, U128 y) {
    // The D128 divide path (quotient <= 128 bits by contract) routes a one-word
    // divisor through the 192/64 primitive (D54) and its class-N case
    // (x > 2^128, y > 2^64) through the branch-light 2-step M&G divide;
    // sqrt reaches the wide-quotient loop via u256DivRem128 directly.
    if (y.dw1 == 0) {
        // The 128-bit quotient bound means x.dw3 == 0 and x.dw2 <u y, so two
        // chained 128/64 steps suffice.
        verify("quotient exceeds 128 bits", x.dw3 == 0 && (uint64_t)x.dw2 < (uint64_t)y.dw0);
        Quot128Rem64 qr = divRem_q128r64_192x64(x.dw0, x.dw1, x.dw2, y.dw0);
        Quot128Rem128 r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1,
                           .remDw0 = qr.remDw0, .remDw1 = 0};
        return r;
    }
    if (!isZero_bool_128(x.dw2, x.dw3)) {
        return div_256_128_q128r128_mg(x, y);
    }
    Quot256Rem128 qr = u256DivRem128(x, y);
    verify("", (qr.quotDw2 | qr.quotDw3) == 0);
    Quot128Rem128 r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1,
                       .remDw0 = qr.remDw0, .remDw1 = qr.remDw1};
    return r;
}

Quot128Residue u256DivResidue_128(U256 x, U128 y) {
    Quot128Rem128 qr = u256DivRem_128(x, y);
    Residue residue = residueFromRemainderDivisor_128(qr.remDw0, qr.remDw1, y.dw0, y.dw1);
    Quot128Residue r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1, .residue = residue};
    return r;
}
