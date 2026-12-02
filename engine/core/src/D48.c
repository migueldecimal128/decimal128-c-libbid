// SPDX-License-Identifier: MIT
#include "D48.h"

#include "D48Finalize.h" // d48_finalize_320
#include "Residue.h"     // RESIDUE_EXACT
#include "U320Mul.h"     // mul_320_192x192

const D48 D48_ZERO = {.coeffDw0 = 0, .coeffDw1 = 0, .coeffDw2 = 0, .qExpAndSignBit = 0};

D48 d48_multiply(D48 x, D48 y) {
    bool zSign = d48_signFlag(x) != d48_signFlag(y);
    int zExp = d48_qExp(x) + d48_qExp(y);
    U320 p = mul_320_192x192(d48_u160(x), d48_u160(y));
    return d48_finalize_320(zSign, zExp, p, RESIDUE_EXACT);
}

D48 d48_square(D48 x) {
    int zExp = d48_qExp(x) + d48_qExp(x);
    U320 p = mul_320_192x192(d48_u160(x), d48_u160(x));
    return d48_finalize_320(false, zExp, p, RESIDUE_EXACT);
}

D48 d48_fromInt32(int64_t n) {
    uint64_t mag = (n < 0) ? (~(uint64_t)n + 1) : (uint64_t)n; // |n|, INT64_MIN safe
    return d48_fromSignQExp_64x64x64(n < 0, 0, (int64_t)mag, 0, 0);
}
