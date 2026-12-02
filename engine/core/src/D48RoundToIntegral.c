// SPDX-License-Identifier: MIT
#include "D48RoundToIntegral.h"

#include "DivPow10RecipMul320.h" // divPow10_q320res, divPow10_checked_q320res
#include "U320Mul.h"             // mulPow10_320

D48 d48_roundToIntegralTiesToAway(D48 x) {
    int q = d48_qExp(x);
    if (q >= 0) {
        return x; // already integral
    }
    bool sign = d48_signFlag(x);
    if (d48_isZero(x)) {
        return d48_fromSignQExp_64x64x64(sign, 0, 0, 0, 0);
    }
    Quot320Residue qr = divPow10_checked_q320res(d48_u320(x), -q);
    U320 quot = quot320Residue_quot(qr);
    if ((qr.residue == RESIDUE_HALF) || (qr.residue == RESIDUE_GT_HALF)) {
        quot = add_320_320x64(quot, 1); // ties away from zero
    }
    return d48_fromSignQExp_160(sign, 0, u320_toU192(quot));
}

D48 d48_roundToIntegralTowardNegative(D48 x) {
    int q = d48_qExp(x);
    if (q >= 0) {
        return x; // already integral
    }
    bool sign = d48_signFlag(x);
    if (d48_isZero(x)) {
        return d48_fromSignQExp_64x64x64(sign, 0, 0, 0, 0);
    }
    Quot320Residue qr = divPow10_checked_q320res(d48_u320(x), -q);
    U320 quot = quot320Residue_quot(qr);
    if (sign && (qr.residue != RESIDUE_EXACT)) {
        quot = add_320_320x64(quot, 1);
    }
    return d48_fromSignQExp_160(sign, 0, u320_toU192(quot));
}

int64_t d48_toLongOrMin(D48 x) {
    if (d48_isZero(x)) {
        return 0;
    }
    int q = d48_qExp(x);
    bool sign = d48_signFlag(x);
    int digitLen = d48_digitLen(x);
    U320 c = d48_u320(x);

    U320 mag;
    if (q == 0) {
        mag = c;
    } else if (q > 0) {
        if (q > 18) { return INT64_MIN; }
        mag = mulPow10_320(c, q); // <= 66 digits, fits U320
    } else {
        int dropDigits = -q;
        if (dropDigits >= digitLen) { return INT64_MIN; } // |x| < 1
        Quot320Residue qr = divPow10_q320res(c, dropDigits);
        if (qr.residue != RESIDUE_EXACT) { return INT64_MIN; }
        mag = quot320Residue_quot(qr);
    }

    if ((mag.dw1 | mag.dw2 | mag.dw3 | mag.dw4) != 0) { return INT64_MIN; } // >= 2^64
    uint64_t m = (uint64_t)mag.dw0;
    if (sign) {
        if (m > (uint64_t)INT64_MAX + 1) { return INT64_MIN; }
        return (int64_t)(~m + 1); // -m
    }
    if (m > (uint64_t)INT64_MAX) { return INT64_MIN; }
    return (int64_t)m;
}
