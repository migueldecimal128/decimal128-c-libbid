// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "U256DivMG.h"

#include "ReciprocalDivMG.h"  // vReciprocal_64_128_mg, divRem_q64r128_192x128x64_v_mg
#include "Tier0.h"            // clz_int_64
#include "U128Arith.h"        // cmp_int_128x128
#include "Verify.h"

// M&G 256/128 division for the D128 divide: x > 2^128, y > 2^64,
// quotient <= 2^128 (divide contract). One reciprocal build + two DIV3BY2 steps.
Quot128Rem128 div_256_128_q128r128_mg(U256 x, U128 y) {
    verify("", y.dw1 != 0);

    int shift = clz_int_64(y.dw1);  // 0..63 (y.dw1 != 0)
    uint64_t y0 = (uint64_t)y.dw0, y1 = (uint64_t)y.dw1;
    uint64_t d0, d1;
    if (shift == 0) {
        d0 = y0; d1 = y1;
    } else {
        d0 = y0 << shift;  // normalized, top bit set
        d1 = (y1 << shift) | (y0 >> (64 - shift));
    }
    int64_t v = vReciprocal_64_128_mg((int64_t)d1, (int64_t)d0);

    uint64_t x0 = (uint64_t)x.dw0, x1 = (uint64_t)x.dw1;
    uint64_t x2 = (uint64_t)x.dw2, x3 = (uint64_t)x.dw3;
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
    verify("quotient exceeds 128 bits", u4 == 0);
    // Running remainder = top 128 bits of the normalized dividend; < d (qh == 0).
    verify("quotient exceeds 128 bits (qh)",
           cmp_int_128x128((int64_t)u2, (int64_t)u3, (int64_t)d0, (int64_t)d1) < 0);

    Quot64Rem128 s1 = divRem_q64r128_192x128x64_v_mg(
        (int64_t)u3, (int64_t)u2, (int64_t)u1, (int64_t)d1, (int64_t)d0, v);
    uint64_t qHi = (uint64_t)s1.quotDw0;
    uint64_t remLo = (uint64_t)s1.remDw0, remHi = (uint64_t)s1.remDw1;

    Quot64Rem128 s2 = divRem_q64r128_192x128x64_v_mg(
        (int64_t)remHi, (int64_t)remLo, (int64_t)u0, (int64_t)d1, (int64_t)d0, v);
    uint64_t qLo = (uint64_t)s2.quotDw0;
    remLo = (uint64_t)s2.remDw0;
    remHi = (uint64_t)s2.remDw1;

    uint64_t remainderLo, remainderHi;
    if (shift == 0) {
        remainderLo = remLo; remainderHi = remHi;
    } else {
        remainderLo = (remLo >> shift) | (remHi << (64 - shift));
        remainderHi = remHi >> shift;
    }
    Quot128Rem128 res = {.quotDw0 = (int64_t)qLo,
                         .quotDw1 = (int64_t)qHi,
                         .remDw0 = (int64_t)remainderLo,
                         .remDw1 = (int64_t)remainderHi};
    return res;
}

// Full-quotient M&G 256/128 division: x > 2^128, y > 2^64, quotient up to
// ~192 bits. The sqrt / D38 callers consume the whole U256 quotient (unlike the
// divide path's <=128-bit `div_256_128_q128r128_mg`). Schoolbook over the 5-limb
// dividend / 2-limb divisor: the top two limbs give the 2^192 digit
// (qh in {0,1}, normalized-divisor property), then one DIV3BY2 per lower limb.
Quot256Rem128 div_256_128_q256r128_mg(U256 x, U128 y) {
    verify("", y.dw1 != 0);
    int shift = clz_int_64(y.dw1);  // 0..63
    uint64_t y0 = (uint64_t)y.dw0, y1 = (uint64_t)y.dw1;
    uint64_t d0, d1;
    if (shift == 0) {
        d0 = y0; d1 = y1;
    } else {
        d0 = y0 << shift;
        d1 = (y1 << shift) | (y0 >> (64 - shift));
    }
    int64_t v = vReciprocal_64_128_mg((int64_t)d1, (int64_t)d0);

    uint64_t x0 = (uint64_t)x.dw0, x1 = (uint64_t)x.dw1;
    uint64_t x2 = (uint64_t)x.dw2, x3 = (uint64_t)x.dw3;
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

    // Top two limbs (u4:u3) -> 2^192 quotient digit qh in {0,1}.
    uint64_t remLo, remHi, qh;
    if (cmp_int_128x128((int64_t)u3, (int64_t)u4, (int64_t)d0, (int64_t)d1) >= 0) {
        remLo = u3 - d0;
        remHi = u4 - d1 - ((u3 < d0) ? 1u : 0u);  // borrow
        qh = 1;
    } else {
        remLo = u3; remHi = u4; qh = 0;
    }

    Quot64Rem128 s2 = divRem_q64r128_192x128x64_v_mg(
        (int64_t)remHi, (int64_t)remLo, (int64_t)u2, (int64_t)d1, (int64_t)d0, v);
    uint64_t q2 = (uint64_t)s2.quotDw0;
    remLo = (uint64_t)s2.remDw0;
    remHi = (uint64_t)s2.remDw1;

    Quot64Rem128 s1 = divRem_q64r128_192x128x64_v_mg(
        (int64_t)remHi, (int64_t)remLo, (int64_t)u1, (int64_t)d1, (int64_t)d0, v);
    uint64_t q1 = (uint64_t)s1.quotDw0;
    remLo = (uint64_t)s1.remDw0;
    remHi = (uint64_t)s1.remDw1;

    Quot64Rem128 s0 = divRem_q64r128_192x128x64_v_mg(
        (int64_t)remHi, (int64_t)remLo, (int64_t)u0, (int64_t)d1, (int64_t)d0, v);
    uint64_t q0 = (uint64_t)s0.quotDw0;
    remLo = (uint64_t)s0.remDw0;
    remHi = (uint64_t)s0.remDw1;

    uint64_t remainderLo, remainderHi;
    if (shift == 0) {
        remainderLo = remLo; remainderHi = remHi;
    } else {
        remainderLo = (remLo >> shift) | (remHi << (64 - shift));
        remainderHi = remHi >> shift;
    }
    Quot256Rem128 res = {.quotDw0 = (int64_t)q0, .quotDw1 = (int64_t)q1,
                         .quotDw2 = (int64_t)q2, .quotDw3 = (int64_t)qh,
                         .remDw0 = (int64_t)remainderLo,
                         .remDw1 = (int64_t)remainderHi};
    return res;
}
