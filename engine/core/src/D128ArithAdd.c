// SPDX-License-Identifier: MIT
#include "D128ArithAdd.h"

#include "AddSubTte.h" // addSub_slow_tte

#include "D128ArithSub.h" // subMagUnalignedFnzFnz_rnd_ctxnull

#include "CalcBitLenDigitLen.h"
#include "D128ArithCompare.h" // cmpMagFnzFnz
#include "DivPow10.h"          // div_128_pow10_checked_q128res
#include "Finalize.h"          // finalize_128_ctxnull, isCanonical34_128
#include "MulPow10.h"
#include "PrimitiveTables.h"   // pow10 surface, fromLoHi, isLt_pow10_34
#include "Residue.h"           // residueSubtractionInverse
#include "U128Arith.h"         // add/sub/isZero/subAbs/Diff128Swap
#include "U256AddSub.h"  // subAbs_d128swap_128x128
#include "Verify.h"
#include "Round05Up.h"

static int imin(int a, int b) { return (a < b) ? a : b; }
static int imax(int a, int b) { return (a > b) ? a : b; }

// Forward declarations of the file-private helpers.

static D128 addFnzFnzUnalignedLikeSign_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
static D128 addFnzFnzUnalignedUnlikeSign_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
static D128 addNonFinite_rnd_ctxnull(D128 x, D128 y, Context *ctxnull);

// MARK: - Add

// Slow entry: the non-finite, zero, and general finite-nonzero cases. Kept out
// of line so the fast entry stays small.
PRIM_NOINLINE D128 d128_add_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // Declared in D128ArithAdd.h; the fast entry and the _tte/_rnd/_ctx wrappers are static inline
    // there.
    // Aligned operands whose coefficients sum below 2^112, ahead of the cold
    // ladder. hi49Sum fitting in 48 bits proves BOTH operands finite (nonfinite
    // coefficients are >= 10^34, whose bit 48 is set). The same sign adds the
    // two-word coefficients; otherwise the signs differ and the magnitudes
    // subtract. Both coefficients are canonical and unscaled, so the
    // difference is < 10^34 and packs raw; swapped means |x| < |y|, and the
    // result takes the larger magnitude's sign. Mirror of the subtract slow
    // entry's first test.
    int64_t xHi49 = d128_hi49(x);
    int64_t yHi49 = d128_hi49(y);
    int64_t hi49Sum = xHi49 + yHi49;
    if (ushr_64_64(hi49Sum, 48) == 0 && d128_qExp(x) == d128_qExp(y)) {
        if (d128_qExpAndSignBit(x) == d128_qExpAndSignBit(y)) {
            // Same sign, coefficients of up to 112 bits: the two-word sum.
            // hi49Sum < 2^48, so the sum never carries into the qExp field and
            // x's qExp and sign carry through in its high word.
            U128 sum = add_128_128x128(x.ubdLo64, x.ubdHi64, y.ubdLo64, yHi49);
            return d128_make(sum.dw0, sum.dw1);
        }
        verify("", d128_signFlag(x) != d128_signFlag(y));
        Diff128Swap ds = subAbs_d128swap_128x128(x.ubdLo64, xHi49, y.ubdLo64, yHi49);
        if (isZero_bool_128(ds.diffDw0, ds.diffDw1)) {
            return d128_zero(rounding == ROUND_TOWARD_NEGATIVE, d128_qExp(x));
        }
        int64_t resultQExpAndSignBit = d128_qExpAndSignBit(x) ^ ((ds.swap) ? 1 : 0);
        return d128_fromPackedQExpCoeff(resultQExpAndSignBit,
                                        fromLoHi_128_64x64(ds.diffDw0, ds.diffDw1));
    }
    if (d128_isNonFinite(x) || d128_isNonFinite(y)) {
        return addNonFinite_rnd_ctxnull(x, y, ctxnull);
    }
    if (d128_isZER(x)) {
        if (d128_isZER(y)) {
            bool resultSign =
                (d128_signFlag(x) && d128_signFlag(y))
                || (d128_signFlag(x) != d128_signFlag(y) && rounding == ROUND_TOWARD_NEGATIVE);
            return d128_zero(resultSign, imin(d128_qExp(x), d128_qExp(y)));
        }
        return preferMinimumQExp_exact(y, d128_qExp(x));
    }
    if (d128_isZER(y)) {
        return preferMinimumQExp_exact(x, d128_qExp(y));
    }
    return addFnzFnz_rnd_ctxnull(x, y, rounding, ctxnull);
}

