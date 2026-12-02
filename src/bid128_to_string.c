// SPDX-License-Identifier: MIT
#include <string.h>

#include "bid128_internal.h"

#define TEN17 100000000000000000u

static const char PAIRS[201] =
    "00010203040506070809101112131415161718192021222324252627282930313233343536373839404142434445464748"
    "49505152535455565758596061626364656667686970717273747576777879808182838485868788899091929394959697"
    "9899";

// Writes the digits of v, or at least `width` of them, so that they end at `end`.
// Returns where they start.
static char *digits(char *end, uint64_t v, int width) {
    char *stop = end - width;
    while (v >= 100) {
        end -= 2;
        memcpy(end, PAIRS + 2 * (v % 100), 2);
        v /= 100;
    }
    if (v >= 10) {
        end -= 2;
        memcpy(end, PAIRS + 2 * v, 2);
    } else {
        *--end = (char)('0' + v);
    }
    while (end > stop) {
        *--end = '0';
    }
    return end;
}

void d128bid_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf);

// libbid's format: a sign, the coefficient's digits, E, the exponent's sign and the
// exponent. NaN payloads are not shown, a coefficient above 10^34 - 1 prints as 0, and
// no flag is raised.
void d128bid_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf) {
    (void)pfpsf;
    uint64_t hi = x.w[1];
    *str++ = ((hi >> 63) != 0) ? '-' : '+';
    if ((hi & 0x7800000000000000u) == 0x7800000000000000u) {
        const char *word = ((hi & 0x7e00000000000000u) == 0x7e00000000000000u) ? "SNaN"
                         : ((hi & 0x7c00000000000000u) == 0x7c00000000000000u) ? "NaN" : "Inf";
        strcpy(str, word);
        return;
    }
    unsigned __int128 coeff = ((unsigned __int128)(hi & 0x0001ffffffffffffu) << 64) | x.w[0];
    int expon = (int)((hi >> 49) & 0x3fff) - 6176;
    if ((hi & 0x6000000000000000u) == 0x6000000000000000u) {
        expon = (int)((hi >> 47) & 0x3fff) - 6176;
        coeff = 0;
    }
    if (coeff >= (unsigned __int128)TEN17 * TEN17) {
        coeff = 0;
    }
    char buffer[40];
    char *end = buffer + sizeof buffer;
    char *start;
    if ((coeff >> 64) == 0) {
        start = digits(end, (uint64_t)coeff, 1);
    } else {
        start = digits(end, (uint64_t)(coeff % TEN17), 17);
        start = digits(start, (uint64_t)(coeff / TEN17), 1);
    }
    memcpy(str, start, (size_t)(end - start));
    str += end - start;
    *str++ = 'E';
    *str++ = (expon < 0) ? '-' : '+';
    start = digits(end, (uint64_t)((expon < 0) ? -expon : expon), 1);
    memcpy(str, start, (size_t)(end - start));
    str[end - start] = 0;
}
