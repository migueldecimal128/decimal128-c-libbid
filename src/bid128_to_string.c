// SPDX-License-Identifier: MIT
#include <stdio.h>

#include "bid128_internal.h"

void __bid128_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf);

// libbid's format: a sign, the coefficient's digits, E, the exponent's sign and the
// exponent. NaN payloads are not shown, a coefficient above 10^34 - 1 prints as 0, and
// no flag is raised.
void __bid128_to_string(char *str, BID_UINT128 x, _IDEC_flags *pfpsf) {
    (void)pfpsf;
    uint64_t hi = x.w[1];
    *str++ = ((hi >> 63) != 0) ? '-' : '+';
    if ((hi & 0x7800000000000000u) == 0x7800000000000000u) {
        const char *word = ((hi & 0x7e00000000000000u) == 0x7e00000000000000u) ? "SNaN"
                         : ((hi & 0x7c00000000000000u) == 0x7c00000000000000u) ? "NaN" : "Inf";
        sprintf(str, "%s", word);
        return;
    }
    unsigned __int128 coeff = ((unsigned __int128)(hi & 0x0001ffffffffffffu) << 64) | x.w[0];
    int expon = (int)((hi >> 49) & 0x3fff) - 6176;
    if ((hi & 0x6000000000000000u) == 0x6000000000000000u) {
        expon = (int)((hi >> 47) & 0x3fff) - 6176;
        coeff = 0;
    }
    const uint64_t ten17 = 100000000000000000u;
    if (coeff >= (unsigned __int128)ten17 * ten17) {
        coeff = 0;
    }
    uint64_t high = (uint64_t)(coeff / ten17);
    uint64_t low = (uint64_t)(coeff % ten17);
    if (high != 0) {
        str += sprintf(str, "%llu%017llu", (unsigned long long)high, (unsigned long long)low);
    } else {
        str += sprintf(str, "%llu", (unsigned long long)low);
    }
    sprintf(str, "E%+d", expon);
}