D128 addFnzFnz_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    int qAligned = imin(d128_qExp(x), d128_qExp(y));
    int absXShift = d128_qExp(x) - qAligned; // one of these is zero
    int absYShift = d128_qExp(y) - qAligned;
    if (absXShift + absYShift <= 4) {
        // Exponents nearly aligned: align without overflowing 128 bits.
        U128 xCoeffAligned = absXShift == (0) ? d128_u128(x) : mulPow10_128_128(x.ubdLo64, d128_hi49(x), absXShift);
        U128 yCoeffAligned = absYShift == (0) ? d128_u128(y) : mulPow10_128_128(y.ubdLo64, d128_hi49(y), absYShift);

        bool resultSign;
        U128 resultCoeff;
        if (d128_signFlag(x) == d128_signFlag(y)) {
            resultSign = d128_signFlag(x);
            resultCoeff = add_128_128x128(xCoeffAligned.dw0, xCoeffAligned.dw1,
                                          yCoeffAligned.dw0, yCoeffAligned.dw1);
        } else {
            // Aligned coefficients, opposite signs: |x| - |y|; swap means
            // |x| < |y|.
            Diff128Swap ds = subAbs_d128swap_128x128(xCoeffAligned.dw0, xCoeffAligned.dw1,
                                                     yCoeffAligned.dw0, yCoeffAligned.dw1);
            if (isZero_bool_128(ds.diffDw0, ds.diffDw1)) {
                return d128_zero(rounding == ROUND_TOWARD_NEGATIVE, qAligned);
            }
            resultSign = d128_signFlag(x) != ds.swap;
            resultCoeff = fromLoHi_128_64x64(ds.diffDw0, ds.diffDw1);
        }
        if (isLt_pow10_34_bool_128(resultCoeff.dw0, resultCoeff.dw1)) {
            return d128_fromSignQExpCoeff(resultSign, qAligned, resultCoeff);
        }
        return finalize_128_ctxnull(resultSign, qAligned, resultCoeff, RESIDUE_EXACT, rounding, ctxnull);
    }
    if (d128_signFlag(x) == d128_signFlag(y)) {
        return addFnzFnzUnalignedLikeSign_rnd_ctxnull(x, y, rounding, ctxnull);
    } else {
        return addFnzFnzUnalignedUnlikeSign_rnd_ctxnull(x, y, rounding, ctxnull);
    }
}

// MARK: - Unaligned helpers

static D128 addFnzFnzUnalignedLikeSign_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    int xQ = d128_qExp(x);
    int yQ = d128_qExp(y);
    verify("", xQ != yQ);
    verify("", d128_signFlag(x) == d128_signFlag(y));

    D128 m, n;
    int mQ, nQ;
    if (xQ > yQ) {
        m = x;
        n = y;
        mQ = xQ;
        nQ = yQ;
    } else {
        m = y;
        n = x;
        mQ = yQ;
        nQ = xQ;
    }
    int mDigitLen = d128_digitLen(m);
    int qDelta = mQ - nQ;
    verify("", qDelta > 0);
    int headroom = 34 - mDigitLen;
    int shiftLeft = imin(imax(headroom, 0), qDelta);
    U128 zCoeff = shiftLeft == (0) ? d128_u128(m) : mulPow10_128_128(m.ubdLo64, d128_hi49(m), shiftLeft);
    int qAlign = mQ - shiftLeft;
    int shiftRight = qAlign - nQ;
    // MQ FAST TAIL: gap fully absorbed into m's headroom (shiftRight == 0), so n
    // already sits at the result scale and, being the same sign, its coefficient
    // simply adds. The sum is EXACT: skip the div-by-zero and residue finalize.
    if (shiftRight == 0) {
        U128 nCoeff = d128_u128(n);
        U128 sum = add_128_128x128(zCoeff.dw0, zCoeff.dw1, nCoeff.dw0, nCoeff.dw1);
        if (isLt_pow10_34_bool_128(sum.dw0, sum.dw1)) {
            return d128_fromSignQExpCoeff(d128_signFlag(m), qAlign, sum);
        }
        return finalize_128_ctxnull(d128_signFlag(m), qAlign, sum, RESIDUE_EXACT, rounding, ctxnull);
    }
    // Fully Swamped fast path: n lies strictly below the result's least-
    // significant digit (shiftRight > digitLen(n)), so its whole value is a
    // strictly-less-than-half sticky residue and adds nothing to the coefficient.
    // This is the dominant (~95%) far case; skip the wide divide and the add.
    // Output is identical to the divide path, which returns quot=0 / RESIDUE_LT_HALF.
    // (Borderline Swamped -- shiftRight == digitLen(n) -- is NOT taken here: its
    // residue is leading-digit-derived, so it falls through to the divide path.)
    if (shiftRight >= 35 || shiftRight > d128_digitLen(n)) {
        // zCoeff is m filled to <= 34 digits (< 10^34, nonzero); take the
        // specialized no-trim Fully Swamped entry. The discarded n is strictly
        // less than half a ULP, so the residue is LT_HALF.
        return finalizeSwampedFnz_128_ctxnull(d128_signFlag(m), qAlign, zCoeff, RESIDUE_LT_HALF,
                                          rounding, ctxnull);
    }
    Quot128Residue qr = div_128_pow10_checked_q128res(d128_u128(n), shiftRight);
    U128 q = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    Residue residue = qr.residue;
    zCoeff = add_128_128x128(zCoeff.dw0, zCoeff.dw1, q.dw0, q.dw1);
    return finalizeAddSubFnz_128_ctxnull(d128_signFlag(m), qAlign, zCoeff, residue, rounding, ctxnull);
}

