// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "DivPow10Barrett.h"

#include "BarrettStep.h"
#include "CalcBitLenDigitLen.h" // bitLen_int_256
#include "Quot64Rem64.h"
#include "Quot256Rem64.h"
#include "PrimitiveTables.h" // pow5_64, D128_BARRETT_POW5_MU, MASK54L
#include "Residue.h"     // residueFromRemainderPow10_64
#include "Tier0.h"  // lo32_64, hi32_64, ushr_64_64
#include "U128Arith.h"   // shr_128_128, isZero_bool_128
#include "U256.h"
#include "Verify.h"

static inline Quot128Rem64 barrett_128_pow5_q128r64(U128 x, int pow5);
static Quot128Rem64 barrett_128_32_mu_q128r64(int64_t xDw0, int64_t xDw1, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_256_pow5_q256r64(U256 x, int pow5);
static Quot256Rem64 barrett_64_64_mu_q256r64(int64_t dw0, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_128_32_mu_q256r64(U128 x, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_192_32_mu_q256r64(U256 x, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_256_32_mu_q256r64(U256 x, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_118_54_mu_q256r64(U256 x, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_172_54_mu_q256r64(U256 x, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_226_54_mu_q256r64(U256 x, int64_t denom, int64_t mu);
static Quot256Rem64 barrett_256_54_mu_q256r64(U256 x, int64_t denom, int64_t mu);

// Non-trapping left shift matching Swift's `<<` (high bits discarded, no UB):
// the chunk dividends/quotients exceed 2^63 (e.g. rG << 54), so a signed shift
// would be undefined. The barrettStep treats its dividend as unsigned.
static int64_t shl(int64_t v, int n) { return (int64_t)((uint64_t)v << n); }

// Computes `x / 10^pow10` and returns the exact remainder.
//
// Strategy: `10 = 2 * 5`, so dividing by `10^k` = dividing by `2^k` then by `5^k`.
// The `2^k` part is a shift; the `5^k` part uses Barrett reduction.
Quot128Rem64 divPow10_q128r64_128_barrett(int64_t xDw0, int64_t xDw1, int pow10) {
    uint64_t dw0 = (uint64_t)xDw0;
    verify("", pow10 >= 1);
    verify("", pow10 <= BARRETT_POW10_MAX);
    uint64_t loBits = dw0 & (((uint64_t)1 << pow10) - 1);
    U128 xShifted = shr_128_128(xDw0, xDw1, pow10);

    Quot128Rem64 qr = barrett_128_pow5_q128r64(xShifted, pow10);

    uint64_t remainder5 = (uint64_t)qr.remDw0;
    uint64_t remainder10 = (remainder5 << pow10) + loBits;
    Quot128Rem64 result = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1,
                           .remDw0 = (int64_t)remainder10};
    return result;
}

// Computes x / 5^pow5 using Barrett reduction. Specialized by pow5 and
// dividend bit length.
static inline Quot128Rem64 barrett_128_pow5_q128r64(U128 x, int pow5) {
    verify("", (pow5 >= 1) && (pow5 <= BARRETT_POW10_MAX));
    int64_t denom = pow5_64(pow5);
    int64_t mu = D128_BARRETT_POW5_MU[pow5];
    return barrett_128_32_mu_q128r64(x.dw0, x.dw1, denom, mu);
}

// 32-bit chunk kernel: divides a 128-bit dividend by denom (a tabulated 5^k,
// with its reciprocal mu), three Barrett steps folding the high dword and the
// two 32-bit halves of the low dword, high to low. Shared with the 256-bit
// chunk ladder.
static Quot128Rem64 barrett_128_32_mu_q128r64(int64_t xDw0, int64_t xDw1, int64_t denom, int64_t mu) {
    uint64_t dwA = (uint64_t)lo32_64(xDw0); // low 32 of dw0
    uint64_t dwB = (uint64_t)hi32_64(xDw0); // high 32 of dw0
    uint64_t dwG = (uint64_t)xDw1;

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep((int64_t)dwG, denom, mu);
    uint64_t qG = (uint64_t)qrG.quotDw0;
    uint64_t rG = (uint64_t)qrG.remDw0;
    Quot64Rem64 qrB = divRem_q64r64_64x64x64_mu_barrettStep((int64_t)((rG << 32) | dwB), denom, mu);
    uint64_t qB = (uint64_t)qrB.quotDw0;
    uint64_t rB = (uint64_t)qrB.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep((int64_t)((rB << 32) | dwA), denom, mu);
    uint64_t qA = (uint64_t)qrA.quotDw0;
    uint64_t rA = (uint64_t)qrA.remDw0;

    uint64_t q1 = qG;
    uint64_t q0 = (qB << 32) | qA;
    Quot128Rem64 result = {.quotDw0 = (int64_t)q0, .quotDw1 = (int64_t)q1, .remDw0 = (int64_t)rA};
    return result;
}

Quot128Residue divPow10_q128res_128_barrett(int64_t xDw0, int64_t xDw1, int pow10) {
    verify("", (pow10 >= 1) && (pow10 <= BARRETT_POW10_MAX));
    Quot128Rem64 qr = divPow10_q128r64_128_barrett(xDw0, xDw1, pow10);
    Residue residue = residueFromRemainderPow10_64(qr.remDw0, pow10);
    Quot128Residue r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1, .residue = residue};
    return r;
}

Quot256Residue divPow10_q256res_256_barrett(
        int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int pow10) {
    verify("", (pow10 >= 1) && (pow10 <= BARRETT_POW10_MAX));
    Quot256Rem64 qr = divPow10_q256r64_256_barrett(xDw0, xDw1, xDw2, xDw3, pow10);
    Residue residue = residueFromRemainderPow10_64(qr.remDw0, pow10);
    Quot256Residue r = {.quotDw0 = qr.quotDw0, .quotDw1 = qr.quotDw1,
                        .quotDw2 = qr.quotDw2, .quotDw3 = qr.quotDw3, .residue = residue};
    return r;
}

// Computes `x / 10^pow10` (256-bit dividend) and returns the exact remainder.
//
// Strategy: `10 = 2 * 5`, so dividing by `10^k` = dividing by `2^k` then by `5^k`.
// The `2^k` part is a shift; the `5^k` part uses Barrett reduction.
Quot256Rem64 divPow10_q256r64_256_barrett(
        int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int pow10) {
    verify("", (pow10 >= 1) && (pow10 <= BARRETT_POW10_MAX));
    int64_t loBits = xDw0 & ((INT64_C(1) << pow10) - 1);
    U256 xShifted = shr_256_256(xDw0, xDw1, xDw2, xDw3, pow10);
    Quot256Rem64 qr = barrett_256_pow5_q256r64(xShifted, pow10);
    int64_t remainder5 = qr.remDw0;
    int64_t remainder10 = shl(remainder5, pow10) | loBits;
    return quot256Rem64_make(qr.quotDw0, qr.quotDw1, qr.quotDw2, qr.quotDw3, remainder10);
}

// Computes `x / 5^pow5` using Barrett reduction. Specialized by `pow5` and
// dividend bit length.
static Quot256Rem64 barrett_256_pow5_q256r64(U256 x, int pow5) {
    verify("", (pow5 >= 1) && (pow5 <= BARRETT_POW10_MAX));
    int64_t denom = pow5_64(pow5);
    int64_t mu = D128_BARRETT_POW5_MU[pow5];
    int xBitLen = bitLen_int_256(x.dw0, x.dw1, x.dw2, x.dw3);

    if (xBitLen <= 64) {
        return barrett_64_64_mu_q256r64(x.dw0, denom, mu);
    }
    if (pow5 <= 4) {
        // Small powers of 5: 54-bit chunks fit (5^4 = 625 leaves headroom).
        if (xBitLen <= 118) { return barrett_118_54_mu_q256r64(x, denom, mu); }
        if (xBitLen <= 172) { return barrett_172_54_mu_q256r64(x, denom, mu); }
        if (xBitLen <= 226) { return barrett_226_54_mu_q256r64(x, denom, mu); }
        return barrett_256_54_mu_q256r64(x, denom, mu);
    }
    // Larger pow5 (>= 5): shrink to 32-bit chunks.
    if (xBitLen <= 128) {
        U128 lo = {.dw0 = x.dw0, .dw1 = x.dw1};
        return barrett_128_32_mu_q256r64(lo, denom, mu);
    }
    if (xBitLen <= 192) { return barrett_192_32_mu_q256r64(x, denom, mu); }
    return barrett_256_32_mu_q256r64(x, denom, mu);
}

static Quot256Rem64 barrett_64_64_mu_q256r64(int64_t dw0, int64_t denom, int64_t mu) {
    Quot64Rem64 qr0 = divRem_q64r64_64x64x64_mu_barrettStep(dw0, denom, mu);
    return quot256Rem64_make(qr0.quotDw0, 0, 0, 0, qr0.remDw0);
}

// MARK: - 256-bit Barrett chunk kernels (D20)

static Quot256Rem64 barrett_128_32_mu_q256r64(U128 x, int64_t denom, int64_t mu) {
    Quot128Rem64 qr = barrett_128_32_mu_q128r64(x.dw0, x.dw1, denom, mu);
    return quot256Rem64_make(qr.quotDw0, qr.quotDw1, 0, 0, qr.remDw0);
}

static Quot256Rem64 barrett_192_32_mu_q256r64(U256 x, int64_t denom, int64_t mu) {
    int64_t dwA = lo32_64(x.dw0);
    int64_t dwB = hi32_64(x.dw0);
    int64_t dwC = lo32_64(x.dw1);
    int64_t dwD = hi32_64(x.dw1);
    int64_t dwG = x.dw2;

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep(dwG, denom, mu);
    int64_t qG = qrG.quotDw0, rG = qrG.remDw0;
    Quot64Rem64 qrD = divRem_q64r64_64x64x64_mu_barrettStep(shl(rG, 32) | dwD, denom, mu);
    int64_t qD = qrD.quotDw0, rD = qrD.remDw0;
    Quot64Rem64 qrC = divRem_q64r64_64x64x64_mu_barrettStep(shl(rD, 32) | dwC, denom, mu);
    int64_t qC = qrC.quotDw0, rC = qrC.remDw0;
    Quot64Rem64 qrB = divRem_q64r64_64x64x64_mu_barrettStep(shl(rC, 32) | dwB, denom, mu);
    int64_t qB = qrB.quotDw0, rB = qrB.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep(shl(rB, 32) | dwA, denom, mu);
    int64_t qA = qrA.quotDw0, rA = qrA.remDw0;

    int64_t q2 = qG;
    int64_t q1 = shl(qD, 32) | qC;
    int64_t q0 = shl(qB, 32) | qA;
    return quot256Rem64_make(q0, q1, q2, 0, rA);
}

static Quot256Rem64 barrett_256_32_mu_q256r64(U256 x, int64_t denom, int64_t mu) {
    int64_t dwA = lo32_64(x.dw0);
    int64_t dwB = hi32_64(x.dw0);
    int64_t dwC = lo32_64(x.dw1);
    int64_t dwD = hi32_64(x.dw1);
    int64_t dwE = lo32_64(x.dw2);
    int64_t dwF = hi32_64(x.dw2);
    int64_t dwG = x.dw3;

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep(dwG, denom, mu);
    int64_t qG = qrG.quotDw0, rG = qrG.remDw0;
    Quot64Rem64 qrF = divRem_q64r64_64x64x64_mu_barrettStep(shl(rG, 32) | dwF, denom, mu);
    int64_t qF = qrF.quotDw0, rF = qrF.remDw0;
    Quot64Rem64 qrE = divRem_q64r64_64x64x64_mu_barrettStep(shl(rF, 32) | dwE, denom, mu);
    int64_t qE = qrE.quotDw0, rE = qrE.remDw0;
    Quot64Rem64 qrD = divRem_q64r64_64x64x64_mu_barrettStep(shl(rE, 32) | dwD, denom, mu);
    int64_t qD = qrD.quotDw0, rD = qrD.remDw0;
    Quot64Rem64 qrC = divRem_q64r64_64x64x64_mu_barrettStep(shl(rD, 32) | dwC, denom, mu);
    int64_t qC = qrC.quotDw0, rC = qrC.remDw0;
    Quot64Rem64 qrB = divRem_q64r64_64x64x64_mu_barrettStep(shl(rC, 32) | dwB, denom, mu);
    int64_t qB = qrB.quotDw0, rB = qrB.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep(shl(rB, 32) | dwA, denom, mu);
    int64_t qA = qrA.quotDw0, rA = qrA.remDw0;

    int64_t q3 = qG;
    int64_t q2 = shl(qF, 32) | qE;
    int64_t q1 = shl(qD, 32) | qC;
    int64_t q0 = shl(qB, 32) | qA;
    return quot256Rem64_make(q0, q1, q2, q3, rA);
}

// MARK: - 54-bit chunk kernels (small pow5)

static Quot256Rem64 barrett_118_54_mu_q256r64(U256 x, int64_t denom, int64_t mu) {
    int64_t dwA = x.dw0 & MASK54L;
    int64_t dwG = shl(x.dw1, 10) | ushr_64_64(x.dw0, 54);

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep(dwG, denom, mu);
    int64_t qG = qrG.quotDw0, rG = qrG.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep(shl(rG, 54) | dwA, denom, mu);
    int64_t qA = qrA.quotDw0, rA = qrA.remDw0;

    int64_t q1 = ushr_64_64(qG, 10);
    int64_t q0 = shl(qG, 54) | qA;
    return quot256Rem64_make(q0, q1, 0, 0, rA);
}

static Quot256Rem64 barrett_172_54_mu_q256r64(U256 x, int64_t denom, int64_t mu) {
    int64_t dwA = x.dw0 & MASK54L;
    int64_t dwB = (shl(x.dw1, 10) | ushr_64_64(x.dw0, 54)) & MASK54L;
    int64_t dwG = shl(x.dw2, 20) | ushr_64_64(x.dw1, 44);

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep(dwG, denom, mu);
    int64_t qG = qrG.quotDw0, rG = qrG.remDw0;
    Quot64Rem64 qrB = divRem_q64r64_64x64x64_mu_barrettStep(shl(rG, 54) | dwB, denom, mu);
    int64_t qB = qrB.quotDw0, rB = qrB.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep(shl(rB, 54) | dwA, denom, mu);
    int64_t qA = qrA.quotDw0, rA = qrA.remDw0;

    int64_t q2 = ushr_64_64(qG, 20);
    int64_t q1 = shl(qG, 44) | ushr_64_64(qB, 10);
    int64_t q0 = shl(qB, 54) | qA;
    return quot256Rem64_make(q0, q1, q2, 0, rA);
}

static Quot256Rem64 barrett_226_54_mu_q256r64(U256 x, int64_t denom, int64_t mu) {
    int64_t dwA = x.dw0 & MASK54L;
    int64_t dwB = (shl(x.dw1, 10) | ushr_64_64(x.dw0, 54)) & MASK54L;
    int64_t dwC = (shl(x.dw2, 20) | ushr_64_64(x.dw1, 44)) & MASK54L;
    int64_t dwG = shl(x.dw3, 30) | ushr_64_64(x.dw2, 34);

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep(dwG, denom, mu);
    int64_t qG = qrG.quotDw0, rG = qrG.remDw0;
    Quot64Rem64 qrC = divRem_q64r64_64x64x64_mu_barrettStep(shl(rG, 54) | dwC, denom, mu);
    int64_t qC = qrC.quotDw0, rC = qrC.remDw0;
    Quot64Rem64 qrB = divRem_q64r64_64x64x64_mu_barrettStep(shl(rC, 54) | dwB, denom, mu);
    int64_t qB = qrB.quotDw0, rB = qrB.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep(shl(rB, 54) | dwA, denom, mu);
    int64_t qA = qrA.quotDw0, rA = qrA.remDw0;

    int64_t q3 = ushr_64_64(qG, 30);
    int64_t q2 = shl(qG, 34) | ushr_64_64(qC, 20);
    int64_t q1 = shl(qC, 44) | ushr_64_64(qB, 10);
    int64_t q0 = shl(qB, 54) | qA;
    return quot256Rem64_make(q0, q1, q2, q3, rA);
}

static Quot256Rem64 barrett_256_54_mu_q256r64(U256 x, int64_t denom, int64_t mu) {
    int64_t dwA = x.dw0 & MASK54L;
    int64_t dwB = (shl(x.dw1, 10) | ushr_64_64(x.dw0, 54)) & MASK54L;
    int64_t dwC = (shl(x.dw2, 20) | ushr_64_64(x.dw1, 44)) & MASK54L;
    int64_t dwD = (shl(x.dw3, 30) | ushr_64_64(x.dw2, 34)) & MASK54L;
    int64_t dwG = ushr_64_64(x.dw3, 24);

    Quot64Rem64 qrG = divRem_q64r64_64x64x64_mu_barrettStep(dwG, denom, mu);
    int64_t qG = qrG.quotDw0, rG = qrG.remDw0;
    Quot64Rem64 qrD = divRem_q64r64_64x64x64_mu_barrettStep(shl(rG, 54) | dwD, denom, mu);
    int64_t qD = qrD.quotDw0, rD = qrD.remDw0;
    Quot64Rem64 qrC = divRem_q64r64_64x64x64_mu_barrettStep(shl(rD, 54) | dwC, denom, mu);
    int64_t qC = qrC.quotDw0, rC = qrC.remDw0;
    Quot64Rem64 qrB = divRem_q64r64_64x64x64_mu_barrettStep(shl(rC, 54) | dwB, denom, mu);
    int64_t qB = qrB.quotDw0, rB = qrB.remDw0;
    Quot64Rem64 qrA = divRem_q64r64_64x64x64_mu_barrettStep(shl(rB, 54) | dwA, denom, mu);
    int64_t qA = qrA.quotDw0, rA = qrA.remDw0;

    int64_t q3 = shl(qG, 24) | ushr_64_64(qD, 30);
    int64_t q2 = shl(qD, 34) | ushr_64_64(qC, 20);
    int64_t q1 = shl(qC, 44) | ushr_64_64(qB, 10);
    int64_t q0 = shl(qB, 54) | qA;
    return quot256Rem64_make(q0, q1, q2, q3, rA);
}

// MARK: - Residue-classifying entries (D42)
