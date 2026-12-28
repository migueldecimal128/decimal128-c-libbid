// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "DivPow10RecipMul128.h"

#include <stdbool.h>

#include "Native128.h"  // DECIMAL128_NATIVE_UINT128
#include "Residue.h"    // Residue, RESIDUE_*
#include "U128.h"       // u128_pack / u128_unpack, U128
#include "U128Arith.h"  // shr_128_128, cmp_int_128x128
#include "U256.h"       // U256
#include "U256Mul.h"    // mul_256_128x128
#include "Verify.h"     // impossible

// M = ceil(2^S / 5^k) with S = S128 + 128: the reciprocal of 5^k scaled so
// that multiplying the 2^(k-1)-stripped dividend by M and shifting right by S
// yields 2*(x / 10^k). Stripping one bit short of 2^k deliberately keeps the
// half-ulp bit as the LSB. Both tables are 1-based (index 0 unused). Native
// unsigned __int128 storage (the C native-128 direction, PrimitiveLayer.md
// D44), composed from 64-bit halves via U128C since C has no 128-bit literal.
#if DECIMAL128_NATIVE_UINT128
#define U128C(hi, lo) (((unsigned __int128)(uint64_t)(hi) << 64) | (uint64_t)(lo))

static const unsigned __int128 RMP10_128_M[39] = {
    U128C(0x0000000000000000ULL, 0x0000000000000000ULL),  // index 0 unused
    U128C(0xCCCCCCCCCCCCCCCCULL, 0xCCCCCCCCCCCCCCCDULL),  // 1/5^1
    U128C(0x28F5C28F5C28F5C2ULL, 0x8F5C28F5C28F5C29ULL),  // 1/5^2
    U128C(0x4189374BC6A7EF9DULL, 0xB22D0E5604189375ULL),  // 1/5^3
    U128C(0x346DC5D63886594AULL, 0xF4F0D844D013A92BULL),  // 1/5^4
    U128C(0x14F8B588E368F084ULL, 0x61F9F01B866E43ABULL),  // 1/5^5
    U128C(0x0431BDE82D7B634DULL, 0xAD31FCD24E160D89ULL),  // 1/5^6
    U128C(0x01AD7F29ABCAF485ULL, 0x787A6520EC08D237ULL),  // 1/5^7
    U128C(0x015798EE2308C39DULL, 0xF9FB841A566D74F9ULL),  // 1/5^8
    U128C(0x0112E0BE826D694BULL, 0x2E62D01511F12A61ULL),  // 1/5^9
    U128C(0x006DF37F675EF6EAULL, 0xDF5AB9A2072D4427ULL),  // 1/5^10
    U128C(0x0015FD7FE1796495ULL, 0x5FDEF1ED34A2A73BULL),  // 1/5^11
    U128C(0x00119799812DEA11ULL, 0x197F27F0F6E885C9ULL),  // 1/5^12
    U128C(0x000E12E13424BB40ULL, 0xE132865A5F206B07ULL),  // 1/5^13
    U128C(0x0005A126E1A84AE6ULL, 0xC07A9C24260CF79DULL),  // 1/5^14
    U128C(0x000480EBE7B9D585ULL, 0x66C87CE9B80A5FB1ULL),  // 1/5^15
    U128C(0x0000734ACA5F6226ULL, 0xF0ADA6175F343CC5ULL),  // 1/5^16
    U128C(0x0000B877AA3236A4ULL, 0xB44909BEFEB9FAD5ULL),  // 1/5^17
    U128C(0x000024E4BBA3A487ULL, 0x5741CEBFCC8B9891ULL),  // 1/5^18
    U128C(0x0000760F253EDB4AULL, 0xB0D29598F4F1E837ULL),  // 1/5^19
    U128C(0x000002F394219248ULL, 0x446BAA23D2EC729BULL),  // 1/5^20
    U128C(0x00000971DA05074DULL, 0xA7BEED3F6FC16EBDULL),  // 1/5^21
    U128C(0x0000078E480405D7ULL, 0xB9658A9926345897ULL),  // 1/5^22
    U128C(0x00000305B6680256ULL, 0x4A289DD6DC14F03DULL),  // 1/5^23
    U128C(0x000001357C299A88ULL, 0xEA76A58924D52CE5ULL),  // 1/5^24
    U128C(0x0000003DE5A1EBB4ULL, 0xFBB1544EA0F76F61ULL),  // 1/5^25
    U128C(0x000000318481895DULL, 0x962776A54D92BF81ULL),  // 1/5^26
    U128C(0x00000009E74D1B79ULL, 0x1E07E48775EA264DULL),  // 1/5^27
    U128C(0x00000007EC3DAF94ULL, 0x1806506C5E54EB71ULL),  // 1/5^28
    U128C(0x000000065697BFA9ULL, 0xACD1D9F04B7722C1ULL),  // 1/5^29
    U128C(0x0000000A2425FF75ULL, 0xE14FC31A1258379BULL),  // 1/5^30
    U128C(0x000000040E759962ULL, 0x5A1FE7A407567CA5ULL),  // 1/5^31
    U128C(0x0000000067D88F56ULL, 0xA29CCA5D33EF0C77ULL),  // 1/5^32
    U128C(0x00000000A6274BBDULL, 0xD0FADD61ECB1AD8BULL),  // 1/5^33
    U128C(0x00000000213B0F25ULL, 0xF69892AD2F56BC4FULL),  // 1/5^34
    U128C(0x000000001A95A5B7ULL, 0xF87A0EF0F2ABC9D9ULL),  // 1/5^35
    U128C(0x000000002A890926ULL, 0x5A5CE4B4B77942F5ULL),  // 1/5^36
    U128C(0x0000000011039D42ULL, 0x8A8B8EAEAFCA1AC9ULL),  // 1/5^37
    U128C(0x0000000003671F73ULL, 0xB54F1C89565B9EF5ULL),  // 1/5^38
};

