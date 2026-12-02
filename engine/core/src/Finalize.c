// SPDX-License-Identifier: MIT
#include "Finalize.h"

#include "D128NextUpDown.h" // maxFiniteMagnitude, minFiniteMagnitude

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h" // digitLen_int_128
#include "DivPow10.h"           // div_128_pow10_q128res
#include "MulPow10.h"           // mulPow10_128_128
#include "PrimitiveTables.h"    // pow10_128_dw0/Dw1, isLt_pow10_34_bool_128
#include "U128Arith.h"          // add/sub/cmp/isZero
#include "Verify.h"

static D128 finalize_128_nonTrivial_ctxnull(bool sign, int qExpIn, U128 coeffIn,
                                        Residue residueIn, Round rounding, Context *ctxnull);
static D128 finalizeZero_ctxnull(bool sign, int qExp, Residue residue, Round rounding,
                             Context *ctxnull);
static D128 finalizeZero_quiet(bool sign, int qExp, Residue residue);
static D128 finalizeUnderflowRegion_128_ctxnull(bool sign, int qExp, U128 coeff, Residue residue,
                                            Round rounding, Context *ctxnull);
static D128 finalizeUnderflowExactBoundary_ctxnull(bool sign, Residue residue, Round rounding,
                                               Context *ctxnull);
static D128 finalizeSubnormal_ctxnull(bool sign, int64_t coeffDw0, int64_t coeffDw1, Residue residue,
                                  Round rounding, Context *ctxnull);
static D128 roundAndPack_128_ctxnull(bool sign, int qExpIn, int64_t coeffDw0, int64_t coeffDw1,
                                 Residue totalResidue, Round rounding, Context *ctxnull);
static D128 finalizeClamping_128(bool sign, int64_t coeffDw0, int64_t coeffDw1, int qExp);
static D128 finalizeFullWidth_256_ctxnull(bool sign, int qExpIn, U256 u256In, Residue residueIn,
                                      Round rounding, Context *ctxnull);
static D128 finalizeUnderflowRegion_256_ctxnull(bool sign, int qExp, U256 u256, Residue residue,
                                            Round rounding, Context *ctxnull);

static U128 u128_one(void) {
    U128 v = {.dw0 = 1, .dw1 = 0};
    return v;
}

static int imax(int a, int b) { return (a > b) ? a : b; }

D128 finalize_128_ctxnull(bool sign, int qExpIn, U128 coeffIn, Residue residueIn,
                      Round rounding, Context *ctxnull) {
    // Step 1: fast path -- EXACT residue and already in valid decimal128 range.
    if (residueIn == RESIDUE_EXACT) {
        if (isCanonical34_128(qExpIn, coeffIn)) {
            return d128_fromSignQExpCoeff(sign, qExpIn, coeffIn);
        }
        if (isZero_bool_128(coeffIn.dw0, coeffIn.dw1)) {
            return d128_zero(sign, qExpIn);
        }
    }
    // Step 2: zero coefficient not caught by the fast path.
    if (isZero_bool_128(coeffIn.dw0, coeffIn.dw1)) {
        return finalizeZero_ctxnull(sign, qExpIn, residueIn, rounding, ctxnull);
    }
    return finalize_128_nonTrivial_ctxnull(sign, qExpIn, coeffIn, residueIn, rounding, ctxnull);
}

D128 finalizeAddSubFnz_128_ctxnull(bool sign, int qExpIn, U128 coeffIn, Residue residueIn,
                               Round rounding, Context *ctxnull) {
    // Contract (see Finalize.h): qExp >= -6176 and coeff < 10^35. The coefficient
    // may be zero (cancellation in the subtract path).
    verify("", qExpIn >= -6176);
    verify("", cmp_int_128x128_pow10(coeffIn.dw0, coeffIn.dw1, 35) < 0);
    if (isZero_bool_128(coeffIn.dw0, coeffIn.dw1)) {
        return finalizeZero_ctxnull(sign, qExpIn, residueIn, rounding, ctxnull);
    }
    // At most one decade over precision: a single 10^34 compare replaces the
    // general digit-length scan, and the trim is exactly divide-by-10.
    int64_t coeff0 = coeffIn.dw0;
    int64_t coeff1 = coeffIn.dw1;
    if (cmp_int_128x128_pow10(coeff0, coeff1, 34) >= 0) {
        U128 c = {.dw0 = coeff0, .dw1 = coeff1};
        Quot128Residue qr = div_128_pow10_q128res(c, 1);
        coeff0 = qr.quotDw0;
        coeff1 = qr.quotDw1;
        residueIn = residueMerge(qr.residue, residueIn);
        qExpIn += 1;
    }
    return roundAndPack_128_ctxnull(sign, qExpIn, coeff0, coeff1, residueIn, rounding, ctxnull);
}

