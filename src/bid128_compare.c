// SPDX-License-Identifier: MIT
// Comparisons.

#include <stdbool.h>
#include <stdint.h>

#include "bid_kernel.h"

// A set of the four outcomes: bit CMP754_LT, CMP754_EQ, CMP754_GT or CMP754_UNORDERED.
enum { LT = 1, EQ = 2, GT = 4, UN = 8 };

// The outcome for magnitudes, of nonzero values with exponents that differ.
PRIM_NOINLINE int d128bid_compareScaled(uint64_t x0, uint64_t x1, int xe, uint64_t y0, uint64_t y1, int ye) {
    bool swap = xe < ye;
    int gap = (swap) ? ye - xe : xe - ye;
    uint64_t a0 = (swap) ? y0 : x0, a1 = (swap) ? y1 : x1;
    uint64_t b0 = (swap) ? x0 : y0, b1 = (swap) ? x1 : y1;
    // a * 10^gap against b, which is below 2^113.
    int above = (swap) ? CMP754_LT : CMP754_GT;
    if (gap > 33) {
        return above;
    }
    uint64_t t0 = p10lo(gap), t1 = p10hi(gap);
    int bits = ((a1 != 0) ? 64 + bitLen_u64(a1) : bitLen_u64(a0)) + ((t1 != 0) ? 64 + bitLen_u64(t1) : bitLen_u64(t0));
    if (bits - 2 >= 113) {
        return above;
    }
    // Here the product is below 2^114.
    uint64_t lo;
    uint64_t hi = mul64(a0, t0, &lo) + a0 * t1 + a1 * t0;
    if ((hi == b1) && (lo == b0)) {
        return CMP754_EQ;
    }
    return ((hi > b1) || ((hi == b1) && (lo > b0))) ? above : CMP754_LT + CMP754_GT - above;
}

// Of two finite, canonical values.
PRIM_ALWAYS_INLINE int compareFinite(BID_UINT128 x, BID_UINT128 y) {
    uint64_t x0 = x.w[0], x1 = x.w[1] & BID_HI49;
    uint64_t y0 = y.w[0], y1 = y.w[1] & BID_HI49;
    bool xNeg = (x.w[1] >> 63) != 0, yNeg = (y.w[1] >> 63) != 0;
    if ((x0 | x1) == 0) {
        return ((y0 | y1) == 0) ? CMP754_EQ : (yNeg) ? CMP754_GT : CMP754_LT;
    }
    if (((y0 | y1) == 0) || (xNeg != yNeg)) {
        return (xNeg) ? CMP754_LT : CMP754_GT;
    }
    int mag = bid_compareMag(x, y);
    return (xNeg) ? CMP754_LT + CMP754_GT - mag : mag;
}

// At least one operand is an infinity, a NaN or not canonical.
static PRIM_NOINLINE int compareSpecial(BID_UINT128 x, BID_UINT128 y, bool signaling, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        if (signaling || bid_isSNaN(x) || bid_isSNaN(y)) {
            *pfpsf |= BID_INVALID;
        }
        return CMP754_UNORDERED;
    }
    bool xNeg = (x.w[1] >> 63) != 0, yNeg = (y.w[1] >> 63) != 0;
    if (bid_isInf(x)) {
        if (bid_isInf(y) && (xNeg == yNeg)) {
            return CMP754_EQ;
        }
        return (xNeg) ? CMP754_LT : CMP754_GT;
    }
    if (bid_isInf(y)) {
        return (yNeg) ? CMP754_GT : CMP754_LT;
    }
    return compareFinite(bid_canonical(x), bid_canonical(y));
}

PRIM_ALWAYS_INLINE int compare(BID_UINT128 x, BID_UINT128 y, bool signaling, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) {
        return compareSpecial(x, y, signaling, pfpsf);
    }
    return compareFinite(x, y);
}

#define QUIET(name, set)                                                                   \
    int name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);                            \
    int name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {                           \
        return ((set) >> compare(x, y, false, pfpsf)) & 1;                                 \
    }

#define SIGNALING(name, set)                                                               \
    int name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);                            \
    int name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {                           \
        return ((set) >> compare(x, y, true, pfpsf)) & 1;                                  \
    }

QUIET(d128bid_quiet_equal, EQ)
QUIET(d128bid_quiet_greater, GT)
QUIET(d128bid_quiet_greater_equal, GT | EQ)
QUIET(d128bid_quiet_greater_unordered, GT | UN)
QUIET(d128bid_quiet_less, LT)
QUIET(d128bid_quiet_less_equal, LT | EQ)
QUIET(d128bid_quiet_less_unordered, LT | UN)
QUIET(d128bid_quiet_not_equal, LT | GT | UN)
QUIET(d128bid_quiet_not_greater, LT | EQ | UN)
QUIET(d128bid_quiet_not_less, GT | EQ | UN)

SIGNALING(d128bid_signaling_greater, GT)
SIGNALING(d128bid_signaling_greater_equal, GT | EQ)
SIGNALING(d128bid_signaling_greater_unordered, GT | UN)
SIGNALING(d128bid_signaling_less, LT)
SIGNALING(d128bid_signaling_less_equal, LT | EQ)
SIGNALING(d128bid_signaling_less_unordered, LT | UN)
SIGNALING(d128bid_signaling_not_greater, LT | EQ | UN)
SIGNALING(d128bid_signaling_not_less, GT | EQ | UN)
