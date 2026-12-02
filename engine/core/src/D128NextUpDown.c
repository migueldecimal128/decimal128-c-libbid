// SPDX-License-Identifier: MIT
#include "D128NextUpDown.h"

#include <stddef.h> // NULL

#include "Finalize.h"
#include "MulPow10.h"           // mulPow10_128_128
#include "PrimitiveTables.h"    // pow10_128_dw0/Dw1, fromLoHi, cmp_int_128x128_pow10
#include "U128Arith.h"          // add/sub/isZero
#include "Verify.h"

static D128 nextUpOrDown_ctxnull(D128 x, bool isUp, Context *ctxnull);
static D128 nextFnzAwayFromZero(D128 x);
static D128 nextFnzTowardZero(D128 x);

static int imin(int a, int b) { return (a < b) ? a : b; }

D128 maxFiniteMagnitude(bool sign) {
    U128 coeff = sub_128_128x128(pow10_128_dw0(34), pow10_128_dw1(34), 1, 0);
    return decimalFNZ_128(sign, 6111, coeff);
}

D128 minFiniteMagnitude(bool sign) {
    return decimalFNZ_64x64(sign, -6176, 1, 0);
}

D128 d128_nextUp_ctxnull(D128 x, Context *ctxnull) { return nextUpOrDown_ctxnull(x, true, ctxnull); }

D128 d128_nextDown_ctxnull(D128 x, Context *ctxnull) { return nextUpOrDown_ctxnull(x, false, ctxnull); }

static D128 nextUpOrDown_ctxnull(D128 x, bool isUp, Context *ctxnull) {
    bool signX = d128_signFlag(x);
    if (d128_isFIN(x)) {
        if (d128_isZER(x)) {
            // nextUp(+-0) -> +minFinite; nextDown(+-0) -> -minFinite.
            return minFiniteMagnitude(!isUp);
        }
        // Toward zero when the sign matches the direction, else away.
        if (signX == isUp) {
            return nextFnzTowardZero(x);
        }
        return nextFnzAwayFromZero(x);
    }
    if (d128_isINF(x)) {
        if (signX == isUp) {
            return maxFiniteMagnitude(signX);
        }
        return x;
    }
    verify("", d128_isNAN(x));
    if (d128_isQNAN(x)) {
        return x;
    }
    if (ctxnull != NULL) {
        return ctxSignalSNanOperandFound_ctxnull(ctxnull, x);
    }
    return signalSNanOperandFound_quiet(x);
}

// Walk one ulp away from zero (increase magnitude).
static D128 nextFnzAwayFromZero(D128 x) {
    verify("", d128_isFNZ(x));
    bool signX = d128_signFlag(x);
    int qExp = d128_qExp(x);
    U128 coeff = d128_u128(x);

    // Promote to full precision so the +1 step is at the smallest ulp.
    int headroom = imin(34 - d128_digitLen(x), qExp + 6176);
    if (headroom > 0) {
        coeff = mulPow10_128_128(coeff.dw0, coeff.dw1, headroom);
        qExp -= headroom;
    }

    coeff = add_128_128x128(coeff.dw0, coeff.dw1, 1, 0);

    // Carry across the decade boundary: 10^34 -> 10^33 with qExp+1.
    if (cmp_int_128x128_pow10(coeff.dw0, coeff.dw1, 34) == 0) {
        coeff = fromLoHi_128_64x64(pow10_128_dw0(33), pow10_128_dw1(33));
        qExp += 1;
        if (qExp > 6111) {
            return d128_infinity(signX);
        }
    }
    return decimalFNZ_128(signX, qExp, coeff);
}

// Walk one ulp toward zero (decrease magnitude).
static D128 nextFnzTowardZero(D128 x) {
    verify("", d128_isFNZ(x));
    bool signX = d128_signFlag(x);
    int qExp = d128_qExp(x);
    U128 coeff = d128_u128(x);

    int headroom = imin(34 - d128_digitLen(x), qExp + 6176);
    if (headroom > 0) {
        coeff = mulPow10_128_128(coeff.dw0, coeff.dw1, headroom);
        qExp -= headroom;
    }

    // If the coefficient is exactly 10^33 with exponent room below, drop a
    // decade to the full 34-digit form before decrementing.
    if (cmp_int_128x128_pow10(coeff.dw0, coeff.dw1, 33) == 0 && qExp > -6176) {
        coeff = fromLoHi_128_64x64(pow10_128_dw0(34), pow10_128_dw1(34));
        qExp -= 1;
    }
    coeff = sub_128_128x128(coeff.dw0, coeff.dw1, 1, 0);
    if (isZero_bool_128(coeff.dw0, coeff.dw1)) {
        return d128_zero(signX, qExp);
    }
    return decimalFNZ_128(signX, qExp, coeff);
}