D128 finalizeSwampedFnz_128_ctxnull(bool sign, int qExpIn, U128 coeffIn, Residue residueIn,
                                Round rounding, Context *ctxnull) {
    // Contract (see Finalize.h): coeff != 0, coeff < 10^34, qExp in [-6176, 6111],
    // residue != RESIDUE_EXACT (a swamped operand is always inexact, so there is
    // never a precision trim and the result always signals inexact).
    verify("", qExpIn >= -6176 && qExpIn <= 6111);
    verify("", !isZero_bool_128(coeffIn.dw0, coeffIn.dw1));
    verify("", cmp_int_128x128_pow10(coeffIn.dw0, coeffIn.dw1, 34) < 0);
    verify("", residueIn != RESIDUE_EXACT);
    int64_t coeff0 = coeffIn.dw0;
    int64_t coeff1 = coeffIn.dw1;
    bool isOdd = (coeff0 & 1) != 0;
    if (needsRoundUp(rounding, sign, isOdd, residueIn)) {
        U128 incremented = add_128_128x128(coeff0, coeff1, 1, 0);
        coeff0 = incremented.dw0;
        coeff1 = incremented.dw1;
        if (cmp_int_128x128_pow10(coeff0, coeff1, 34) == 0) { // rolled over the decade
            coeff0 = pow10_128_dw0(33);
            coeff1 = pow10_128_dw1(33);
            qExpIn += 1;
            if (qExpIn > 6111) {
                // 10^33 cannot absorb the excess exponent within 34 digits, so a
                // rollover at the max exponent always overflows (never clamps).
                return finalizeOverflow_ctxnull(sign, rounding, ctxnull);
            }
        }
    }
    D128 z = decimalFNZ_64x64(sign, qExpIn, coeff0, coeff1);
    // The residue is never exact, so the result is always inexact.
    return ctxnull != (NULL) ? ctxSignalInexact_ctxnull(ctxnull, z) : z;
}

D128 finalize_128_quiet(bool sign, int qExpIn, U128 coeffIn, Residue residueIn) {
    if (residueIn == RESIDUE_EXACT) {
        if (isCanonical34_128(qExpIn, coeffIn)) {
            return d128_fromSignQExpCoeff(sign, qExpIn, coeffIn);
        }
        if (isZero_bool_128(coeffIn.dw0, coeffIn.dw1)) {
            return d128_zero(sign, qExpIn);
        }
    }
    if (isZero_bool_128(coeffIn.dw0, coeffIn.dw1)) {
        return finalizeZero_quiet(sign, qExpIn, residueIn);
    }
    return finalize_128_nonTrivial_ctxnull(sign, qExpIn, coeffIn, residueIn, ROUND_TIES_TO_EVEN, NULL);
}

static D128 finalize_128_nonTrivial_ctxnull(bool sign, int qExpIn, U128 coeffIn,
                                        Residue residueIn, Round rounding, Context *ctxnull) {
    // Step 4: underflow -- divert iff range truncation exceeds precision truncation.
    int rangeTruncationNeeded = -6176 - qExpIn;
    int precisionTruncationNeeded = imax(digitLen_int_128(coeffIn.dw0, coeffIn.dw1) - 34, 0);
    if (rangeTruncationNeeded > precisionTruncationNeeded) {
        return finalizeUnderflowRegion_128_ctxnull(sign, qExpIn, coeffIn, residueIn, rounding, ctxnull);
    }

    // Step 5: normalize to <= precision, accumulating residue.
    Residue totalResidue = residueIn;
    int64_t coeff0 = coeffIn.dw0;
    int64_t coeff1 = coeffIn.dw1;
    int qExp = qExpIn;
    if (precisionTruncationNeeded > 0) {
        Quot128Residue qr = div_128_pow10_q128res(coeffIn, precisionTruncationNeeded);
        coeff0 = qr.quotDw0;
        coeff1 = qr.quotDw1;
        totalResidue = residueMerge(qr.residue, totalResidue);
        qExp += precisionTruncationNeeded;
        verify("", digitLen_int_128(coeff0, coeff1) == 34);
    }
    verify("", digitLen_int_128(coeff0, coeff1) <= 34);

    return roundAndPack_128_ctxnull(sign, qExp, coeff0, coeff1, totalResidue, rounding, ctxnull);
}