static D128 addFnzFnzUnalignedUnlikeSign_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    verify("", d128_qExp(x) != d128_qExp(y));
    verify("", d128_signFlag(x) != d128_signFlag(y));
    int cmp = cmpMagFnzFnz(x, y);
    if (cmp > 0) {
        return subMagUnalignedFnzFnz_rnd_ctxnull(d128_signFlag(x), x, y, rounding, ctxnull);
    } else if (cmp < 0) {
        return subMagUnalignedFnzFnz_rnd_ctxnull(d128_signFlag(y), y, x, rounding, ctxnull);
    } else {
        return d128_zero(rounding == ROUND_TOWARD_NEGATIVE, imin(d128_qExp(x), d128_qExp(y)));
    }
}

static D128 addNonFinite_rnd_ctxnull(D128 x, D128 y, Context *ctxnull) {
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    // at least one is infinite
    verify("", d128_isINF(x) || d128_isINF(y));
    if (d128_isFIN(x)) { return y; }
    if (d128_isFIN(y)) { return x; }
    if (d128_signFlag(x) == d128_signFlag(y)) { return x; }
    return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_MAGNITUDE_SUBTRACTION_OF_INFINITIES, D128_QNAN0);
}

// MARK: - Shared helpers

D128 preferMinimumQExp_exact(D128 x, int otherExp) {
    bool xSign = d128_signFlag(x);
    int xQ = d128_qExp(x);
    U128 xCoeff = d128_u128(x);
    int delta = xQ - otherExp;
    if (delta <= 0) {
        return x;
    }
    int headroom = imax(0, 34 - d128_digitLen(x));
    if (headroom == 0) {
        return x;
    }
    int expRoom = xQ + 6176;
    int shiftLeft = imin(imin(headroom, delta), expRoom);
    U128 zCoeff = shiftLeft == (0) ? xCoeff : mulPow10_128_128(xCoeff.dw0, xCoeff.dw1, shiftLeft);
    int zQ = xQ - shiftLeft;
    verify("", isCanonical34_128(zQ, zCoeff));
    return d128_fromSignQExpCoeff(xSign, zQ, zCoeff);
}


// d128_add_slow_tte: the shared ties-to-even word paths (AddSubTte.h), a frameless
// leaf.
PRIM_NOINLINE D128 d128_add_slow_tte(D128 x, D128 y, Context *ctxnull) {
    return addSub_slow_tte(x, y, false, ctxnull);
}

// d128_add_rest_tte: the shared ties-to-even body past the word paths (AddSubTte.h),
// in one frame.
PRIM_NOINLINE D128 d128_add_rest_tte(D128 x, D128 y, Context *ctxnull) {
    return addSub_rest_tte(x, y, false, ctxnull);
}

PRIM_NOINLINE D128 d128_add05Up_ctxnull(D128 x, D128 y, Context *ctxnull) {
    Flags local = flags_make();
    Context tz = context_make(ROUND_TOWARD_ZERO, &local);
    D128 t = d128_add_slow_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
    return round05Up_finish_ctxnull(t, &local, ctxnull);
}
