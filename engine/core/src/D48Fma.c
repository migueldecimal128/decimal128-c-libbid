// SPDX-License-Identifier: MIT
#include "D48Fma.h"

#include "D48Finalize.h"         // d48_finalize_320
#include "DivPow10RecipMul320.h" // divPow10_checked_q320res
#include "Residue.h"             // residueSubtractionInverse
#include "U320Mul.h"             // mul_320_192x192, mulPow10_320
#include "U320Pow10.h"           // digitLen_320
#include "Verify.h"

// D48 fused multiply-add (round-half-even): x * y + c in one rounding step. The
// product is an exact U320 (<= 96 digits); d48_addWide aligns it against c and rounds
// once. Sizing (D48ZigPrototypeWorkOrder.md Section 2): the like-sign sum stays
// < 10^96, the unlike-sign shift fills U320 to 96 digits. There is no exact-alignment
// shortcut: it measured no gain.

static int imin(int a, int b) { return (a < b) ? a : b; }
static int imax(int a, int b) { return (a > b) ? a : b; }

static D48 d48_addWideLikeSign(bool sign, int mQ, U320 mCoeff, int nQ, U320 nCoeff) {
    int qDelta = mQ - nQ;
    verify("", qDelta >= 0);
    int mDigitLen = digitLen_320(mCoeff);
    int headroom = imax(0, 48 - mDigitLen);
    int shiftLeft = imin(qDelta, headroom);

    U320 mAligned = (shiftLeft == 0) ? mCoeff : mulPow10_320(mCoeff, shiftLeft);
    int qAlign = mQ - shiftLeft;
    int gap = qAlign - nQ;
    verify("", gap >= 0);

    Quot320Residue qr = divPow10_checked_q320res(nCoeff, gap);
    U320 coeffSum = add_320_320x320(mAligned, quot320Residue_quot(qr)); // < 10^96 (sizing §2)
    return d48_finalize_320(sign, qAlign, coeffSum, qr.residue);
}

static D48 d48_addWideUnlikeSign(bool mSign, int mQ, U320 mCoeff, bool nSign, int nQ, U320 nCoeff) {
    int qDelta = mQ - nQ;
    verify("", qDelta >= 0);
    int mDigitLen = digitLen_320(mCoeff);
    // Shift m left as far as U320 capacity (96 digits) allows: exact when
    // cancellation can matter.
    int headroom = imax(0, 96 - mDigitLen);
    int shiftLeft = imin(qDelta, headroom);

    U320 mAligned = (shiftLeft == 0) ? mCoeff : mulPow10_320(mCoeff, shiftLeft);
    int qAlign = mQ - shiftLeft;
    int gap = qAlign - nQ;
    verify("", gap >= 0);

    Quot320Residue qr = divPow10_checked_q320res(nCoeff, gap);
    U320 nAligned = quot320Residue_quot(qr);
    Residue residue = qr.residue;

    int c = cmp_int_320x320(mAligned, nAligned);
    if ((c == 0) && (residue == RESIDUE_EXACT)) {
        return D48_ZERO;
    }
    if (c < 0) {
        // |n| > |m|: the result takes n's sign; m was exact, no inversion.
        return d48_finalize_320(nSign, qAlign, sub_320_320x320(nAligned, mAligned), residue);
    }
    U320 diff = sub_320_320x320(mAligned, nAligned);
    // |m| >= |n|: the result takes m's sign; a non-exact n-residue means diff is
    // one ULP too large by a sub-ULP amount -- decrement and invert the residue.
    if (residue == RESIDUE_EXACT) {
        return d48_finalize_320(mSign, qAlign, diff, RESIDUE_EXACT);
    }
    return d48_finalize_320(mSign, qAlign, sub_320_320x320(diff, u320_fromDw0(1)),
                            residueSubtractionInverse(residue));
}

D48 d48_addWide(bool prodSign, int prodQ, U320 prodCoeff, bool cSign, int cQ, U320 cCoeff) {
    // m = the side with the larger qExp; n = the other.
    if (prodQ >= cQ) {
        if (prodSign == cSign) {
            return d48_addWideLikeSign(prodSign, prodQ, prodCoeff, cQ, cCoeff);
        }
        return d48_addWideUnlikeSign(prodSign, prodQ, prodCoeff, cSign, cQ, cCoeff);
    }
    if (prodSign == cSign) {
        return d48_addWideLikeSign(cSign, cQ, cCoeff, prodQ, prodCoeff);
    }
    return d48_addWideUnlikeSign(cSign, cQ, cCoeff, prodSign, prodQ, prodCoeff);
}

D48 d48_fma(D48 x, D48 y, D48 c) {
    U320 prod = mul_320_192x192(d48_u160(x), d48_u160(y));
    if (isZero_bool_320(prod)) {
        return c; // x*y == 0: the result is exactly c
    }
    bool prodSign = d48_signFlag(x) != d48_signFlag(y);
    int prodQ = d48_qExp(x) + d48_qExp(y);
    if (d48_isZero(c)) {
        return d48_finalize_320(prodSign, prodQ, prod, RESIDUE_EXACT);
    }
    return d48_addWide(prodSign, prodQ, prod, d48_signFlag(c), d48_qExp(c), d48_u320(c));
}
