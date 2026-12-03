// SPDX-License-Identifier: MIT
#include <string.h>

#include "bid_kernel.h"

// Eight characters are made in one word and written with one store.

// PAIRS[n] is the two characters of n, the tens in the low byte.
#define PAIR(n) (uint16_t)(('0' + (n) / 10) | (('0' + (n) % 10) << 8))
static const uint16_t PAIRS[100] = {
    PAIR(0), PAIR(1), PAIR(2), PAIR(3), PAIR(4), PAIR(5), PAIR(6), PAIR(7), PAIR(8), PAIR(9),
    PAIR(10), PAIR(11), PAIR(12), PAIR(13), PAIR(14), PAIR(15), PAIR(16), PAIR(17), PAIR(18), PAIR(19),
    PAIR(20), PAIR(21), PAIR(22), PAIR(23), PAIR(24), PAIR(25), PAIR(26), PAIR(27), PAIR(28), PAIR(29),
    PAIR(30), PAIR(31), PAIR(32), PAIR(33), PAIR(34), PAIR(35), PAIR(36), PAIR(37), PAIR(38), PAIR(39),
    PAIR(40), PAIR(41), PAIR(42), PAIR(43), PAIR(44), PAIR(45), PAIR(46), PAIR(47), PAIR(48), PAIR(49),
    PAIR(50), PAIR(51), PAIR(52), PAIR(53), PAIR(54), PAIR(55), PAIR(56), PAIR(57), PAIR(58), PAIR(59),
    PAIR(60), PAIR(61), PAIR(62), PAIR(63), PAIR(64), PAIR(65), PAIR(66), PAIR(67), PAIR(68), PAIR(69),
    PAIR(70), PAIR(71), PAIR(72), PAIR(73), PAIR(74), PAIR(75), PAIR(76), PAIR(77), PAIR(78), PAIR(79),
    PAIR(80), PAIR(81), PAIR(82), PAIR(83), PAIR(84), PAIR(85), PAIR(86), PAIR(87), PAIR(88), PAIR(89),
    PAIR(90), PAIR(91), PAIR(92), PAIR(93), PAIR(94), PAIR(95), PAIR(96), PAIR(97), PAIR(98), PAIR(99),
};

// The four characters of v, below 10^4, with zeros on the left. The first character is in
// the low byte.
PRIM_ALWAYS_INLINE uint64_t render4Digits(uint64_t v) {
    uint64_t ab = (v * 5243) >> 19; // v / 100, for v below 43699
    return PAIRS[ab] | ((uint64_t)PAIRS[v - ab * 100] << 16);
}

// The same for eight characters and v below 10^8.
PRIM_ALWAYS_INLINE uint64_t render8Digits(uint64_t v) {
    uint64_t abcd = (v * 3518437209u) >> 45; // v / 10^4, for v below 2^32
    return render4Digits(abcd) | (render4Digits(v - abcd * 10000) << 32);
}

// Little-endian only, as the rest of the library.
PRIM_ALWAYS_INLINE void store8(char *p, uint64_t w) { memcpy(p, &w, 8); }

PRIM_ALWAYS_INLINE void store4(char *p, uint64_t w) {
    uint32_t w32 = (uint32_t)w;
    memcpy(p, &w32, 4);
}

void d128bid_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf);

// libbid's format: a sign, the coefficient's digits, E, the exponent's sign and the
// exponent. NaN payloads are not shown, a coefficient above 10^34 - 1 prints as 0, and
// no flag is raised. Nothing is written past the terminating zero.
void d128bid_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf) {
    (void)pfpsf;
    uint64_t xh = x.w[1];
    uint64_t lo = x.w[0], hi = xh & BID_HI49;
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
        uint64_t w = render8Digits(lo) >> (8 * (8 - n));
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
            divRemPow10_recip128(lo, hi, 16, &high, &zero, &low, &rem1); // high is below 10^18
            uint64_t q = high / 100000000;
            uint64_t q2 = q / 100000000;
            word[0] = render8Digits(q2);
            word[1] = render8Digits(q - q2 * 100000000);
            word[2] = render8Digits(high - q * 100000000);
        }
        uint64_t q = low / 100000000;
        word[3] = render8Digits(q);
        word[4] = render8Digits(low - q * 100000000);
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
                  | ((render4Digits(expAbs) >> (8 * (4 - k))) << 16);
    store4(str, tail);
    store4(str + k - 1, tail >> (8 * (k - 1)));
}
