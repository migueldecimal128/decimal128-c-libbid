// SPDX-License-Identifier: MIT
#include "D48Finalize.h"

#include "DivPow10RecipMul320.h" // divPow10_q320res(_320_recipmul_48/_47/_1)
#include "Residue.h"             // residueMerge
#include "U320Pow10.h"           // digitLen_320
#include "Verify.h"

// 10^47 and 10^48 as literals (D48CWorkOrder.md C-4): the carry check and the
// carry result; every other power of ten is read at its width.
static const U320 D48_POW10_47 = {.dw0 = 0x5986800000000000LL, .dw1 = (int64_t)0xB4A05BC8A8A4DE84ULL,
                                  .dw2 = 0x118427B3LL, .dw3 = 0, .dw4 = 0};
static const U320 D48_POW10_48 = {.dw0 = 0x7F41000000000000LL, .dw1 = 0x0E4395D69670B12BLL,
                                  .dw2 = (int64_t)0xAF298D05ULL, .dw3 = 0, .dw4 = 0};

static inline bool roundsHalfEven(Residue residue, U320 coeff) {
    return (residue == RESIDUE_GT_HALF) || ((residue == RESIDUE_HALF) && ((coeff.dw0 & 1) != 0));
}

// Round a < 10^48 coefficient by `residue`; a carry to 10^48 rescales to 10^47
// at qExp + 1.
static D48 d48_scaleDownTail(bool sign, int qExp, U320 coeff, Residue residue) {
    verify("", isLt_bool_320x320(coeff, D48_POW10_48));
    U320 candidate = roundsHalfEven(residue, coeff) ? add_320_320x64(coeff, 1) : coeff;
    if (isLt_bool_320x320(candidate, D48_POW10_48)) {
        if (isZero_bool_320(candidate)) {
            return D48_ZERO;
        }
        return d48_fromSignQExp_160(sign, qExp, u320_toU192(candidate));
    }
    // Round pushed us to == 10^48: scale down by 10 (exact).
    verify("", cmp_int_320x320(candidate, D48_POW10_48) == 0);
    return d48_fromSignQExp_160(sign, qExp + 1, u320_toU192(D48_POW10_47));
}

D48 d48_finalize_320(bool sign, int qExp, U320 coeff, Residue residue) {
    int digitLen = digitLen_320(coeff);
    if (digitLen <= 48) {
        return d48_scaleDownTail(sign, qExp, coeff, residue);
    }
    int qDelta = digitLen - 48;
    // Fast paths for the common drops: products of two 48-digit values have
    // 95-96 digits; divide quotients 49.
    Quot320Residue qr;
    if (qDelta == 48) {
        qr = divPow10_q320res_320_recipmul_48(coeff);
    } else if (qDelta == 47) {
        qr = divPow10_q320res_320_recipmul_47(coeff);
    } else if (qDelta == 1) {
        qr = divPow10_q320res_320_recipmul_1(coeff);
    } else {
        qr = divPow10_q320res(coeff, qDelta);
    }
    Residue totalResidue = residueMerge(qr.residue, residue);
    return d48_scaleDownTail(sign, qExp + qDelta, quot320Residue_quot(qr), totalResidue);
}
