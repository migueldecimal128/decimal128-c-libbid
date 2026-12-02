// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128NONCOMPUTATIONAL_H
#define DECIMAL128C_CORE_D128NONCOMPUTATIONAL_H

// IEEE 754-2019 Section 5.5.1 non-computational sign operations: negate, abs, copy and
// copySign. Pure bit manipulation of the sign bit; no rounding, no flags.

#include <stdbool.h>
#include <stdint.h>

#include "D128.h"

static inline D128 d128_negate(D128 x) {
    return d128_make(x.ubdLo64, x.ubdHi64 ^ (INT64_C(1) << 49));
}

// The two-arg Swift `d128_negate(_:_:)` overload; conditional negation.
static inline D128 d128_negateIf(D128 x, bool performNegation) {
    return d128_make(x.ubdLo64, x.ubdHi64 ^ ((int64_t)((performNegation) ? 1 : 0) << 49));
}

static inline D128 d128_abs(D128 x) {
    return d128_make(x.ubdLo64, x.ubdHi64 & ~(INT64_C(1) << 49));
}

static inline D128 d128_copy(D128 x) {
    return x;
}

static inline D128 d128_copySign(D128 x, D128 signDonor) {
    // Transplant the donor's sign bit (dfd bit 113 = dw1 bit 49).
    int64_t signBit = INT64_C(1) << 49;
    return d128_make(x.ubdLo64, (x.ubdHi64 & ~signBit) | (signDonor.ubdHi64 & signBit));
}

#endif