#else

static const int64_t RMP10_128_M[78] = {  // interleaved: [k<<1]=lo, [(k<<1)|1]=hi (D50)
    (int64_t)0x0000000000000000ULL, (int64_t)0x0000000000000000ULL,  // index 0 unused
    (int64_t)0xCCCCCCCCCCCCCCCDULL, (int64_t)0xCCCCCCCCCCCCCCCCULL,  // 1/5^1
    (int64_t)0x8F5C28F5C28F5C29ULL, (int64_t)0x28F5C28F5C28F5C2ULL,  // 1/5^2
    (int64_t)0xB22D0E5604189375ULL, (int64_t)0x4189374BC6A7EF9DULL,  // 1/5^3
    (int64_t)0xF4F0D844D013A92BULL, (int64_t)0x346DC5D63886594AULL,  // 1/5^4
    (int64_t)0x61F9F01B866E43ABULL, (int64_t)0x14F8B588E368F084ULL,  // 1/5^5
    (int64_t)0xAD31FCD24E160D89ULL, (int64_t)0x0431BDE82D7B634DULL,  // 1/5^6
    (int64_t)0x787A6520EC08D237ULL, (int64_t)0x01AD7F29ABCAF485ULL,  // 1/5^7
    (int64_t)0xF9FB841A566D74F9ULL, (int64_t)0x015798EE2308C39DULL,  // 1/5^8
    (int64_t)0x2E62D01511F12A61ULL, (int64_t)0x0112E0BE826D694BULL,  // 1/5^9
    (int64_t)0xDF5AB9A2072D4427ULL, (int64_t)0x006DF37F675EF6EAULL,  // 1/5^10
    (int64_t)0x5FDEF1ED34A2A73BULL, (int64_t)0x0015FD7FE1796495ULL,  // 1/5^11
    (int64_t)0x197F27F0F6E885C9ULL, (int64_t)0x00119799812DEA11ULL,  // 1/5^12
    (int64_t)0xE132865A5F206B07ULL, (int64_t)0x000E12E13424BB40ULL,  // 1/5^13
    (int64_t)0xC07A9C24260CF79DULL, (int64_t)0x0005A126E1A84AE6ULL,  // 1/5^14
    (int64_t)0x66C87CE9B80A5FB1ULL, (int64_t)0x000480EBE7B9D585ULL,  // 1/5^15
    (int64_t)0xF0ADA6175F343CC5ULL, (int64_t)0x0000734ACA5F6226ULL,  // 1/5^16
    (int64_t)0xB44909BEFEB9FAD5ULL, (int64_t)0x0000B877AA3236A4ULL,  // 1/5^17
    (int64_t)0x5741CEBFCC8B9891ULL, (int64_t)0x000024E4BBA3A487ULL,  // 1/5^18
    (int64_t)0xB0D29598F4F1E837ULL, (int64_t)0x0000760F253EDB4AULL,  // 1/5^19
    (int64_t)0x446BAA23D2EC729BULL, (int64_t)0x000002F394219248ULL,  // 1/5^20
    (int64_t)0xA7BEED3F6FC16EBDULL, (int64_t)0x00000971DA05074DULL,  // 1/5^21
    (int64_t)0xB9658A9926345897ULL, (int64_t)0x0000078E480405D7ULL,  // 1/5^22
    (int64_t)0x4A289DD6DC14F03DULL, (int64_t)0x00000305B6680256ULL,  // 1/5^23
    (int64_t)0xEA76A58924D52CE5ULL, (int64_t)0x000001357C299A88ULL,  // 1/5^24
    (int64_t)0xFBB1544EA0F76F61ULL, (int64_t)0x0000003DE5A1EBB4ULL,  // 1/5^25
    (int64_t)0x962776A54D92BF81ULL, (int64_t)0x000000318481895DULL,  // 1/5^26
    (int64_t)0x1E07E48775EA264DULL, (int64_t)0x00000009E74D1B79ULL,  // 1/5^27
    (int64_t)0x1806506C5E54EB71ULL, (int64_t)0x00000007EC3DAF94ULL,  // 1/5^28
    (int64_t)0xACD1D9F04B7722C1ULL, (int64_t)0x000000065697BFA9ULL,  // 1/5^29
    (int64_t)0xE14FC31A1258379BULL, (int64_t)0x0000000A2425FF75ULL,  // 1/5^30
    (int64_t)0x5A1FE7A407567CA5ULL, (int64_t)0x000000040E759962ULL,  // 1/5^31
    (int64_t)0xA29CCA5D33EF0C77ULL, (int64_t)0x0000000067D88F56ULL,  // 1/5^32
    (int64_t)0xD0FADD61ECB1AD8BULL, (int64_t)0x00000000A6274BBDULL,  // 1/5^33
    (int64_t)0xF69892AD2F56BC4FULL, (int64_t)0x00000000213B0F25ULL,  // 1/5^34
    (int64_t)0xF87A0EF0F2ABC9D9ULL, (int64_t)0x000000001A95A5B7ULL,  // 1/5^35
    (int64_t)0x5A5CE4B4B77942F5ULL, (int64_t)0x000000002A890926ULL,  // 1/5^36
    (int64_t)0x8A8B8EAEAFCA1AC9ULL, (int64_t)0x0000000011039D42ULL,  // 1/5^37
    (int64_t)0xB54F1C89565B9EF5ULL, (int64_t)0x0000000003671F73ULL,  // 1/5^38
};

