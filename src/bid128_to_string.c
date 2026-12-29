// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include <string.h>

#include "bid_kernel.h"

#include "Ascii4Digits.h" // ascii4Digits: four ASCII digits of n < 10^4, decimal128-c's
#include "Tier0.h"        // umulHi_64_64x64

// Eight ASCII digits are made in one word and written with one store.

#define M_U64_DIV_1E4_LANE UINT64_C(0x346DC5D63886594B)

// v < 10^8 -> its eight ASCII digits as one word, the first in the low byte: v / 10^4
// by multiply-high, then one D128_ASCII_4_DIGIT_TABLE entry for each half
// (decimal128-c's ascii8Digits).
PRIM_ALWAYS_INLINE uint64_t ascii8Digits(uint64_t v) {
    uint64_t hi = (uint64_t)umulHi_64_64x64((int64_t)v, (int64_t)M_U64_DIV_1E4_LANE) >> 11;
    return (uint64_t)ascii4Digits(hi) | ((uint64_t)ascii4Digits(v - hi * 10000) << 32);
}

// The words hold the first ASCII digit in the low byte, which a little-endian store
// puts first; on a big-endian machine the bytes are reversed before the store, as
// decimal128-c's storeAscii4Digits does.
PRIM_ALWAYS_INLINE void store8(char *p, uint64_t w) {
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    w = __builtin_bswap64(w);
#endif
    memcpy(p, &w, 8);
}

PRIM_ALWAYS_INLINE void store4(char *p, uint64_t w) {
    uint32_t w32 = (uint32_t)w;
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    w32 = __builtin_bswap32(w32);
#endif
    memcpy(p, &w32, 4);
}

void d128bid_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf);

// libbid's format: a sign, the coefficient's digits, E, the exponent's sign and the
// exponent. NaN payloads are not shown, a coefficient above 10^34 - 1 prints as 0, and
// no flag is raised. Nothing is written past the terminating zero.
void d128bid_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf) {
    (void)pfpsf;
    uint64_t xh = x.w[BID_HIGH_128W];
    uint64_t lo = x.w[BID_LOW_128W], hi = xh & BID_HI49;
    int expon = bid_qExp(x);
    *str++ = ((xh >> 63) != 0) ? '-' : '+';
    if (!bid_admit(x)) {
        if ((xh & 0x7800000000000000u) == 0x7800000000000000u) {
            const char *word = ((xh & 0x7e00000000000000u) == 0x7e00000000000000u) ? "SNaN"
                             : ((xh & 0x7c00000000000000u) == 0x7c00000000000000u) ? "NaN" : "Inf";
            strcpy(str, word);
            return;
        }
        if (bid_special(xh) != 0) {
            expon = (int)((xh >> 47) & 0x3fff) - 6176;
        }
        lo = 0;
        hi = 0;
    }

    int n = digitLen_u128(lo | (hi == 0), hi); // 1 for a zero; an odd digit does not change the count
    if (n <= 8) {
        // One word. The zeros on the left are shifted out. What follows the digits is at
        // least four bytes, so the first store stays inside the result.
        uint64_t w = ascii8Digits(lo) >> (8 * (8 - n));
        int m = (n < 4) ? 0 : n - 4;
        store4(str, w);
        store4(str + m, w >> (8 * m));
    } else {
        // Five words of eight digits, or the last two for sixteen digits or fewer. The
        // first that holds digits is written first, without its zeros, and the others
        // after it, where they cover its spare bytes.
        uint64_t word[5];
        uint64_t low = lo;
        if (n > 16) {
            uint64_t high, zero, rem1;
            divRemPow10_recip128(&high, &zero, &low, &rem1, lo, hi, 16); // high is below 10^18
            uint64_t q = high / 100000000;
            uint64_t q2 = q / 100000000;
            word[0] = ascii8Digits(q2);
            word[1] = ascii8Digits(q - q2 * 100000000);
            word[2] = ascii8Digits(high - q * 100000000);
        }
        uint64_t q = low / 100000000;
        word[3] = ascii8Digits(q);
        word[4] = ascii8Digits(low - q * 100000000);
        int i = (40 - n) >> 3;
        int skip = (40 - n) & 7;
        store8(str, word[i] >> (8 * skip));
        for (char *p = str + 8 - skip; i < 4; p += 8) {
            i++;
            store8(p, word[i]);
        }
    }
    str += n;

    // E, a sign, one to four digits and the zero byte: four to seven bytes, in one word.
    unsigned expAbs = (unsigned)((expon < 0) ? -expon : expon);
    int k = 1 + (expAbs >= 10) + (expAbs >= 100) + (expAbs >= 1000);
    uint64_t tail = (uint64_t)'E' | ((uint64_t)((expon < 0) ? '-' : '+') << 8)
                  | (((uint64_t)ascii4Digits(expAbs) >> (8 * (4 - k))) << 16);
    store4(str, tail);
    store4(str + k - 1, tail >> (8 * (k - 1)));
}
