// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "CalcBitLenDigitLen.h"

#include "PrimitiveTables.h" // pow10 accessors, cmp_int_128x128_pow10
#include "Tier0.h"           // clz_int_64
#include "U256.h"            // cmp_int_256x256
#include "Verify.h"          // verify (digitLen_int_32)

static inline int calcDigitLen64(int bitLen, uint64_t x);

// Leading-zero count of a 128-bit value from its dwords; clz128(0,0) == 128.
static inline int clz128(int64_t lo, int64_t hi) {
    if (hi != 0) {
        return clz_int_64(hi);
    }
    if (lo != 0) {
        return 64 + clz_int_64(lo);
    }
    return 128;
}

// Bit length of a non-negative Int; calcBitLenInt(0) == 0.
static inline int calcBitLenInt(int x) {
    // The 32-bit clz takes its backend-specific form (builtin / MSVC intrinsic); zero
    // is guarded first.
    verify("", x >= 0);
    if (x == 0) {
        return 0;
    }
#if defined(_MSC_VER)
    unsigned long idx;
    _BitScanReverse(&idx, (unsigned long)(unsigned int)x);
    return (int)idx + 1;
#else
    return 32 - __builtin_clz((unsigned int)x);
#endif
}

int digitLen_int_32(int x) {
    verify("", x >= 0);
    return calcDigitLen64(calcBitLenInt(x), (uint64_t)(uint32_t)x);
}

// Digit length of a 64-bit value given its bit length: the (bitLen * 1233) >>
// 12 estimate plus one unsigned D128_POW10 compare.
static inline int calcDigitLen64(int bitLen, uint64_t x) {
    int loDigitCount = (bitLen * 1233) >> 12;
    int hiDigitCount = loDigitCount + 1;
    if (x < (uint64_t)pow10_128_dw0(loDigitCount)) {
        return loDigitCount;
    }
    return hiDigitCount;
}

int bitLen_int_128(int64_t xDw0, int64_t xDw1) {
    return 128 - clz128(xDw0, xDw1);
}

int digitLen_int_128(int64_t xDw0, int64_t xDw1) {
    return digitLen_int_128_withBitLen(xDw0, xDw1, bitLen_int_128(xDw0, xDw1));
}

int digitLen_int_128_withBitLen(int64_t xDw0, int64_t xDw1, int bitLen) {
    int loDigitCount = (bitLen * 1233) >> 12;
    int hiDigitCount = loDigitCount + 1;
    if (cmp_int_128x128_pow10(xDw0, xDw1, loDigitCount) < 0) {
        return loDigitCount;
    }
    return hiDigitCount;
}

int bitLen_int_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3) {
    if ((xDw2 | xDw3) != 0) {
        return 256 - clz128(xDw2, xDw3);
    }
    return 128 - clz128(xDw0, xDw1);
}

int digitLen_int_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3) {
    if ((xDw2 | xDw3) != 0) {
        return digitLen_int_256_withBitLen(xDw0, xDw1, xDw2, xDw3,
                                           bitLen_int_256(xDw0, xDw1, xDw2, xDw3));
    }
    return digitLen_int_128_withBitLen(xDw0, xDw1, bitLen_int_128(xDw0, xDw1));
}

int digitLen_int_256_withBitLen(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int bitLen) {
    if (bitLen <= 128) {
        return digitLen_int_128_withBitLen(xDw0, xDw1, bitLen);
    }

    // bitLen > 128: needs the U256 region lookup. 10^39 (quad index 0) has bitLen 130.
    int loDigitCount = (bitLen * 1233) >> 12;
    if (loDigitCount < 39) {
        loDigitCount = 39;
    }
    int b = loDigitCount - 39; // 0-based quad index
    // Unsigned 256-bit compare x < 10^loDigitCount (Region B quad b).
    int less = cmp_int_256x256(xDw0, xDw1, xDw2, xDw3, pow10_256_dw0(b), pow10_256_dw1(b),
                               pow10_256_dw2(b), pow10_256_dw3(b)) < 0;
    return (less) ? loDigitCount : loDigitCount + 1;
}
