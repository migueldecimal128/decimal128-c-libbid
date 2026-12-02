// SPDX-License-Identifier: MIT
#include "D48AddSub.h"

#include "Compiler.h"            // PRIM_NOINLINE
#include "D48Compare.h"          // d48_cmpMag
#include "D48Finalize.h"         // d48_finalize_320
#include "DivPow10RecipMul320.h" // divPow10_q320res
#include "Residue.h"             // residueSubtractionInverse
#include "U320.h"
#include "U320Mul.h"             // mulPow10_320
#include "U320Pow10.h"           // cmp_int_320_pow10, digitLen_320, residueFromRemainderPow10_320
#include "Verify.h"

// D48 add/subtract (round-half-even, no flags): aligns the operands by exponent,
// folding the smaller operand's shifted-out digits into a residue, then routes through
// d48_finalize_320. Intermediates are U320.

static D48 d48_addAlignedLikeSign(D48 x, D48 y);
static D48 d48_addAlignedUnlikeSign(D48 x, D48 y);
PRIM_NOINLINE static D48 d48_addUnalignedLikeSign(D48 x, D48 y);
static D48 d48_addUnalignedUnlikeSign(D48 x, D48 y);

static int imin(int a, int b) { return (a < b) ? a : b; }

D48 d48_add(D48 x, D48 y) {
    // A zero operand must short-circuit: the alignment paths would shift the
    // non-zero operand down and shred its precision.
    if (d48_isZero(y)) { return x; }
    if (d48_isZero(x)) { return y; }
    if (x.qExpAndSignBit == y.qExpAndSignBit) {
        return d48_addAlignedLikeSign(x, y);
    }
    if (d48_qExp(x) == d48_qExp(y)) {
        return d48_addAlignedUnlikeSign(x, y);
    }
    if (d48_signFlag(x) == d48_signFlag(y)) {
        return d48_addUnalignedLikeSign(x, y);
    }
    return d48_addUnalignedUnlikeSign(x, y);
}

D48 d48_subtract(D48 x, D48 y) { return d48_add(x, d48_negated(y)); }

static D48 d48_addAlignedLikeSign(D48 x, D48 y) {
    U320 sum = add_320_320x320(d48_u320(x), d48_u320(y));
    if (cmp_int_320_pow10(sum, 48) < 0) {
        return d48_fromQExpAndSignBit_160(x.qExpAndSignBit, u320_toU192(sum));
    }
    return d48_finalize_320(d48_signFlag(x), d48_qExp(x), sum, RESIDUE_EXACT);
}

static D48 d48_addAlignedUnlikeSign(D48 x, D48 y) {
    verify("", d48_qExp(x) == d48_qExp(y));
    verify("", d48_signFlag(x) != d48_signFlag(y));
    U320 xc = d48_u320(x);
    U320 yc = d48_u320(y);
    int c = cmp_int_320x320(xc, yc);
    if (c == 0) {
        return D48_ZERO;
    }
    bool swap = c < 0; // |x| < |y|: flip the sign
    U320 diff = (swap) ? sub_320_320x320(yc, xc) : sub_320_320x320(xc, yc);
    return d48_fromQExpAndSignBit_160(x.qExpAndSignBit ^ ((swap) ? 1 : 0), u320_toU192(diff));
}

