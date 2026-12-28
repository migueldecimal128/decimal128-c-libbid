// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "Residue.h"

#include "PrimitiveTables.h" // pow10_128_dw0/Dw1, pow10_256_dw0..3
#include "Tier0.h"           // ushr_64_64, ucmp_int_64x64
#include "U128Arith.h"       // shl_128_128, shr_128_128, cmp_int_128x128, isZero_bool_128
#include "U256.h"            // cmp_int_256x256
#include "U256.h"

Residue residueMerge(Residue leftResidue, Residue rightResidue) {
    verify("", ((leftResidue | rightResidue) & ~3) == 0);
    // The final & 3 masking is not strictly necessary but matches the source.
    return (leftResidue | (rightResidue >> 1) | (rightResidue & 1)) & 3;
}

Residue residueSubtractionInverse(Residue residue) {
    verify("", (residue & ~3) == 0);
    // Subtraction inverse map, nybbles low-index-first:
    //   0->0, 1->3, 2->2, 3->1  =>  0x1230
    const int INVERSE_MAP = 0x1230;
    return (INVERSE_MAP >> (residue << 2)) & 0x3;
}

Residue residueFromRemainderDivisor_256(U256 remainder, U256 divisor) {
    if ((remainder.dw3 >> 63) == 0) {
        // hi = (dw2,dw3), lo = (dw0,dw1).
        if (isZero_bool_128(remainder.dw2 | remainder.dw0, remainder.dw3 | remainder.dw1)) {
            return RESIDUE_EXACT;
        }
        U256 doubled = shl1_256_256(remainder.dw0, remainder.dw1, remainder.dw2, remainder.dw3);
        int c = cmp_int_256x256(doubled.dw0, doubled.dw1, doubled.dw2, doubled.dw3,
                                divisor.dw0, divisor.dw1, divisor.dw2, divisor.dw3);
        int ge = c >= (0) ? 1 : 0;
        int eq = c == (0) ? 1 : 0;
        return (ge << 1) | (1 ^ eq);
    }
    return RESIDUE_GT_HALF;
}

Residue residueFromDecadeWithDigitLen_128(int64_t dw0, int64_t dw1, int digitLen) {
    // Cannot merge with residueFromRemainderDivisor_128: digitLen could be 39
    // but 10^39 does not fit in 128 bits.
    if (digitLen >= 0 && digitLen <= 38) {
        U128 halfPow10 = shr_128_128(pow10_128_dw0(digitLen), pow10_128_dw1(digitLen), 1);
        int c = cmp_int_128x128(dw0, dw1, halfPow10.dw0, halfPow10.dw1);
        int ge = c >= (0) ? 1 : 0;
        int eq = c == (0) ? 1 : 0;
        return (ge << 1) | (1 ^ eq);
    }
    verify("", digitLen == 39);
    return RESIDUE_LT_HALF;
}

Residue residueFromDecadeWithDigitLen_256(U256 u256, int digitLen) {
    if (isZero_bool_128(u256.dw2, u256.dw3)) {
        verify("", digitLen >= 0 && digitLen <= 39);
        return residueFromDecadeWithDigitLen_128(u256.dw0, u256.dw1, digitLen);
    }
    if (digitLen >= 39 && digitLen <= 77) {
        int i = digitLen - 39;
        U256 halfPow10 = shr1_256_256(pow10_256_dw0(i), pow10_256_dw1(i),
                                      pow10_256_dw2(i), pow10_256_dw3(i));
        int c = cmp_int_256x256(u256.dw0, u256.dw1, u256.dw2, u256.dw3,
                                halfPow10.dw0, halfPow10.dw1, halfPow10.dw2, halfPow10.dw3);
        int ge = c >= (0) ? 1 : 0;
        int eq = c == (0) ? 1 : 0;
        return (ge << 1) | (1 ^ eq);
    }
    impossible("invalid digitLen");
}

Residue residueFromRemainderPow10_64(int64_t remainder, int pow10) {
    return residueFromRemainderDivisor_64(remainder, pow10_128_dw0(pow10));
}

Residue residueFromRemainderDivisor_64(int64_t remainder, int64_t divisor) {
    if (ushr_64_64(remainder, 63) == 0) {
        if (remainder == 0) { return RESIDUE_EXACT; }
        int64_t doubled = (int64_t)((uint64_t)remainder << 1);
        // doubled vs divisor: -1 -> LT, 0 -> HALF, +1 -> GT.
        int c = ucmp_int_64x64(doubled, divisor);
        int ge = c >= (0) ? 1 : 0;
        int eq = c == (0) ? 1 : 0;
        return (ge << 1) | (1 ^ eq);
    }
    return RESIDUE_GT_HALF;
}

Residue residueFromRemainderPow10_128(int64_t remDw0, int64_t remDw1, int pow10) {
    verify("", pow10 >= 0 && pow10 <= 38);
    return residueFromRemainderDivisor_128(remDw0, remDw1, pow10_128_dw0(pow10), pow10_128_dw1(pow10));
}

Residue residueFromRemainderDivisor_128(int64_t remDw0, int64_t remDw1,
                                        int64_t divDw0, int64_t divDw1) {
    if ((remDw1 >> 63) == 0) {
        if (isZero_bool_128(remDw0, remDw1)) { return RESIDUE_EXACT; }
        U128 doubled = shl_128_128(remDw0, remDw1, 1);
        int c = cmp_int_128x128(doubled.dw0, doubled.dw1, divDw0, divDw1);
        int ge = c >= (0) ? 1 : 0;
        int eq = c == (0) ? 1 : 0;
        return (ge << 1) | (1 ^ eq);
    }
    return RESIDUE_GT_HALF;
}
