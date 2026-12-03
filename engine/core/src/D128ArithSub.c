// SPDX-License-Identifier: MIT
#include "D128ArithSub.h"

#include "AddSubTte.h" // addSub_slow_tte

#include "CalcBitLenDigitLen.h"
#include "D128ArithAdd.h"        // d128_add_rnd_ctxnull, addFnzFnz_rnd_ctxnull
#include "D128ArithCompare.h"    // cmpMagFnzFnz
#include "D128NonComputational.h"
#include "DivPow10.h"
#include "Finalize.h"            // finalize_128_ctxnull, isCanonical34_128
#include "MulPow10.h"
#include "PrimitiveTables.h"
#include "Residue.h"             // residueSubtractionInverse
#include "U128Arith.h"
#include "Verify.h"
#include "Round05Up.h"

static int imin(int a, int b) { return (a < b) ? a : b; }

// Slow entry: NaN operands, then everything else the fast entry did not
// resolve, through add's non-finite, zero and finite-nonzero paths with y
// negated (subtract(x, y) = add(x, negate(y))).
PRIM_NOINLINE D128 d128_subtract_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // Declared in D128ArithSub.h; the fast entry and the _tte/_rnd/_ctx wrappers are static inline
    // there.
    // Aligned operands whose coefficients sum below 2^112, ahead of the cold
    // ladder. hi49Sum < 2^48 proves both operands finite (non-finite
    // coefficients are >= 10^34, whose bit 48 is set). Opposite signs add the
    // magnitudes; same signs subtract them unless the difference is zero.
    int64_t xHi49 = d128_hi49(x);
    int64_t yHi49 = d128_hi49(y);
    int64_t hi49Sum = xHi49 + yHi49;
    if (ushr_64_64(hi49Sum, 48) == 0 && d128_qExp(x) == d128_qExp(y)) {
        if (d128_qExpAndSignBit(x) != d128_qExpAndSignBit(y)) {
            // Opposite signs: magnitude addition; x's qExp and sign ride along.
            U128 sum = add_128_128x128(x.ubdLo64, x.ubdHi64, y.ubdLo64, yHi49);
            return d128_make(sum.dw0, sum.dw1);
        }
        Diff128Swap ds = subAbs_d128swap_128x128(x.ubdLo64, xHi49, y.ubdLo64, yHi49);
        if (!isZero_bool_128(ds.diffDw0, ds.diffDw1)) {
            int64_t resultQExpAndSignBit = d128_qExpAndSignBit(x) ^ ((ds.swap) ? 1 : 0);
            return d128_fromPackedQExpCoeff(resultQExpAndSignBit,
                                            fromLoHi_128_64x64(ds.diffDw0, ds.diffDw1));
        }
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    D128 yNeg = d128_negate(y);
    if (d128_isNonFinite(x) || d128_isNonFinite(yNeg) || d128_isZER(x) || d128_isZER(yNeg)) {
        return d128_add_rnd_ctxnull(x, yNeg, rounding, ctxnull);
    }
    return addFnzFnz_rnd_ctxnull(x, yNeg, rounding, ctxnull);
}

