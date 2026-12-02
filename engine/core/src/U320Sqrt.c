// SPDX-License-Identifier: MIT
#include "U320Sqrt.h"

#include "U320Isqrt.h" // isqrt_320
#include "U320Mul.h"   // mulPow10_320, mul_320_192x192
#include "Verify.h"

// Scales the coefficient into a 95-96 digit integer R whose exact floor root
// has 48 digits, then classifies the exact remainder. The root is the Newton
// isqrt_320 kernel.
SqrtFloor48 sqrtFloorScaled48(U192 coeff, int qExp, int digitLen) {
    verify("", !isZero_bool_192(coeff));
    int scaleUp = 96 - digitLen;
    if (((scaleUp - qExp) & 1) != 0) { scaleUp -= 1; } // keep (scaleUp - qExp) even
    U320 r = mulPow10_320(u320_fromU192(coeff), scaleUp);

    U320 s = u320_fromU192(isqrt_320(r));                                    // exact: s^2 <= R < (s+1)^2
    U320 rem = sub_320_320x320(r, mul_320_192x192(u320_toU192(s), u320_toU192(s))); // 0 <= rem <= 2s

    // rem == 0 -> exact; rem <= s -> below half; else above half. A HALF tie is
    // impossible: (s+1/2)^2 = s^2+s+1/4 and rem is an integer.
    Residue residue = (isZero_bool_320(rem))              ? RESIDUE_EXACT
                    : (cmp_int_320x320(rem, s) <= 0)      ? RESIDUE_LT_HALF
                                                          : RESIDUE_GT_HALF;

    SqrtFloor48 out = {.resultQExp = (qExp - scaleUp) >> 1, .s = s, .residue = residue}; // even => exact
    return out;
}
