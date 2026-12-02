// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U320POW10_H
#define DECIMAL128C_PRIMITIVE_U320POW10_H

#include <stdint.h>

#include "Compiler.h"        // PRIM_ALWAYS_INLINE
#include "PrimitiveTables.h" // pow10_*_dw*
#include "Residue.h"
#include "U128Arith.h"       // cmp_int_128x128
#include "U320.h"
#include "Verify.h"

// Comparisons against 10^p for the D48 domain: the digit count, and the residue of a
// remainder against a power of ten or a general divisor. Every power of ten is read at
// its own width from regions A/B (10^0..10^77) or region C (10^78..10^96); none is
// built as a five-limb value.

// -1, 0 or 1 as x <, ==, > 10^p, 0 <= p <= 96. Compares only the limbs 10^p
// occupies; any nonzero limb of x above them makes x larger.
PRIM_ALWAYS_INLINE int cmp_int_320_pow10(U320 x, int p) {
    verify("", (p >= 0) && (p <= 96));
    if (p <= 38) {
        if ((x.dw2 | x.dw3 | x.dw4) != 0) { return 1; }
        return cmp_int_128x128(x.dw0, x.dw1, pow10_128_dw0(p), pow10_128_dw1(p));
    }
    if (p <= 77) {
        if (x.dw4 != 0) { return 1; }
        int i = p - 39;
        U320 t = {.dw0 = pow10_256_dw0(i), .dw1 = pow10_256_dw1(i), .dw2 = pow10_256_dw2(i),
                  .dw3 = pow10_256_dw3(i), .dw4 = 0};
        return cmp_int_320x320(x, t);
    }
    int i = p - 78;
    U320 t = {.dw0 = pow10_320_dw0(i), .dw1 = pow10_320_dw1(i), .dw2 = pow10_320_dw2(i),
              .dw3 = pow10_320_dw3(i), .dw4 = pow10_320_dw4(i)};
    return cmp_int_320x320(x, t);
}

// Decimal digit count; 0 for x == 0 (as digitLen_int_128). The bit-length
// estimate picks 10^lo, and the comparison runs at that power's width.
PRIM_ALWAYS_INLINE int digitLen_320(U320 x) {
    int bits = bitLen_int_320(x);
    if (bits == 0) { return 0; }
    int lo = (bits * 1233) >> 12; // <= 96 for bits <= 320
    return (cmp_int_320_pow10(x, lo) < 0) ? lo : lo + 1;
}

// Residue of `rem` against 10^p, 0 <= rem < 10^p, p <= 48: for the add/sub paths
// where the smaller operand drops entirely. rem < 10^48 < 2^160, so 2*rem and
// 10^p both fit three limbs.
static inline Residue residueFromRemainderPow10_320(U320 rem, int p) {
    verify("", (p >= 0) && (p <= 48));
    verify("rem >= 10^p", cmp_int_320_pow10(rem, p) < 0);
    if (isZero_bool_320(rem)) { return RESIDUE_EXACT; }
    int c = cmp_int_320_pow10(add_320_320x320(rem, rem), p);
    if (c < 0) { return RESIDUE_LT_HALF; }
    if (c == 0) { return RESIDUE_HALF; }
    return RESIDUE_GT_HALF;
}

// Residue of `rem` against a general divisor, 0 <= rem < divisor <= 10^96 (so
// 2*rem < 2^320): the D48 divide's remainder.
static inline Residue residueFromRemainderDivisor_320(U320 rem, U320 divisor) {
    verify("rem >= divisor", isLt_bool_320x320(rem, divisor));
    if (isZero_bool_320(rem)) { return RESIDUE_EXACT; }
    int c = cmp_int_320x320(add_320_320x320(rem, rem), divisor);
    if (c < 0) { return RESIDUE_LT_HALF; }
    if (c == 0) { return RESIDUE_HALF; }
    return RESIDUE_GT_HALF;
}

#endif