PRIM_NOINLINE static D48 d48_addUnalignedLikeSign(D48 x, D48 y) {
    verify("", (d48_digitLen(x) <= 48) && (d48_digitLen(y) <= 48));
    verify("", d48_qExp(x) != d48_qExp(y));
    verify("", d48_signFlag(x) == d48_signFlag(y));

    D48 m, n;
    if (d48_qExp(x) > d48_qExp(y)) {
        m = x;
        n = y;
    } else {
        m = y;
        n = x;
    }
    int mQ = d48_qExp(m);
    int nQ = d48_qExp(n);
    int mDigitLen = d48_digitLen(m);
    int nDigitLen = d48_digitLen(n);
    int qDelta = mQ - nQ;
    verify("", qDelta > 0);
    int headroom = 48 - mDigitLen;
    int shiftLeft = imin(headroom, qDelta);
    U320 z = mulPow10_320(d48_u320(m), shiftLeft);
    int qAlign = mQ - shiftLeft;
    int shiftRight = qAlign - nQ;
    Residue residue;
    if (shiftRight == 0) {
        verify("", shiftLeft > 0);
        z = add_320_320x320(z, d48_u320(n));
        residue = RESIDUE_EXACT;
    } else if (shiftRight > nDigitLen) {
        residue = (d48_isZero(n)) ? RESIDUE_EXACT : RESIDUE_LT_HALF;
    } else if (shiftRight == nDigitLen) {
        // n drops entirely: its residue against 10^nDigitLen (<= 10^48).
        residue = residueFromRemainderPow10_320(d48_u320(n), nDigitLen);
    } else {
        Quot320Residue qr = divPow10_q320res(d48_u320(n), shiftRight);
        residue = qr.residue;
        z = add_320_320x320(z, quot320Residue_quot(qr));
    }
    return d48_finalize_320(d48_signFlag(m), qAlign, z, residue);
}

static D48 d48_addUnalignedUnlikeSign(D48 x, D48 y) {
    verify("", d48_qExp(x) != d48_qExp(y));
    verify("", d48_signFlag(x) != d48_signFlag(y));
    int cmp = d48_cmpMag(x, y);
    if (cmp > 0) {
        return d48_subMagUnalignedFnzFnz(d48_signFlag(x), x, y);
    } else if (cmp < 0) {
        return d48_subMagUnalignedFnzFnz(d48_signFlag(y), y, x);
    }
    return D48_ZERO;
}

D48 d48_subMagUnalignedFnzFnz(bool zSign, D48 m, D48 s) {
    verify("", d48_qExp(m) != d48_qExp(s));
    verify("", d48_cmpMag(m, s) > 0);
    int mQ = d48_qExp(m);
    U320 mc = d48_u320(m);
    int mDigitLen = digitLen_320(mc);
    int sQ = d48_qExp(s);
    U320 sc = d48_u320(s);
    int sDigitLen = digitLen_320(sc);
    int gap = mQ - sQ;

    if (gap < 0) {
        // |m| > |s| but qExp(m) < qExp(s): scale s up to m's qExp (exact, fits).
        U320 diff = sub_320_320x320(mc, mulPow10_320(sc, -gap));
        verify("", cmp_int_320_pow10(diff, 48) < 0);
        return d48_fromSignQExp_160(zSign, mQ, u320_toU192(diff));
    }

    verify("", mDigitLen <= 48);
    verify("", sDigitLen <= 48);
    int headroomWithGuard = 1 + 48 - mDigitLen;
    int shiftMLeft = imin(gap, headroomWithGuard);
    U320 z = mulPow10_320(mc, shiftMLeft);

    int qAlign = mQ - shiftMLeft;
    int shiftSRight = qAlign - sQ;
    verify("", shiftSRight >= 0);

    Residue residue;
    if (shiftSRight == 0) {
        z = sub_320_320x320(z, sc);
        residue = RESIDUE_EXACT;
    } else if (shiftSRight >= sDigitLen) {
        if (shiftSRight > sDigitLen) {
            residue = RESIDUE_GT_HALF;
        } else {
            // s drops entirely: its residue against 10^sDigitLen (<= 10^48).
            residue = residueSubtractionInverse(residueFromRemainderPow10_320(sc, sDigitLen));
        }
        verify("", residue != RESIDUE_EXACT);
        z = sub_320_320x320(z, u320_fromDw0(1));
    } else {
        Quot320Residue qr = divPow10_q320res(sc, shiftSRight);
        z = sub_320_320x320(z, quot320Residue_quot(qr));
        residue = residueSubtractionInverse(qr.residue);
        if (qr.residue != RESIDUE_EXACT) {
            z = sub_320_320x320(z, u320_fromDw0(1));
        }
    }
    return d48_finalize_320(zSign, qAlign, z, residue);
}
