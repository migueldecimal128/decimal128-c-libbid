// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U128DIVREM_H
#define DECIMAL128C_PRIMITIVE_U128DIVREM_H

#include <stdint.h>

#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + udiv128
#include "Quot128Rem128.h"
#include "Quot128Rem64.h"
#include "ReciprocalDivMG.h" // vReciprocal_64_128_mg, divRem_q64r128_192x128x64_v_mg (synth)
#include "Tier0.h"           // clz_int_64 (synth)
#include "U128.h"            // u128_pack / u128_unpack
#include "U128Arith.h"       // cmp_int_128x128, isZero_bool_128 (synth)
#include "Verify.h"

// The 128-bit divRem family (PrimitiveLayer.md Section 4.2, D15).
//
// In C: two backends (PrimitiveLayer.md Section 8.2). The native backend divides
// 128/128 directly via unsigned __int128; the synth backend (MSVC) follows the JVM/Go
// strategy -- a 64-bit divisor uses the 128/64 kernel, otherwise the quotient fits in
// 64 bits and is reached by one normalized DIV3BY2 step (Moller-Granlund) instead of
// native division.

// Returns (x / y, x % y) for a 64-bit divisor; y nonzero.
static inline Quot128Rem64 divRem_q128r64_128x64(int64_t xDw0, int64_t xDw1, int64_t y) {
    demand("division by zero", y != 0);
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 x = u128_pack(xDw0, xDw1);
    uint64_t uy = (uint64_t)y;
    U128 q = u128_unpack(x / uy);
    uint64_t r = (uint64_t)(x % uy);
    Quot128Rem64 result = {.quotDw0 = q.dw0, .quotDw1 = q.dw1, .remDw0 = (int64_t)r};
    return result;
#else
    uint64_t x0 = (uint64_t)xDw0, x1 = (uint64_t)xDw1, d = (uint64_t)y;
    uint64_t q1 = x1 / d;
    uint64_t r1 = x1 % d;
    uint64_t r0;
    uint64_t q0 = udiv128(&r0, r1, x0, d); // r1 < d guaranteed
    Quot128Rem64 result = {.quotDw0 = (int64_t)q0, .quotDw1 = (int64_t)q1, .remDw0 = (int64_t)r0};
    return result;
#endif
}

// Returns `(x / y, x % y)` for a 192-bit dividend `(xDw2:xDw1:xDw0)` and a 64-bit
// divisor, when the quotient fits 128 bits (PrimitiveLayer.md D54). Precondition:
// `xDw2 <u y`, which is exactly that bound and also excludes `y == 0`. Two quotient
// words, high first: one M&G reciprocal build + two DIV2BY1 steps.
static inline Quot128Rem64 divRem_q128r64_192x64(int64_t xDw0, int64_t xDw1, int64_t xDw2,
                                                 int64_t y) {
    // Native backend: the M&G steps (__int128 / uint64 is a library call on arm64,
    // measured slower). Synth backend: two chained udiv128 steps (MSVC _udiv128 is one
    // hardware divide).
    verify("quotient exceeds 128 bits", (uint64_t)xDw2 < (uint64_t)y);
#if DECIMAL128_NATIVE_UINT128
    uint64_t d = (uint64_t)y;
    int shift = clz_int_64(y);
    uint64_t dn = d << shift;
    int64_t v = vReciprocal_64_64_mg((int64_t)dn);
    uint64_t x0 = (uint64_t)xDw0, x1 = (uint64_t)xDw1, x2 = (uint64_t)xDw2;
    uint64_t u2 = x2, u1 = x1, u0 = x0;
    if (shift != 0) {
        u2 = (x2 << shift) | (x1 >> (64 - shift));
        u1 = (x1 << shift) | (x0 >> (64 - shift));
        u0 = x0 << shift;
    }
    Quot64Rem64 s1 = divRem_q64r64_128x64x64_v_mg((int64_t)u2, (int64_t)u1, (int64_t)dn, v);
    Quot64Rem64 s0 = divRem_q64r64_128x64x64_v_mg(s1.remDw0, (int64_t)u0, (int64_t)dn, v);
    Quot128Rem64 result = {.quotDw0 = s0.quotDw0, .quotDw1 = s1.quotDw0,
                           .remDw0 = (int64_t)((uint64_t)s0.remDw0 >> shift)};
    return result;
#else
    uint64_t d = (uint64_t)y, r;
    uint64_t q1 = udiv128(&r, (uint64_t)xDw2, (uint64_t)xDw1, d);
    uint64_t q0 = udiv128(&r, r, (uint64_t)xDw0, d);
    Quot128Rem64 result = {.quotDw0 = (int64_t)q0, .quotDw1 = (int64_t)q1, .remDw0 = (int64_t)r};
    return result;
#endif
}

