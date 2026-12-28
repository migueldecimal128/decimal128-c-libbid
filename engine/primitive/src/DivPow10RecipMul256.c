// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "DivPow10RecipMul256.h"

#include <stdbool.h>

#include "DivPow10RecipMul256Tables.h"  // RMP10_256_M/S256
#include "Native128.h"                  // DECIMAL128_NATIVE_UINT128 + umulFull / addCarry64
#include "Residue.h"                    // Residue, RESIDUE_*
#include "U128.h"                       // u128_pack / u128_unpack, U128
#include "U256.h"                       // U256, cmp_int_256x256
#include "U256.h"
#include "Verify.h"                     // impossible

// 256-bit-dividend recipmul divPow10 kernel (PrimitiveLayer.md D47), pow10 1..77,
// returning the 128-bit quotient and a classified residue: divPow10_q128res_128_recipmul
// (D45) one tier up. Strip k-1 low bits (the 2^(k-1) factor of 10^k), multiply the U256
// dividend by the 5^k reciprocal M (<= 256 bits) into a 512-bit product, shift right by
// S = s256 + 256, classify the residue. M = ceil(2^S / 5^k); stripping one bit short of
// 2^k keeps the half-ulp bit as the product LSB. Backs the Core div_256_pow10_q128res
// dispatch for coefficients wider than 128 bits; the tables are in
// DivPow10RecipMul256Tables.
//
// In C: two backends (PrimitiveLayer.md Section 8.2). The native bodies carry the wide
// intermediates in unsigned __int128; the synth bodies (MSVC) form them from dwords via
// the Native128.h leaves and the U256 shift/compare primitives.

#define MASK64 0xFFFFFFFFFFFFFFFFULL


// Full 256x256 -> 512 product, M supplied as its two 128-bit limbs. A comba
// whose column accumulator never loses the carry of up to four 64x64 products:
// columns 0..3 of a 4-limb M = A*Mlo, columns 4..7 = A*Mhi, summed in place.
static inline void mul512_256x256(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t m0,
                                  uint64_t m1, uint64_t m2, uint64_t m3, uint64_t r[8]) {
    // C returns the product as eight 64-bit limbs (r[0] least significant).
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 accLo = 0;
    uint64_t accHi = 0;

#define MAC(a, b)                                                   \
    do {                                                            \
        unsigned __int128 prod = (unsigned __int128)(a) * (uint64_t)(b); \
        unsigned __int128 s = accLo + prod;                         \
        if (s < accLo) {                                            \
            accHi++;                                                \
        }                                                           \
        accLo = s;                                                  \
    } while (0)
#define EMIT(idx)                                                  \
    do {                                                           \
        r[idx] = (uint64_t)accLo;                                  \
        accLo = (accLo >> 64) | ((unsigned __int128)accHi << 64);  \
        accHi = 0;                                                 \
    } while (0)

    MAC(a0, m0);                                       EMIT(0);
    MAC(a1, m0); MAC(a0, m1);                           EMIT(1);
    MAC(a2, m0); MAC(a1, m1); MAC(a0, m2);              EMIT(2);
    MAC(a3, m0); MAC(a2, m1); MAC(a1, m2); MAC(a0, m3); EMIT(3);
    MAC(a3, m1); MAC(a2, m2); MAC(a1, m3);              EMIT(4);
    MAC(a3, m2); MAC(a2, m3);                           EMIT(5);
    MAC(a3, m3);                                        EMIT(6);
    r[7] = (uint64_t)accLo;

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

    MAC(a0, m0);                                       EMIT(0);
    MAC(a1, m0); MAC(a0, m1);                           EMIT(1);
    MAC(a2, m0); MAC(a1, m1); MAC(a0, m2);              EMIT(2);
    MAC(a3, m0); MAC(a2, m1); MAC(a1, m2); MAC(a0, m3); EMIT(3);
    MAC(a3, m1); MAC(a2, m2); MAC(a1, m3);              EMIT(4);
    MAC(a3, m2); MAC(a2, m3);                           EMIT(5);
    MAC(a3, m3);                                        EMIT(6);
    r[7] = accLo0;

#undef MAC
#undef EMIT
#endif
}