D128 subMagUnalignedFnzFnz_rnd_ctxnull(bool zSign, D128 m, D128 s, Round rounding,
                                       Context *ctxnull) {
    verify("", d128_isFNZ(m) && d128_isFNZ(s));
    verify("", d128_qExp(m) != d128_qExp(s));
    verify("", cmpMagFnzFnz(m, s) > 0);
    int mQ = d128_qExp(m);
    U128 mCoeff = d128_u128(m);
    int mDigitLen = digitLen_int_128(mCoeff.dw0, mCoeff.dw1);
    int sQ = d128_qExp(s);
    U128 sCoeff = d128_u128(s);
    int sDigitLen = -1;
    int gap = mQ - sQ;
    if (gap < 0) {
        // |m| > |s| but qExp(m) < qExp(s): m's coefficient is the larger one.
        // Scale s up and subtract.
        U128 prod = mulPow10_128_128(sCoeff.dw0, sCoeff.dw1, -gap);
        U128 diff = sub_128_128x128(mCoeff.dw0, mCoeff.dw1, prod.dw0, prod.dw1);
        return finalize_128_ctxnull(zSign, mQ, diff, RESIDUE_EXACT, rounding, ctxnull);
    }
    verify("", mDigitLen <= 34);

    int headroom = 34 - mDigitLen;
    // MQ FAST TAIL (magnitude subtraction): gap fully absorbed into m's headroom
    // (gap <= headroom), so s already sits at the result scale and m*10^gap - s is
    // EXACT -- no guard digit, no divide, no residue. diff < 10^34 because |m| > |s|
    // and m*10^gap has <= 34 digits; result exponent sQ is the preferred (minimum)
    // exponent for an exact subtraction.
    if (gap <= headroom) {
        U128 mScaled = mulPow10_128_128(mCoeff.dw0, mCoeff.dw1, gap);
        U128 diff = sub_128_128x128(mScaled.dw0, mScaled.dw1, sCoeff.dw0, sCoeff.dw1);
        if (isLt_pow10_34_bool_128(diff.dw0, diff.dw1)) {
            return d128_fromSignQExpCoeff(zSign, sQ, diff);
        }
        return finalize_128_ctxnull(zSign, sQ, diff, RESIDUE_EXACT, rounding, ctxnull);
    }

    // Fully + Borderline Swamped fast path, at 34-digit (headroom) scale. s lies at
    // or below the result's least-significant digit, contributing only a sub-ULP
    // residue (quot = 0): the result is m filled to 34 digits, minus a borrow for
    // the subtracted residue. No guard, no divide, no trim.
    //   - Fully Swamped (shiftS34 > sDigitLen): residue strictly LT_HALF.
    //   - Borderline    (shiftS34 == sDigitLen): residue is leading-digit-derived.
    // EXCEPTION: when m filled to 34 digits is exactly 10^33, the borrow drops a
    // digit and the exact result needs a finer exponent the 34-digit alignment
    // cannot represent (e.g. 1 - 77e-36 -> 34 nines one decade finer). That case
    // alone routes to the guard path below.
    int shiftM34 = imin(gap, headroom);
    int qAlign34 = mQ - shiftM34;
    int shiftS34 = qAlign34 - sQ;
    bool isSwamped = (shiftS34 >= 35);
    if (!isSwamped) {
        sDigitLen = digitLen_int_128(sCoeff.dw0, sCoeff.dw1);
        isSwamped = (shiftS34 >= sDigitLen);
    }
    if (isSwamped) {
        U128 mScaled = shiftM34 == (0) ? mCoeff : mulPow10_128_128(mCoeff.dw0, mCoeff.dw1, shiftM34);
        if (cmp_int_128x128_pow10(mScaled.dw0, mScaled.dw1, 33) != 0) { // not 10^33
            Residue raw;
            if (shiftS34 >= 35 || shiftS34 > sDigitLen) {
                raw = RESIDUE_LT_HALF;
            } else {
                raw = residueFromDecadeWithDigitLen_128(sCoeff.dw0, sCoeff.dw1, sDigitLen);
            }
            U128 z = sub_128_128x128(mScaled.dw0, mScaled.dw1, 1, 0);
            return finalizeSwampedFnz_128_ctxnull(zSign, qAlign34, z,
                                              residueSubtractionInverse(raw), rounding, ctxnull);
        }
        // mScaled == 10^33: fall through to the guard path.
    }

    // Power-of-ten swamped (the 10^33 exception) and partial overlap: keep the
    // guard digit. Partial can cancel leading digits; the 10^33 case needs the
    // finer exponent the guard provides.
    int headroomWithGuard = 1 + headroom; // standard with guard
    int shiftMLeft = imin(gap, headroomWithGuard);

    int qAlign = mQ - shiftMLeft;
    int shiftSRight = qAlign - sQ;
    verify("", shiftSRight >= 0);

    U128 zCoeff = mulPow10_128_128(mCoeff.dw0, mCoeff.dw1, shiftMLeft);
    // Fully Swamped fast path (at guard scale): s lies strictly below the result's
    // least-significant digit (shiftSRight > sDigitLen), so quot = 0 and the whole
    // of s is a strictly-less-than-half residue. The subtraction borrow inverts it
    // to strictly-greater-than-half with a -1 on the coefficient; finalizeAddSubFnz
    // trims the guard digit. (Borderline Swamped, ==, falls through to the divide.)
    if (sDigitLen == -1) {
        sDigitLen = digitLen_int_128(sCoeff.dw0, sCoeff.dw1);
    }
    if (shiftSRight > sDigitLen) {
        U128 z = sub_128_128x128(zCoeff.dw0, zCoeff.dw1, 1, 0);
        return finalizeAddSubFnz_128_ctxnull(zSign, qAlign, z,
                                         residueSubtractionInverse(RESIDUE_LT_HALF),
                                         rounding, ctxnull);
    }
    Quot128Residue qr = div_128_pow10_checked_q128res(sCoeff, shiftSRight);
    U128 t = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    Residue rawResidue = qr.residue;
    zCoeff = sub_128_128x128(zCoeff.dw0, zCoeff.dw1, t.dw0, t.dw1);
    Residue residue;
    if (rawResidue == RESIDUE_EXACT) {
        residue = RESIDUE_EXACT;
    } else {
        residue = residueSubtractionInverse(rawResidue);
        zCoeff = sub_128_128x128(zCoeff.dw0, zCoeff.dw1, 1, 0);
    }
    return finalizeAddSubFnz_128_ctxnull(zSign, qAlign, zCoeff, residue, rounding, ctxnull);
}

// d128_subtract_slow_tte: the shared ties-to-even word paths (AddSubTte.h), a frameless
// leaf.
PRIM_NOINLINE D128 d128_subtract_slow_tte(D128 x, D128 y, Context *ctxnull) {
    return addSub_slow_tte(x, y, true, ctxnull);
}

// d128_subtract_rest_tte: the shared ties-to-even body past the word paths (AddSubTte.h),
// in one frame.
PRIM_NOINLINE D128 d128_subtract_rest_tte(D128 x, D128 y, Context *ctxnull) {
    return addSub_rest_tte(x, y, true, ctxnull);
}

PRIM_NOINLINE D128 d128_subtract05Up_ctxnull(D128 x, D128 y, Context *ctxnull) {
    Flags local = flags_make();
    Context tz = context_make(ROUND_TOWARD_ZERO, &local);
    D128 t = d128_subtract_slow_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
    return round05Up_finish_ctxnull(t, &local, ctxnull);
}