#endif

static const uint8_t RMP10_128_S128[39] = {
    0, 2, 2, 5, 7, 8, 8, 9, 11, 13, 14, 14, 16, 18, 19, 21, 20, 23, 23, 27,
    24, 28, 30, 31, 32, 32, 34, 34, 36, 38, 41, 42, 41, 44, 44, 46, 49, 50, 50};

// Storage: the native build holds one unsigned __int128 per k; the synth build
// holds it interleaved (lo at [k<<1], hi at [(k<<1)|1]).

// Dword accessors over the RMP10_128_M table; dw0/dw1 are the low/high 64 bits
// of the 5^k reciprocal M. Mirrors rmp10_256_dw*.
#if DECIMAL128_NATIVE_UINT128
static inline int64_t rmp10_128_dw0(int k) { return (int64_t)RMP10_128_M[k]; }
static inline int64_t rmp10_128_dw1(int k) { return (int64_t)(RMP10_128_M[k] >> 64); }
#else
static inline int64_t rmp10_128_dw0(int k) { return RMP10_128_M[k << 1]; }
static inline int64_t rmp10_128_dw1(int k) { return RMP10_128_M[(k << 1) | 1]; }
#endif

Quot128Residue divPow10_q128res_128_recipmul(int64_t xDw0, int64_t xDw1, int pow10) {
    if (pow10 > 0 && pow10 <= 38) {
        int k = pow10;
        int64_t mLo = rmp10_128_dw0(k);
        int64_t mHi = rmp10_128_dw1(k);
        int S128 = RMP10_128_S128[pow10];  // = S - 128

        // Strip k-1 low bits (the 2^(k-1) factor of 10^k); track as sticky.
        // k-1 is in 0..37 (< 64), so the stripped bits live in the low dword.
        U128 alfa = shr_128_128(xDw0, xDw1, k - 1);
        uint64_t alfaMask = (k > 1) ? ((((uint64_t)1) << (k - 1)) - 1) : 0;
        bool stickyAlfa = ((uint64_t)xDw0 & alfaMask) != 0;

        // 256-bit product of the stripped dividend by the 5^k reciprocal.
        U256 p = mul_256_128x128(alfa.dw0, alfa.dw1, mLo, mHi);

        // quotPlusRound = prod >> S; q = quotPlusRound >> 1; round bit is LSB.
        U128 quotPlusRound = shr_128_128(p.dw2, p.dw3, S128);
        U128 q = shr_128_128(quotPlusRound.dw0, quotPlusRound.dw1, 1);
        bool roundBit = ((uint64_t)quotPlusRound.dw0 & 1) != 0;

        // stickyBeta: (prod mod 2^S) >= M, without a 256-bit compare. S128 is in
        // 2..50 (< 64), so the low-S128 fraction lives in pHigh's low dword (p.dw2).
        uint64_t fracMask = (((uint64_t)1) << S128) - 1;
        bool highFracNonzero = ((uint64_t)p.dw2 & fracMask) != 0;
        bool stickyBeta = highFracNonzero || (cmp_int_128x128(p.dw0, p.dw1, mLo, mHi) >= 0);

        bool sticky = stickyAlfa || stickyBeta;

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

        Quot128Residue result = {.quotDw0 = q.dw0, .quotDw1 = q.dw1, .residue = residue};
        return result;
    }
    impossible("why am I here?");
}
