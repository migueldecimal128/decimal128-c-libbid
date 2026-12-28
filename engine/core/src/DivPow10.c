// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "DivPow10.h"

#include "CalcBitLenDigitLen.h" // digitLen_int_128, digitLen_int_256
#include "DivMagic.h"           // div1e1_q128res_128_magic
#include "DivPow10Barrett.h"    // divPow10_q*res_*_barrett, BARRETT_POW10_MAX
#include "DivPow10RecipMul128.h" // divPow10_q128res_128_recipmul
#include "DivPow10RecipMul192.h" // divPow10_q128res_192_recipmul
#include "DivPow10RecipMul256.h" // divPow10_q128res_256_recipmul
#include "Residue.h"            // residueFromDecadeWithDigitLen_128/256, residueMerge
#include "U128Arith.h"          // isZero_bool_128
#include "Verify.h"

static int imin(int a, int b) { return (a < b) ? a : b; }

Quot128Residue div_128_pow10_checked_q128res(U128 x, int pow10) {
    verify("", pow10 >= 0 && pow10 <= 13000);
    if (pow10 == 0) {
        Quot128Residue r = {.quotDw0 = x.dw0, .quotDw1 = x.dw1, .residue = RESIDUE_EXACT};
        return r;
    }
    int digitLen = digitLen_int_128(x.dw0, x.dw1);
    if (pow10 < digitLen) {
        return div_128_pow10_q128res(x, pow10);
    }
    Residue residue;
    if (pow10 > digitLen) {
        residue = (digitLen > 0) ? RESIDUE_LT_HALF : RESIDUE_EXACT;
    } else { // pow10 == digitLen
        residue = residueFromDecadeWithDigitLen_128(x.dw0, x.dw1, digitLen);
    }
    Quot128Residue r = {.quotDw0 = 0, .quotDw1 = 0, .residue = residue};
    return r;
}

Quot128Residue div_128_pow10_q128res(U128 x, int pow10) {
    verify("", pow10 >= 1 && pow10 < digitLen_int_128(x.dw0, x.dw1));
    // A single reciprocal-multiply kernel covers pow10 2..38 uniformly,
    // replacing the former barrett/direct/rrmp10 three-way split (a win or
    // break-even at every pow10 on both arm64 and x86, and it closes the 37/38
    // gap the rrmp10 path could not reach). pow10 == 1 keeps the divide-by-10
    // magic: divisor 10 collapses the residue to a single-digit lookup, which
    // the generic kernel cannot match at runtime pow10.
    if (pow10 == 1) {
        return div1e1_q128res_128_magic(x.dw0, x.dw1);
    }
    return divPow10_q128res_128_recipmul(x.dw0, x.dw1, pow10);
}

Quot256Residue div_256_pow10_checked_q256res(U256 x, int pow10) {
    verify("", pow10 >= 0 && pow10 <= 19000);
    if (pow10 == 0) {
        Quot256Residue r = {.quotDw0 = x.dw0, .quotDw1 = x.dw1, .quotDw2 = x.dw2,
                            .quotDw3 = x.dw3, .residue = RESIDUE_EXACT};
        return r;
    }
    int digitLen = digitLen_int_256(x.dw0, x.dw1, x.dw2, x.dw3);
    if (pow10 < digitLen) {
        // Fits-128 fast path: when the quotient is <= 34 digits it fits 128 bits, so use
        // the single-shot recipmul q128res instead of the multi-chunk Barrett q256res loop
        // (the FMA analog of the wide-mul finalize routing). Only the genuinely-wide tail
        // (quotient > 128 bits) still needs Barrett's 256-bit quotient. Transparent: same
        // value/residue, widened to 256 with zero high half.
        if (digitLen - pow10 <= 34) {
            Quot128Residue qr = div_256_pow10_q128res(x, pow10);
            Quot256Residue r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1,
                                .quotDw2 = 0, .quotDw3 = 0, .residue = qr.residue};
            return r;
        }
        return div_256_pow10_q256res(x, pow10);
    }
    Residue residue;
    if (pow10 > digitLen) {
        residue = (digitLen > 0) ? RESIDUE_LT_HALF : RESIDUE_EXACT;
    } else {
        residue = residueFromDecadeWithDigitLen_256(x, digitLen);
    }
    Quot256Residue r = {.quotDw0 = 0, .quotDw1 = 0, .quotDw2 = 0, .quotDw3 = 0, .residue = residue};
    return r;
}

