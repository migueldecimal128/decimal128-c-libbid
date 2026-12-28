// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "DivPow10RecipMul192.h"

#include <stdbool.h>

#include "DivPow10RecipMul192Tables.h"  // RMP10_192_M/S192 (flat int64)
#include "Native128.h"                  // DECIMAL128_NATIVE_UINT128 + umulFull / addCarry64
#include "Residue.h"                    // Residue, RESIDUE_*
#include "U256.h"                       // U256, cmp_int_256x256
#include "U256.h"
#include "Verify.h"                     // impossible

// 192-bit-dividend (3x3) recipmul divPow10 kernel (DivPow10RecipMul192WorkOrder.md),
// pow10 1..77: divPow10_q128res_256_recipmul (D47) one tier down. When the stripped
// dividend A = x >> (pow10-1) fits 3 limbs (A < 2^191), the reciprocal M also fits 3
// limbs (m3 == 0, by the N=191 gate), so the recip multiply is a 192x192->384 comba --
// 9 64x64 macs instead of the 4x4's 16. Everything else (strip, shift, residue
// classification) is the 256 kernel's tail. Backs the Core div_256_pow10_q128res
// dispatch when bitLen(x) <= 190 + pow10; the tables are in DivPow10RecipMul192Tables.
//
// In C: the tail is expressed over the shared U256 shift and compare primitives, so it
// is correct on both the native (__int128) and synth (MSVC) backends.

// Full 192x192 -> 384 product, M supplied as its three dwords m0/m1/m2.
// A comba over the 256 kernel's accumulator and mac/emit helpers, 9 macs across
// 6 columns:
//   r0: a0*m0
//   r1: a1*m0 + a0*m1
//   r2: a2*m0 + a1*m1 + a0*m2
//   r3: a2*m1 + a1*m2
//   r4: a2*m2
//   r5: final carry
static inline void mul384_192x192(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t m0, uint64_t m1,
                                  uint64_t m2, uint64_t r[6]) {
    // C returns the product as six 64-bit limbs (r[0] least significant); the two
    // backends match mul512_256x256.
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 accLo = 0;
    uint64_t accHi = 0;

#define MAC(a, b)                                                       \
    do {                                                                \
        unsigned __int128 prod = (unsigned __int128)(a) * (uint64_t)(b); \
        unsigned __int128 s = accLo + prod;                             \
        if (s < accLo) {                                                \
            accHi++;                                                    \
        }                                                               \
        accLo = s;                                                      \
    } while (0)
#define EMIT(idx)                                                  \
    do {                                                           \
        r[idx] = (uint64_t)accLo;                                  \
        accLo = (accLo >> 64) | ((unsigned __int128)accHi << 64);  \
        accHi = 0;                                                 \
    } while (0)

    MAC(a0, m0);                          EMIT(0);
    MAC(a1, m0); MAC(a0, m1);             EMIT(1);
    MAC(a2, m0); MAC(a1, m1); MAC(a0, m2); EMIT(2);
    MAC(a2, m1); MAC(a1, m2);             EMIT(3);
    MAC(a2, m2);                          EMIT(4);
    r[5] = (uint64_t)accLo;

#undef MAC
#undef EMIT
#else
    // (accHi : accLo1 : accLo0) is a 192-bit column accumulator.
    uint64_t accLo0 = 0, accLo1 = 0, accHi = 0;

#define MAC(a, b)                                          \
    do {                                                   \
        uint64_t ph;                                       \
        uint64_t pl = umulFull_64_64x64((a), (b), &ph);    \
        uint64_t c1 = addCarry64(0, accLo0, pl, &accLo0);  \
        uint64_t c2 = addCarry64(c1, accLo1, ph, &accLo1); \
        accHi += c2;                                       \
    } while (0)
#define EMIT(idx)        \
    do {                 \
        r[idx] = accLo0; \
        accLo0 = accLo1; \
        accLo1 = accHi;  \
        accHi = 0;       \
    } while (0)

    MAC(a0, m0);                          EMIT(0);
    MAC(a1, m0); MAC(a0, m1);             EMIT(1);
    MAC(a2, m0); MAC(a1, m1); MAC(a0, m2); EMIT(2);
    MAC(a2, m1); MAC(a1, m2);             EMIT(3);
    MAC(a2, m2);                          EMIT(4);
    r[5] = accLo0;

#undef MAC
#undef EMIT
#endif
}

