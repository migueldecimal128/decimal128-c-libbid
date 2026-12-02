// SPDX-License-Identifier: MIT
#include "D48Div.h"

#include "D48Finalize.h" // d48_finalize_320
#include "U320DivMG.h"   // divRem_320_160_mg
#include "U320Mul.h"     // mulPow10_320
#include "U320Pow10.h"   // residueFromRemainderDivisor_320
#include "Verify.h"

// D48 divide (ties-to-even). Mirrors d38_divide: the numerator is scaled so
// the quotient lands in [10^47, 10^49) -- 48 or 49 digits -- and the full U320
// quotient goes to d48_finalize_320, which scales the 49-digit case down. So
// the result always has exactly 48 digits, exact quotients included. The
// division is the 320/160 MG kernel.
D48 d48_divide(D48 x, D48 y) {
    verify("", !d48_isZero(y));
    if (d48_isZero(x)) {
        return D48_ZERO;
    }
    bool zSign = d48_signFlag(x) != d48_signFlag(y);
    int digitLenDelta = d48_digitLen(x) - d48_digitLen(y);
    int numeratorScale = 48 - digitLenDelta;
    verify("", numeratorScale > 0);

    // At most 48 + digitLen(y) <= 96 digits: fits U320.
    U320 scaledNumerator = mulPow10_320(d48_u320(x), numeratorScale);
    Quot320Rem160 qr = divRem_320_160_mg(scaledNumerator, d48_u160(y));
    Residue residue = residueFromRemainderDivisor_320(u320_fromU192(quot320Rem160_rem(qr)), d48_u320(y));

    // x/y = quotient * 10^(qExp(x) - qExp(y) - numeratorScale).
    int qExp = d48_qExp(x) - d48_qExp(y) - numeratorScale;
    return d48_finalize_320(zSign, qExp, quot320Rem160_quot(qr), residue);
}