// MARK: - 256-bit dispatch

Quot256Residue div_256_pow10_q256res(U256 x, int pow10) {
    int pow10Remaining = pow10;
    Residue totalResidue = RESIDUE_EXACT;
    U256 quotient = x;
    while (pow10Remaining > 0 && !isZero_bool_128(quotient.dw2, quotient.dw3)) {
        int chunk = imin(pow10Remaining, BARRETT_POW10_MAX);
        Quot256Residue qr = divPow10_q256res_256_barrett(quotient.dw0, quotient.dw1, quotient.dw2, quotient.dw3, chunk);
        U256 quot = {.dw0 = qr.quotDw0, .dw1 = qr.quotDw1, .dw2 = qr.quotDw2, .dw3 = qr.quotDw3};
        totalResidue = residueMerge(qr.residue, totalResidue);
        quotient = quot;
        pow10Remaining -= chunk;
    }
    while (pow10Remaining > 0) {
        verify("", isZero_bool_128(quotient.dw2, quotient.dw3));
        int chunk = imin(pow10Remaining, BARRETT_POW10_MAX);
        Quot128Residue qr = divPow10_q128res_128_barrett(quotient.dw0, quotient.dw1, chunk);
        totalResidue = residueMerge(qr.residue, totalResidue);
        U256 next = {.dw0 = qr.quotDw0, .dw1 = qr.quotDw1, .dw2 = 0, .dw3 = 0};
        quotient = next;
        pow10Remaining -= chunk;
    }
    Quot256Residue r = {.quotDw0 = quotient.dw0, .quotDw1 = quotient.dw1,
                        .quotDw2 = quotient.dw2, .quotDw3 = quotient.dw3, .residue = totalResidue};
    return r;
}

Quot128Residue div_256_pow10_q128res(U256 x, int pow10) {
    if (pow10 == 0) {
        if (!isZero_bool_128(x.dw2, x.dw3)) {
            impossible("div_256_pow10_q128res: pow10 == 0 quotient overflows U128");
        }
        Quot128Residue r = {.quotDw0 = x.dw0, .quotDw1 = x.dw1, .residue = RESIDUE_EXACT};
        return r;
    }
    if (isZero_bool_128(x.dw2, x.dw3)) {
        U128 lo = {.dw0 = x.dw0, .dw1 = x.dw1};
        return div_128_pow10_q128res(lo, pow10);
    }
    // 3x3 fast path: when the stripped dividend A = x>>(pow10-1) fits 3 limbs
    // (A < 2^191) the reciprocal also fits 3 limbs, so the recip multiply is a
    // 192x192 comba -- 9 macs vs the 4x4's 16 (DivPow10RecipMul192WorkOrder.md).
    // aBits(A) = bitLen(x)-(pow10-1), so A < 2^191  <=>  bitLen(x) <= 190 + pow10.
    if (bitLen_int_256(x.dw0, x.dw1, x.dw2, x.dw3) <= 190 + pow10) {
        return divPow10_q128res_192_recipmul(x.dw0, x.dw1, x.dw2, x.dw3, pow10);
    }
    // A single reciprocal-multiply kernel (D47) covers the whole 256-bit-dividend
    // q128res range pow10 1..77, replacing the former barrett(<=13)/barrett-loop(>13)
    // split. It is flat in k where the barrett-loop grew with k, so it is a win
    // across the range (and retires the rrmp10-256 machinery). Mirrors the 128-bit
    // recipmul collapse (D45).
    return divPow10_q128res_256_recipmul(x.dw0, x.dw1, x.dw2, x.dw3, pow10);
}