static D128 finalizeZero_ctxnull(bool sign, int qExp, Residue residue, Round rounding,
                             Context *ctxnull) {
    verify("", qExp <= 6111);
    D128 z;
    bool isOdd = false;
    if (residue != RESIDUE_EXACT && needsRoundUp(rounding, sign, isOdd, residue)) {
        if (qExp < -6176) {
            return finalizeUnderflowRegion_128_ctxnull(sign, qExp, u128_one(), residue, rounding, ctxnull);
        } else {
            z = decimalFNZ_64x64(sign, qExp, 1, 0);
        }
    } else {
        z = d128_zero(sign, qExp);
    }
    if (residue != RESIDUE_EXACT && ctxnull != NULL) {
        return ctxSignalInexact_ctxnull(ctxnull, z);
    }
    return z;
}

D128 finalizeOverflow_ctxnull(bool sign, Round rounding, Context *ctxnull) {
    D128 z;
    if (roundingOverflowsToInfinity(rounding, sign)) {
        z = d128_infinity(sign);
    } else {
        z = maxFiniteMagnitude(sign);
    }
    if (ctxnull != NULL) {
        return ctxSignalInexactOverflow_ctxnull(ctxnull, z);
    }
    return z;
}

static D128 finalizeUnderflowRegion_128_ctxnull(bool sign, int qExp, U128 coeff, Residue residue,
                                            Round rounding, Context *ctxnull) {
    // IEEE 754 7.5 underflow -- handle the subnormal region.
    verify("", qExp < -6176);
    int truncationNeeded = -6176 - qExp;
    int digitLen = digitLen_int_128(coeff.dw0, coeff.dw1);
    if (truncationNeeded > digitLen) {
        return finalizeUnderflowFullySwamped(sign, rounding, ctxnull);
    }
    if (truncationNeeded == digitLen) {
        Residue scaleResidue = residueFromDecadeWithDigitLen_128(coeff.dw0, coeff.dw1, digitLen);
        Residue totalResidue = residueMerge(scaleResidue, residue);
        return finalizeUnderflowExactBoundary_ctxnull(sign, totalResidue, rounding, ctxnull);
    }
    verify("", truncationNeeded > 0 && truncationNeeded < digitLen);
    Quot128Residue qr = div_128_pow10_q128res(coeff, truncationNeeded);
    Residue scaleResidue = qr.residue;
    Residue totalResidue = residueMerge(scaleResidue, residue);
    return finalizeSubnormal_ctxnull(sign, qr.quotDw0, qr.quotDw1, totalResidue, rounding, ctxnull);
}

static D128 finalizeUnderflowRegion_256_ctxnull(bool sign, int qExp, U256 u256, Residue residue,
                                            Round rounding, Context *ctxnull) {
    verify("", qExp < -6176);
    int truncationNeeded = -6176 - qExp;
    int digitLen = digitLen_int_256(u256.dw0, u256.dw1, u256.dw2, u256.dw3);
    if (truncationNeeded > digitLen) {
        return finalizeUnderflowFullySwamped(sign, rounding, ctxnull);
    }
    if (truncationNeeded == digitLen) {
        Residue scaleResidue = residueFromDecadeWithDigitLen_256(u256, digitLen);
        Residue totalResidue = residueMerge(scaleResidue, residue);
        return finalizeUnderflowExactBoundary_ctxnull(sign, totalResidue, rounding, ctxnull);
    }
    verify("", truncationNeeded > 0 && truncationNeeded < digitLen);
    Quot128Residue qr = div_256_pow10_q128res(u256, truncationNeeded);
    Residue totalResidue = residueMerge(qr.residue, residue);
    return finalizeSubnormal_ctxnull(sign, qr.quotDw0, qr.quotDw1, totalResidue, rounding, ctxnull);
}

