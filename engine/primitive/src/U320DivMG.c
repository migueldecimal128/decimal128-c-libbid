// SPDX-License-Identifier: MIT
#include "U320DivMG.h"

#include <stdint.h>

#include "Native128.h"       // umulFull_64_64x64
#include "ReciprocalDivMG.h" // vReciprocal_*, divRem_q64r64_128x64x64_v_mg, divRem_q64r128_192x128x64_v_mg
#include "Verify.h"

// 320/160 division for the D48 divide and isqrt. Schoolbook over 64-bit limbs in the
// shape of GMP's mpn_sbpi1_div_qr: normalize, then per quotient limb one
// Moller-Granlund DIV3BY2 estimate on the top three remainder limbs (ReciprocalDivMG),
// a multiply-subtract of the divisor's remaining low limb, and at most one add-back. A
// one-limb divisor takes the DIV2BY1 loop instead. When the top two remainder limbs
// equal the divisor's, DIV3BY2's precondition fails and the quotient limb is 2^64 - 1.
//
// In C: the MG steps carry both backends; the products here go through the umulFull
// leaf, so this file has one body.

static inline U320 assemble_320(const uint64_t q[6]);

Quot320Rem160 divRem_320_160_mg(U320 x, U192 y) {
    U320 y3 = u320_fromU192(y);
    demand("division by zero", !isZero_bool_192(y));
    verify("divisor wider than 160 bits", bitLen_int_320(y3) <= 160);
    int yBits = bitLen_int_320(y3);
    int yLimbs = (yBits + 63) >> 6;   // 1..3
    int shift = 64 * yLimbs - yBits;  // leading zeros of the top limb
    uint64_t ya[3] = {(uint64_t)y.dw0, (uint64_t)y.dw1, (uint64_t)y.dw2};
    uint64_t xa[5] = {(uint64_t)x.dw0, (uint64_t)x.dw1, (uint64_t)x.dw2, (uint64_t)x.dw3, (uint64_t)x.dw4};

    // Normalized divisor d[0..2] (top bit of d[yLimbs-1] set) and dividend
    // u[0..5]; u[6] = 0 guards the first step.
    uint64_t d[3] = {0, 0, 0};
    uint64_t u[7] = {0, 0, 0, 0, 0, 0, 0};
    if (shift == 0) {
        int i = 0;
        while (i < 3) { d[i] = ya[i]; i += 1; }
        i = 0;
        while (i < 5) { u[i] = xa[i]; i += 1; }
    } else {
        int rs = 64 - shift;
        d[0] = ya[0] << shift;
        d[1] = (ya[1] << shift) | (ya[0] >> rs);
        d[2] = (ya[2] << shift) | (ya[1] >> rs);
        u[0] = xa[0] << shift;
        int i = 1;
        while (i < 5) { u[i] = (xa[i] << shift) | (xa[i - 1] >> rs); i += 1; }
        u[5] = xa[4] >> rs;
    }
    uint64_t q[6] = {0, 0, 0, 0, 0, 0};

    if (yLimbs == 1) {
        uint64_t dd = d[0];
        int64_t v = vReciprocal_64_64_mg((int64_t)dd);
        uint64_t r = 0;
        int i = 6;
        while (i > 0) {
            i -= 1;
            Quot64Rem64 s = divRem_q64r64_128x64x64_v_mg((int64_t)r, (int64_t)u[i], (int64_t)dd, v);
            q[i] = (uint64_t)s.quotDw0;
            r = (uint64_t)s.remDw0;
        }
        return quot320Rem160_make(assemble_320(q), u192_fromDw0((int64_t)(r >> shift)));
    }

    int n = yLimbs; // 2 or 3
    uint64_t d1 = d[n - 1];
    uint64_t d0 = d[n - 2];
    int64_t v = vReciprocal_64_128_mg((int64_t)d1, (int64_t)d0);

    int j = 7 - n;
    while (j > 0) { // quotient limbs q[0 .. 6-n]
        j -= 1;
        uint64_t n2 = u[j + n];
        uint64_t n1 = u[j + n - 1];
        uint64_t qj;
        if ((n2 == d1) && (n1 == d0)) {
            // DIV3BY2's precondition fails; the quotient limb is 2^64 - 1.
            qj = UINT64_MAX;
            uint64_t cy = 0;
            int i = 0;
            while (i < n) {
                uint64_t ph;
                uint64_t pl = umulFull_64_64x64(qj, d[i], &ph);
                uint64_t lo = pl + cy;
                cy = ph + (lo < pl);
                if (u[j + i] < lo) { cy += 1; }
                u[j + i] = u[j + i] - lo;
                i += 1;
            }
            u[j + n] = u[j + n] - cy;
            verify("", u[j + n] == 0);
        } else {
            Quot64Rem128 s = divRem_q64r128_192x128x64_v_mg((int64_t)n2, (int64_t)n1, (int64_t)u[j + n - 2],
                                                            (int64_t)d1, (int64_t)d0, v);
            qj = (uint64_t)s.quotDw0;
            uint64_t r0 = (uint64_t)s.remDw0;
            uint64_t r1 = (uint64_t)s.remDw1;
            // Subtract qj * d[0 .. n-3] (one limb when n == 3) below the estimate.
            uint64_t cy = 0;
            int i = 0;
            while (i < n - 2) {
                uint64_t ph;
                uint64_t pl = umulFull_64_64x64(qj, d[i], &ph);
                uint64_t lo = pl + cy;
                cy = ph + (lo < pl);
                if (u[j + i] < lo) { cy += 1; }
                u[j + i] = u[j + i] - lo;
                i += 1;
            }
            uint64_t b0 = r0 < cy;
            r0 = r0 - cy;
            uint64_t b1 = r1 < b0;
            r1 = r1 - b0;
            u[j + n - 2] = r0;
            if (b1 != 0) {
                // qj was one too large: add the divisor back.
                uint64_t c = 0;
                i = 0;
                while (i < n - 1) {
                    uint64_t t1 = u[j + i] + d[i];
                    uint64_t o1 = t1 < u[j + i];
                    uint64_t t2 = t1 + c;
                    uint64_t o2 = t2 < t1;
                    u[j + i] = t2;
                    c = o1 + o2;
                    i += 1;
                }
                r1 = r1 + d1 + c;
                qj = qj - 1;
            }
            u[j + n - 1] = r1;
            u[j + n] = 0;
        }
        q[j] = qj;
    }

    // Remainder: u[0 .. n-1] >> shift.
    uint64_t rem[3] = {0, 0, 0};
    int i = 0;
    while (i < n) {
        uint64_t w = u[i] >> shift;
        if ((shift != 0) && (i + 1 < n)) { w |= u[i + 1] << (64 - shift); }
        rem[i] = w;
        i += 1;
    }
    U192 r = {.dw0 = (int64_t)rem[0], .dw1 = (int64_t)rem[1], .dw2 = (int64_t)rem[2]};
    return quot320Rem160_make(assemble_320(q), r);
}

static inline U320 assemble_320(const uint64_t q[6]) {
    verify("quotient wider than 320 bits", q[5] == 0);
    U320 r = {.dw0 = (int64_t)q[0], .dw1 = (int64_t)q[1], .dw2 = (int64_t)q[2], .dw3 = (int64_t)q[3],
              .dw4 = (int64_t)q[4]};
    return r;
}
