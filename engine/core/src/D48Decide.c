// SPDX-License-Identifier: MIT
#include "D48Decide.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h"  // digitLen_int_128
#include "DivPow10RecipMul320.h" // divPow10_q320res_320_recipmul
#include "Finalize.h"            // finalize_128_ctxnull, finalize_256_ctxnull
#include "MulPow10.h"            // mulPow10_128_128
#include "PrimitiveTables.h"     // pow10_128_dw0/1
#include "Residue.h"
#include "U128Arith.h"           // sub_128_128x128
#include "U320Mul.h"             // mulPow10_320
#include "U320Pow10.h"           // digitLen_320, cmp_int_320_pow10
#include "Verify.h"

static int imin(int a, int b) { return (a < b) ? a : b; }

// True if a value R = coeff*10^qExp, known only to within +/-e units of its last
// digit, could round differently into decimal128 than R itself: the digits that
// rounding drops (to 34 digits, or further in the subnormal range) lie within e
// of 0, of half a unit, or of a whole unit. e == 0 means R is exact.
//
// The unit 10^drop is never built as a value (D-4): each comparison against it
// is cmp_int_320_pow10. tail >= unit - e <=> tail + e >= 10^drop, and (the unit is
// even) |tail - unit/2| <= e <=> 2*tail - 2e <= 10^drop <= 2*tail + 2e.
bool d48_ambiguous(U320 coeff, int qExp, U320 e) {
    if (isZero_bool_320(coeff) || isZero_bool_320(e)) { return false; }
    int len = digitLen_320(coeff);
    int drop = len - 34;
    if (qExp + drop < -6176) { drop = -6176 - qExp; }
    if (drop <= 0) { return true; }                            // R is representable, the true value is not
    if (drop > 96) { return cmp_int_320x320(coeff, e) <= 0; }  // far below half a unit unless ~0
    U320 q = quot320Residue_quot(divPow10_q320res_320_recipmul(coeff, drop));
    U320 tail = sub_320_320x320(coeff, mulPow10_320(q, drop));
    if (cmp_int_320x320(tail, e) <= 0) { return true; }
    if (cmp_int_320_pow10(add_320_320x320(tail, e), drop) >= 0) { return true; }
    U320 twoTail = add_320_320x320(tail, tail);
    U320 twoE = add_320_320x320(e, e);
    if (cmp_int_320_pow10(add_320_320x320(twoTail, twoE), drop) < 0) { return false; }
    if (cmp_int_320x320(twoTail, twoE) <= 0) { return true; }
    return cmp_int_320_pow10(sub_320_320x320(twoTail, twoE), drop) <= 0;
}

D128 d48_exactWithPreferred(bool sign, U128 cIn, int qIn, int preferred, Round rounding, Context *ctxnull) {
    U128 c = cIn;
    int q = qIn;
    if (preferred < q) {
        int len = digitLen_int_128(c.dw0, c.dw1);
        int pad = imin(q - preferred, 34 - len);
        if (q > -6176) {
            pad = imin(pad, q + 6176);
        } else {
            pad = 0;
        }
        if (pad > 0) {
            c = mulPow10_128_128(c.dw0, c.dw1, pad);
            q -= pad;
        }
    }
    return finalize_128_ctxnull(sign, q, c, RESIDUE_EXACT, rounding, ctxnull);
}

D128 d48_forceInexact(D128 d, Context *ctxnull) {
    if (ctxnull != NULL) {
        return ctxSignalInexact_ctxnull(ctxnull, d);
    }
    return d;
}

D128 d48_onePlusTiny(bool positive, Round rounding, Context *ctxnull) {
    return d48_nudge_320(false, 0, u320_fromDw0(1), positive, rounding, ctxnull);
}

D128 d48_nudge_320(bool sign, int qExp, U320 coeffIn, bool up, Round rounding, Context *ctxnull) {
    U320 c = coeffIn;
    int q = qExp;
    int len = digitLen_320(c);
    if (len < 35) {
        c = mulPow10_320(c, 35 - len);
        q -= 35 - len;
    }
    bool magnitudeUp = (up != sign);
    if (!magnitudeUp) {
        c = sub_320_320x320(c, u320_fromDw0(1));
    }
    verify("", c.dw4 == 0);
    U256 c256 = {.dw0 = c.dw0, .dw1 = c.dw1, .dw2 = c.dw2, .dw3 = c.dw3};
    return finalize_256_ctxnull(sign, q, c256, (magnitudeUp) ? RESIDUE_LT_HALF : RESIDUE_GT_HALF,
                                rounding, ctxnull);
}

bool d48_ambiguous48(D48 r, U320 e) {
    if (d48_isZero(r)) { return false; }
    U320 c = d48_u320(r);
    int q = d48_qExp(r);
    int len = digitLen_320(c);
    if (len < D48_DIGITS) {
        c = mulPow10_320(c, D48_DIGITS - len);
        q -= D48_DIGITS - len;
    }
    return d48_ambiguous(c, q, e);
}

D128 finalizeD48_ctxnull(D48 r, Round rounding, Context *ctxnull) {
    U256 c = {.dw0 = r.coeffDw0, .dw1 = r.coeffDw1, .dw2 = r.coeffDw2, .dw3 = 0};
    return finalize_256_ctxnull(d48_signFlag(r), d48_qExp(r), c, RESIDUE_EXACT, rounding, ctxnull);
}