D128 finalizeUnderflowFullySwamped(bool sign, Round rounding, Context *ctxnull) {
    // Fully swamped -- becomes zero or min finite, depending on rounding. Always
    // inexact, but the caller may want a quiet result.
    D128 z;
    if (roundingUnderflowsToZero(rounding, sign)) {
        z = d128_zero(sign, -6176);
    } else {
        z = minFiniteMagnitude(sign);
    }
    if (ctxnull != NULL) {
        return ctxSignalInexactUnderflow_ctxnull(ctxnull, z);
    }
    return z;
}

static D128 finalizeUnderflowExactBoundary_ctxnull(bool sign, Residue residue, Round rounding,
                                               Context *ctxnull) {
    D128 z;
    bool isOdd = false;
    if (needsRoundUp(rounding, sign, isOdd, residue)) {
        z = minFiniteMagnitude(sign);
    } else {
        z = d128_zero(sign, -6176);
    }
    if (ctxnull != NULL) {
        return ctxSignalInexactUnderflow_ctxnull(ctxnull, z);
    }
    return z;
}

static D128 finalizeSubnormal_ctxnull(bool sign, int64_t coeffDw0, int64_t coeffDw1, Residue residue,
                                  Round rounding, Context *ctxnull) {
    verify("", digitLen_int_128(coeffDw0, coeffDw1) <= 34);
    int64_t coeffT0 = coeffDw0;
    int64_t coeffT1 = coeffDw1;
    int qExpT = -6176;

    bool isOdd = (coeffT0 & 1) != 0;
    if (residue != RESIDUE_EXACT && needsRoundUp(rounding, sign, isOdd, residue)) {
        // Apply rounding. The inbound coefficient may have had > 34 digits, so
        // even after scaling down the round-up can overflow the decade.
        U128 rounded = add_128_128x128(coeffT0, coeffT1, 1, 0);
        coeffT0 = rounded.dw0;
        coeffT1 = rounded.dw1;
        verify("", cmp_int_128x128_pow10(coeffT0, coeffT1, 34) <= 0);
        if (cmp_int_128x128_pow10(coeffT0, coeffT1, 34) == 0) {
            coeffT0 = pow10_128_dw0(33);
            coeffT1 = pow10_128_dw1(33);
            qExpT += 1;
        }
    }
    D128 z = decimalFNZ_64x64(sign, qExpT, coeffT0, coeffT1);
    // IEEE 754 7.5: an exact rounded result does not raise underflow.
    if (residue != RESIDUE_EXACT && ctxnull != NULL) {
        return ctxSignalInexactUnderflow_ctxnull(ctxnull, z);
    }
    return z;
}

static D128 roundAndPack_128_ctxnull(bool sign, int qExpIn, int64_t coeffDw0, int64_t coeffDw1,
                                 Residue totalResidue, Round rounding, Context *ctxnull) {
    int qExp = qExpIn;
    int64_t coeff0 = coeffDw0;
    int64_t coeff1 = coeffDw1;
    verify("", digitLen_int_128(coeff0, coeff1) <= 34);
    // Step 6: rounding.
    bool applyRounding = totalResidue != RESIDUE_EXACT;
    bool isOdd = (coeff0 & 1) != 0;
    if (applyRounding && needsRoundUp(rounding, sign, isOdd, totalResidue)) {
        U128 incremented = add_128_128x128(coeff0, coeff1, 1, 0);
        coeff0 = incremented.dw0;
        coeff1 = incremented.dw1;
        // Step 6.2: rollover.
        if (cmp_int_128x128_pow10(coeff0, coeff1, 34) == 0) {
            coeff0 = pow10_128_dw0(33);
            coeff1 = pow10_128_dw1(33);
            qExp += 1;
        }
    }

    // Step 7: check final bounds.
    verify("", qExp >= -6176);
    verify("", digitLen_int_128(coeff0, coeff1) <= 34);
    if (qExp > 6111) {
        int qExcess = qExp - 6111;
        if (digitLen_int_128(coeff0, coeff1) + qExcess <= 34) {
            return finalizeClamping_128(sign, coeff0, coeff1, qExp);
        } else {
            return finalizeOverflow_ctxnull(sign, rounding, ctxnull);
        }
    }
    D128 z = decimalFNZ_64x64(sign, qExp, coeff0, coeff1);
    if (applyRounding && ctxnull != NULL) {
        return ctxSignalInexact_ctxnull(ctxnull, z);
    }
    return z;
}

