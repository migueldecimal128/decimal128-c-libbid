// SPDX-License-Identifier: MIT
#include "Round05Up.h"

#include <stddef.h> // NULL
#include <stdint.h>

#include "Verify.h"

static bool isMultipleOf5_128(int64_t dw0, int64_t dw1);

D128 round05Up_fromTowardZero(D128 truncated, bool inexact) {
    if (!inexact || !d128_isFIN(truncated)) {
        return truncated;
    }
    // A last digit of 0 or 5 is a coefficient that is a multiple of 5.
    U128 coeff = d128_u128(truncated);
    if (!isMultipleOf5_128(coeff.dw0, coeff.dw1)) {
        return truncated;
    }
    // The coefficient ends in 0 or 5, so it is at most 10^34 - 5: one more stays
    // canonical, and the carry out of the low word lands in the coefficient bits
    // of the high word, leaving the sign and exponent alone.
    uint64_t lo = (uint64_t)truncated.ubdLo64 + 1;
    uint64_t hi = (uint64_t)truncated.ubdHi64 + (lo == 0);
    D128 r = d128_make((int64_t)lo, (int64_t)hi);
    verify("", d128_qExp(r) == d128_qExp(truncated));
    return r;
}

void round05Up_mergeFlags_ctxnull(const Flags *local, Context *ctxnull) {
    if (ctxnull != NULL) {
        ctxnull->flags->bits |= local->bits;
    }
}

D128 round05Up_finish_ctxnull(D128 truncated, const Flags *local, Context *ctxnull) {
    round05Up_mergeFlags_ctxnull(local, ctxnull);
    return round05Up_fromTowardZero(truncated, flags_isSet(local, EXC754_INEXACT));
}

// Whether the 128-bit unsigned value (dw1:dw0) is a multiple of 5. Because
// 2^32 = 1 (mod 5), the value is congruent to the sum of its four 32-bit
// pieces; that sum is below 2^34, so one signed remainder finishes it.
static bool isMultipleOf5_128(int64_t dw0, int64_t dw1) {
    const int64_t mask = INT64_C(0xFFFFFFFF);
    int64_t sum = (dw0 & mask) + ((int64_t)((uint64_t)dw0 >> 32))
                + (dw1 & mask) + ((int64_t)((uint64_t)dw1 >> 32));
    return (sum % 5) == 0;
}