// Storage: the two 128-bit limbs of M live at [k<<1] (low) / [(k<<1)|1] (high)
// on native builds, or as four dwords at [(k<<2)+0..3] on synth builds.

// Dword accessors over the single interleaved RMP10_256_M table (D50); dw0..dw3
// are the four 64-bit dwords of M in ascending significance. Mirrors
// pow10_256_dw*.
#if DECIMAL128_NATIVE_UINT128
static inline int64_t rmp10_256_dw0(int k) { return (int64_t)RMP10_256_M[k << 1]; }
static inline int64_t rmp10_256_dw1(int k) { return (int64_t)(RMP10_256_M[k << 1] >> 64); }
static inline int64_t rmp10_256_dw2(int k) { return (int64_t)RMP10_256_M[(k << 1) | 1]; }
static inline int64_t rmp10_256_dw3(int k) { return (int64_t)(RMP10_256_M[(k << 1) | 1] >> 64); }
#else
static inline int64_t rmp10_256_dw0(int k) { return RMP10_256_M[k << 2]; }
static inline int64_t rmp10_256_dw1(int k) { return RMP10_256_M[(k << 2) | 1]; }
static inline int64_t rmp10_256_dw2(int k) { return RMP10_256_M[(k << 2) | 2]; }
static inline int64_t rmp10_256_dw3(int k) { return RMP10_256_M[(k << 2) | 3]; }
#endif