// Returns (x / y, x % y); y nonzero (D15).
static inline Quot128Rem128 divRem_q128r128_128x128(int64_t xDw0, int64_t xDw1,
                                                    int64_t yDw0, int64_t yDw1) {
    demand("division by zero", !isZero_bool_128(yDw0, yDw1));
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 y = u128_pack(yDw0, yDw1);
    unsigned __int128 x = u128_pack(xDw0, xDw1);
    U128 q = u128_unpack(x / y);
    U128 r = u128_unpack(x % y);
    Quot128Rem128 result = {.quotDw0 = q.dw0, .quotDw1 = q.dw1, .remDw0 = r.dw0, .remDw1 = r.dw1};
    return result;
#else
    if (yDw1 == 0) {
        // Divisor < 2^64: delegate to the 128/64 kernel.
        Quot128Rem64 qr = divRem_q128r64_128x64(xDw0, xDw1, yDw0);
        Quot128Rem128 result = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1,
                                .remDw0 = qr.remDw0, .remDw1 = 0};
        return result;
    }
    // Divisor >= 2^64, so the quotient fits in 64 bits.
    if (cmp_int_128x128(xDw0, xDw1, yDw0, yDw1) < 0) {
        Quot128Rem128 result = {.quotDw0 = 0, .quotDw1 = 0, .remDw0 = xDw0, .remDw1 = xDw1};
        return result; // x < y: q = 0, r = x
    }

    uint64_t x0 = (uint64_t)xDw0, x1 = (uint64_t)xDw1;
    uint64_t y0 = (uint64_t)yDw0, y1 = (uint64_t)yDw1;
    int s = clz_int_64(yDw1); // 0..63

    uint64_t xn0, xn1, xn2, dn0, dn1;
    if (s == 0) {
        xn0 = x0; xn1 = x1; xn2 = 0;
        dn0 = y0; dn1 = y1;
    } else {
        int rs = 64 - s;
        xn0 = x0 << s;
        xn1 = (x1 << s) | (x0 >> rs);
        xn2 = x1 >> rs;
        dn0 = y0 << s;
        dn1 = (y1 << s) | (y0 >> rs);
    }

    int64_t v = vReciprocal_64_128_mg((int64_t)dn1, (int64_t)dn0);
    Quot64Rem128 res = divRem_q64r128_192x128x64_v_mg((int64_t)xn2, (int64_t)xn1, (int64_t)xn0,
                                                      (int64_t)dn1, (int64_t)dn0, v);

    // The normalized remainder is the true remainder shifted left by s.
    uint64_t remLo = (uint64_t)res.remDw0, remHi = (uint64_t)res.remDw1;
    if (s != 0) {
        int rs = 64 - s;
        remLo = (remLo >> s) | (remHi << rs);
        remHi = remHi >> s;
    }
    Quot128Rem128 result = {.quotDw0 = res.quotDw0, .quotDw1 = 0,
                            .remDw0 = (int64_t)remLo, .remDw1 = (int64_t)remHi};
    return result;
#endif
}

#endif
