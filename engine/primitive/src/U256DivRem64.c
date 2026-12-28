// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "U256DivRem64.h"

#include "Native128.h"        // DECIMAL128_NATIVE_UINT128 + udiv128
#include "ReciprocalDivMG.h"  // vReciprocal_64_64_mg, divRem_q64r64_128x64x64_v_mg
#include "Tier0.h"            // clz_int_64
#include "Verify.h"

// Returns `(x / y0, x % y0)` -- the simple-division unit
// (PrimitiveLayer.md D3, Section 4.4), full 256/64 quotient and 64-bit
// remainder, divisor nonzero.
Quot256Rem64 divRem_q256r64_256x64(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                   int64_t y0) {
    // For a 33-64-bit divisor the Moller-Granlund Algorithm 4 arm builds one
    // reciprocal and issues four DIV2BY1 steps; narrower divisors (<= 32 bits) keep
    // the native unsigned __int128 per-limb divide: the carry stays below y, so every
    // quotient limb fits 64 bits.
    uint64_t y = (uint64_t)y0;
    if (y == 0) {
        impossible("division by zero");
    }
    if (y == 1) {
        Quot256Rem64 id = {.quotDw0 = xDw0, .quotDw1 = xDw1, .quotDw2 = xDw2, .quotDw3 = xDw3,
                           .remDw0 = 0};
        return id;
    }

    // 33–64-bit divisor: Möller–Granlund Algorithm 4 (DIV2BY1). The normalization
    // shift <= 31, so the top normalized limb u4 < dn (the DIV2BY1 precondition).
    if ((y >> 32) != 0) {
        int shift = clz_int_64((int64_t)y);  // 0..31
        uint64_t dn = (shift == 0) ? y : (y << shift);  // normalized, top bit set
        int64_t v = vReciprocal_64_64_mg((int64_t)dn);

        uint64_t x0 = (uint64_t)xDw0, x1 = (uint64_t)xDw1;
        uint64_t x2 = (uint64_t)xDw2, x3 = (uint64_t)xDw3;
        uint64_t u0, u1, u2, u3, u4;
        if (shift == 0) {
            u0 = x0; u1 = x1; u2 = x2; u3 = x3; u4 = 0;
        } else {
            int rs = 64 - shift;
            u0 = x0 << shift;
            u1 = (x1 << shift) | (x0 >> rs);
            u2 = (x2 << shift) | (x1 >> rs);
            u3 = (x3 << shift) | (x2 >> rs);
            u4 = x3 >> rs;
        }

        // One DIV2BY1 per quotient limb, high to low; running remainder starts at
        // the top normalized limb (< dn) and stays < dn after each step.
        uint64_t mr = u4;
        Quot64Rem64 s3 = divRem_q64r64_128x64x64_v_mg((int64_t)mr, (int64_t)u3, (int64_t)dn, v);
        uint64_t mq3 = (uint64_t)s3.quotDw0; mr = (uint64_t)s3.remDw0;
        Quot64Rem64 s2 = divRem_q64r64_128x64x64_v_mg((int64_t)mr, (int64_t)u2, (int64_t)dn, v);
        uint64_t mq2 = (uint64_t)s2.quotDw0; mr = (uint64_t)s2.remDw0;
        Quot64Rem64 s1 = divRem_q64r64_128x64x64_v_mg((int64_t)mr, (int64_t)u1, (int64_t)dn, v);
        uint64_t mq1 = (uint64_t)s1.quotDw0; mr = (uint64_t)s1.remDw0;
        Quot64Rem64 s0 = divRem_q64r64_128x64x64_v_mg((int64_t)mr, (int64_t)u0, (int64_t)dn, v);
        uint64_t mq0 = (uint64_t)s0.quotDw0; mr = (uint64_t)s0.remDw0;

        uint64_t mremainder = (shift == 0) ? mr : (mr >> shift);
        Quot256Rem64 mres = {.quotDw0 = (int64_t)mq0, .quotDw1 = (int64_t)mq1,
                             .quotDw2 = (int64_t)mq2, .quotDw3 = (int64_t)mq3,
                             .remDw0 = (int64_t)mremainder};
        return mres;
    }

    // <= 32-bit divisor: each running remainder r < y <= 2^32, so every
    // (r : x_i) / y quotient fits 64 bits (the udiv128 contract).
    uint64_t q3 = (uint64_t)xDw3 / y;
    uint64_t r = (uint64_t)xDw3 % y;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 acc;
    acc = ((unsigned __int128)r << 64) | (uint64_t)xDw2;
    uint64_t q2 = (uint64_t)(acc / y);
    r = (uint64_t)(acc % y);
    acc = ((unsigned __int128)r << 64) | (uint64_t)xDw1;
    uint64_t q1 = (uint64_t)(acc / y);
    r = (uint64_t)(acc % y);
    acc = ((unsigned __int128)r << 64) | (uint64_t)xDw0;
    uint64_t q0 = (uint64_t)(acc / y);
    r = (uint64_t)(acc % y);
#else
    uint64_t q2 = udiv128(r, (uint64_t)xDw2, y, &r);
    uint64_t q1 = udiv128(r, (uint64_t)xDw1, y, &r);
    uint64_t q0 = udiv128(r, (uint64_t)xDw0, y, &r);
#endif

    Quot256Rem64 result = {.quotDw0 = (int64_t)q0, .quotDw1 = (int64_t)q1, .quotDw2 = (int64_t)q2,
                           .quotDw3 = (int64_t)q3, .remDw0 = (int64_t)r};
    return result;
}