bool isCanonical34_128(int qExp, U128 coeff) {
    return isLt_pow10_34_bool_128(coeff.dw0, coeff.dw1) && qExp >= -6176 && qExp <= 6111;
}

static D128 finalizeClamping_128(bool sign, int64_t coeffDw0, int64_t coeffDw1, int qExp) {
    int qExcess = qExp - 6111;
    verify("", qExcess > 0 && qExcess <= 34 - digitLen_int_128(coeffDw0, coeffDw1));

    U128 coeffScaled = mulPow10_128_128(coeffDw0, coeffDw1, qExcess);
    verify("", digitLen_int_128(coeffScaled.dw0, coeffScaled.dw1) <= 34);

    // Successful clamping does not signal -- the value is numerically equal.
    return decimalFNZ_64x64(sign, 6111, coeffScaled.dw0, coeffScaled.dw1);
}

// MARK: - 256-bit finalize (wide products)

D128 finalize_256_ctxnull(bool sign, int qExpIn, U256 u256In, Residue residueIn,
                      Round rounding, Context *ctxnull) {
    if (isZero_bool_128(u256In.dw2, u256In.dw3)) { // hi half zero
        U128 lo = {.dw0 = u256In.dw0, .dw1 = u256In.dw1};
        return finalize_128_ctxnull(sign, qExpIn, lo, residueIn, rounding, ctxnull);
    }
    return finalizeFullWidth_256_ctxnull(sign, qExpIn, u256In, residueIn, rounding, ctxnull);
}

static D128 finalizeFullWidth_256_ctxnull(bool sign, int qExpIn, U256 u256In, Residue residueIn,
                                      Round rounding, Context *ctxnull) {
    verify("", !isZero_bool_128(u256In.dw2, u256In.dw3));

    // Step 4: underflow -- divert iff range truncation exceeds precision.
    int rangeTruncationNeeded = -6176 - qExpIn;
    int precisionTruncationNeeded =
        imax(digitLen_int_256(u256In.dw0, u256In.dw1, u256In.dw2, u256In.dw3) - 34, 0);
    if (rangeTruncationNeeded > precisionTruncationNeeded) {
        return finalizeUnderflowRegion_256_ctxnull(sign, qExpIn, u256In, residueIn, rounding, ctxnull);
    }

    // Step 5: normalize to <= precision. All 129+ bit values have >= 39 digits,
    // so at least 5 digits of truncation are needed.
    verify("", precisionTruncationNeeded >= 5);
    // The quotient is always exactly 34 digits (verified below), so it fits 128
    // bits: use the single-shot recipmul256 q128res kernel, not the 3-chunk Barrett
    // q256res loop whose high half is discarded. (Mirrors Zig's Rzg2 finalize fix;
    // the wide-multiply / fma hot path, ~2x on mul XP.)
    Quot128Residue qr = div_256_pow10_q128res(u256In, precisionTruncationNeeded);
    Residue totalResidue = residueMerge(qr.residue, residueIn);
    int qExp = qExpIn + precisionTruncationNeeded;
    verify("", digitLen_int_128(qr.quotDw0, qr.quotDw1) == 34);

    return roundAndPack_128_ctxnull(sign, qExp, qr.quotDw0, qr.quotDw1, totalResidue, rounding, ctxnull);
}

static D128 finalizeZero_quiet(bool sign, int qExp, Residue residue) {
    verify("", qExp <= 6111);
    if (residue != RESIDUE_GT_HALF) {
        return d128_zero(sign, qExp);
    }
    if (qExp >= -6176) {
        return d128_fromSignQExpCoeff(sign, qExp, u128_one());
    }
    return finalizeUnderflowRegion_128_ctxnull(sign, qExp, u128_one(), residue, ROUND_TIES_TO_EVEN, NULL);
}