#if !DECIMAL128_NATIVE_UINT128
// True iff any of the low `n` bits (0 <= n < 256) of x are set.
static inline bool lowBitsNonZero_256(U256 x, int n) {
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
#endif

Quot128Residue divPow10_q128res_256_recipmul(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                             int pow10) {
    if (pow10 > 0 && pow10 <= 77) {
        int k = pow10;
#if DECIMAL128_NATIVE_UINT128
        // M's four dwords via the interleaved table; compose the 128-bit limbs.
        unsigned __int128 mLo = u128_pack(rmp10_256_dw0(k), rmp10_256_dw1(k));
        unsigned __int128 mHi = u128_pack(rmp10_256_dw2(k), rmp10_256_dw3(k));
        int s256 = RMP10_256_S256[k];  // = S - 256, in 0..127

        unsigned __int128 xLo = u128_pack(xDw0, xDw1);
        unsigned __int128 xHi = u128_pack(xDw2, xDw3);

        // Strip k-1 low bits (the 2^(k-1) factor of 10^k); track as sticky.
        // k-1 in 0..76 (< 128), so this is a single cross-limb funnel shift.
        int sh = k - 1;
        unsigned __int128 aLo, aHi;
        bool stickyAlfa;
        if (sh == 0) {
            aLo = xLo;
            aHi = xHi;
            stickyAlfa = false;
        } else {
            aLo = (xLo >> sh) | (xHi << (128 - sh));
            aHi = xHi >> sh;
            stickyAlfa = (xLo & (((unsigned __int128)1 << sh) - 1)) != 0;
        }

        // P = A * M  (512-bit), A = aHi:aLo, M = mHi:mLo.
        uint64_t r[8];
        mul512_256x256((uint64_t)aLo, (uint64_t)(aLo >> 64), (uint64_t)aHi, (uint64_t)(aHi >> 64),
                       (uint64_t)mLo, (uint64_t)(mLo >> 64), (uint64_t)mHi, (uint64_t)(mHi >> 64), r);
        unsigned __int128 pLoLo = (unsigned __int128)r[0] | ((unsigned __int128)r[1] << 64);
        unsigned __int128 pLoHi = (unsigned __int128)r[2] | ((unsigned __int128)r[3] << 64);
        unsigned __int128 pHiLo = (unsigned __int128)r[4] | ((unsigned __int128)r[5] << 64);
        unsigned __int128 pHiHi = (unsigned __int128)r[6] | ((unsigned __int128)r[7] << 64);

        // quotPlusRound = P >> S = pHi >> s256  (= 2q + roundBit, < 2^129).
        unsigned __int128 qprLo, qprHi;
        if (s256 == 0) {
            qprLo = pHiLo;
            qprHi = pHiHi;
        } else {
            qprLo = (pHiLo >> s256) | (pHiHi << (128 - s256));
            qprHi = pHiHi >> s256;
        }
        // q = quotPlusRound >> 1; q fits 128 bits (the q128res contract).
        unsigned __int128 q = (qprLo >> 1) | (qprHi << 127);
        bool roundBit = (qprLo & 1) != 0;

        // stickyBeta = (P mod 2^S) >= M, without a 512-bit compare:
        //   low s256 bits of pHi nonzero  ->  fraction >= 2^256 > M
        //   else compare the low 256 bits (pLo) against M (= mHi:mLo).
        bool highFrac = (s256 != 0) && ((pHiLo & (((unsigned __int128)1 << s256) - 1)) != 0);
        bool pLoGeM = (pLoHi > mHi) || (pLoHi == mHi && pLoLo >= mLo);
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

        U128 qu = u128_unpack(q);
        Quot128Residue result = {.quotDw0 = qu.dw0, .quotDw1 = qu.dw1, .residue = residue};
        return result;
#else
        int64_t mLo0 = rmp10_256_dw0(k), mLo1 = rmp10_256_dw1(k);
        int64_t mHi0 = rmp10_256_dw2(k), mHi1 = rmp10_256_dw3(k);
        int s256 = RMP10_256_S256[k];  // = S - 256, in 0..127

        // Strip k-1 low bits; track as sticky. k-1 in 0..76 (< 128): x >> sh.
        int sh = k - 1;
        U256 a = shr_256_256(xDw0, xDw1, xDw2, xDw3, sh);
        U256 x = {.dw0 = xDw0, .dw1 = xDw1, .dw2 = xDw2, .dw3 = xDw3};
        bool stickyAlfa = lowBitsNonZero_256(x, sh);

        // P = A * M  (512-bit), A = a (4 dwords), M = (mLo, mHi) limbs.
        uint64_t r[8];
        mul512_256x256((uint64_t)a.dw0, (uint64_t)a.dw1, (uint64_t)a.dw2, (uint64_t)a.dw3,
                       (uint64_t)mLo0, (uint64_t)mLo1, (uint64_t)mHi0, (uint64_t)mHi1, r);

        // quotPlusRound = P >> S = pHi(r[4..7]) >> s256.
        U256 qpr = shr_256_256((int64_t)r[4], (int64_t)r[5], (int64_t)r[6], (int64_t)r[7], s256);
        // q = quotPlusRound >> 1, low 128 bits (the q128res contract).
        U256 qShift = shr_256_256(qpr.dw0, qpr.dw1, qpr.dw2, qpr.dw3, 1);
        bool roundBit = ((uint64_t)qpr.dw0 & 1) != 0;

        // stickyBeta = (P mod 2^S) >= M: low s256 bits of pHi-low (r[4],r[5])
        // nonzero, else compare the low 256 bits (pLo = r[0..3]) against M.
        U256 pHi = {.dw0 = (int64_t)r[4], .dw1 = (int64_t)r[5], .dw2 = (int64_t)r[6], .dw3 = (int64_t)r[7]};
        bool highFrac = lowBitsNonZero_256(pHi, s256);
        bool pLoGeM = cmp_int_256x256((int64_t)r[0], (int64_t)r[1], (int64_t)r[2], (int64_t)r[3],
                                      mLo0, mLo1, mHi0, mHi1) >= 0;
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
#endif
    }
    impossible("divPow10_q128res_256_recipmul: pow10 out of range");
}