// Dword accessors over the flat RMP10_192_M table: the three dwords of M live at
// [k*3 + 0/1/2] in ascending significance (m3 is implicitly 0 by the N=191 gate).
static inline int64_t rmp10_192_dw0(int k) { return RMP10_192_M[k * 3]; }
static inline int64_t rmp10_192_dw1(int k) { return RMP10_192_M[k * 3 + 1]; }
static inline int64_t rmp10_192_dw2(int k) { return RMP10_192_M[k * 3 + 2]; }

// True iff any of the low `n` bits (0 <= n < 256) of x are set.
static inline bool lowBitsNonZero_192(U256 x, int n) {
    if (n <= 0) {
        return false;
    }
    uint64_t w[4] = {(uint64_t)x.dw0, (uint64_t)x.dw1, (uint64_t)x.dw2, (uint64_t)x.dw3};
    int full = n >> 6;  // whole dwords fully below the boundary
    int rem = n & 63;
    int i = 0;
    while (i < full && i < 4) {
        if (w[i] != 0) {
            return true;
        }
        i += 1;
    }
    if (rem != 0 && full < 4) {
        if ((w[full] & ((((uint64_t)1) << rem) - 1)) != 0) {
            return true;
        }
    }
    return false;
}

Quot128Residue divPow10_q128res_192_recipmul(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                             int pow10) {
    if (pow10 > 0 && pow10 <= 77) {
        int k = pow10;
        int64_t m0 = rmp10_192_dw0(k);
        int64_t m1 = rmp10_192_dw1(k);
        int64_t m2 = rmp10_192_dw2(k);
        int s192 = RMP10_192_S192[k];  // = S192 - 192, in 1..173

        // Strip k-1 low bits (the 2^(k-1) factor of 10^k); track as sticky.
        // k-1 in 0..76 (< 128); shr_256_256 handles n == 0.
        int sh = k - 1;
        U256 a = shr_256_256(xDw0, xDw1, xDw2, xDw3, sh);
        U256 x = {.dw0 = xDw0, .dw1 = xDw1, .dw2 = xDw2, .dw3 = xDw3};
        bool stickyAlfa = lowBitsNonZero_192(x, sh);

        // P = A * M  (384-bit), A = a2:a1:a0 (a.dw3 == 0), M = m2:m1:m0.
        uint64_t r[6];
        mul384_192x192((uint64_t)a.dw0, (uint64_t)a.dw1, (uint64_t)a.dw2, (uint64_t)m0, (uint64_t)m1,
                       (uint64_t)m2, r);
        // pHi = r[3..5], pLo = r[0..2], each with a zero top limb (P < 2^383).

        // quotPlusRound = P >> S192 = pHi >> s192  (= 2q + roundBit).
        U256 qpr = shr_256_256((int64_t)r[3], (int64_t)r[4], (int64_t)r[5], 0, s192);
        // q = quotPlusRound >> 1, low 128 bits (the q128res contract).
        U256 qShift = shr1_256_256(qpr.dw0, qpr.dw1, qpr.dw2, qpr.dw3);
        bool roundBit = ((uint64_t)qpr.dw0 & 1) != 0;

        // stickyBeta = (P mod 2^S192) >= M: low s192 bits of pHi nonzero
        // (fraction >= 2^192 > M), else compare the low 192 bits (pLo) against M.
        U256 pHi = {.dw0 = (int64_t)r[3], .dw1 = (int64_t)r[4], .dw2 = (int64_t)r[5], .dw3 = 0};
        bool highFrac = lowBitsNonZero_192(pHi, s192);
        bool pLoGeM = cmp_int_256x256((int64_t)r[0], (int64_t)r[1], (int64_t)r[2], 0, m0, m1, m2, 0) >= 0;
        bool sticky = stickyAlfa || highFrac || pLoGeM;

        Residue residue;
        if (roundBit && sticky) {
            residue = RESIDUE_GT_HALF;
        } else if (roundBit) {
            residue = RESIDUE_HALF;
        } else if (sticky) {
            residue = RESIDUE_LT_HALF;
        } else {
            residue = RESIDUE_EXACT;
        }

        Quot128Residue result = {.quotDw0 = qShift.dw0, .quotDw1 = qShift.dw1, .residue = residue};
        return result;
    }
    impossible("divPow10_q128res_192_recipmul: pow10 out of range");
}
