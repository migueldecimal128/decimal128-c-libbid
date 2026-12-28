// SPDX-FileCopyrightText: 2026 MiguelDecimal128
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

// At least one operand is an infinity, a NaN or not canonical.
static PRIM_NOINLINE int compareSpecial(BID_UINT128 x, BID_UINT128 y, bool signaling, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        if (signaling || bid_isSNaN(x) || bid_isSNaN(y)) {
            *pfpsf |= BID_INVALID;
        }
        return CMP754_UNORDERED;
    }
    bool xNeg = (x.w[BID_HIGH_128W] >> 63) != 0, yNeg = (y.w[BID_HIGH_128W] >> 63) != 0;
    if (bid_isInf(x)) {
        if (bid_isInf(y) && (xNeg == yNeg)) {
            return CMP754_EQ;
        }
        return (xNeg) ? CMP754_LT : CMP754_GT;
    }
    if (bid_isInf(y)) {
        return (yNeg) ? CMP754_GT : CMP754_LT;
    }
    return bid_compareFinite(bid_canonical(x), bid_canonical(y));
}

PRIM_ALWAYS_INLINE int compare(BID_UINT128 x, BID_UINT128 y, bool signaling, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) {
        return compareSpecial(x, y, signaling, pfpsf);
    }
    return bid_compareFinite(x, y);
}

// Whether x and y are equal. When the exponents differ, the low words of the scaled
// coefficients nearly always do too, and one multiply shows it.
PRIM_ALWAYS_INLINE int equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    if (!bid_plain(x) || !bid_plain(y)) {
        return compare(x, y, false, pfpsf) == CMP754_EQ;
    }
    uint64_t x1 = x.w[BID_HIGH_128W] & BID_HI49, y1 = y.w[BID_HIGH_128W] & BID_HI49;
    uint64_t differ = x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W];
    if ((differ >> 49) == 0) {
        return (differ | (x.w[BID_LOW_128W] ^ y.w[BID_LOW_128W])) == 0;
    }
    bool xz = (x.w[BID_LOW_128W] | x1) == 0, yz = (y.w[BID_LOW_128W] | y1) == 0;
    if (xz || yz || ((differ >> 63) != 0)) {
        return xz && yz;
    }
    int gap = (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff) - (int)((y.w[BID_HIGH_128W] >> 49) & 0x3fff);
    bool swap = gap < 0;
    uint64_t a0 = swap ? y.w[BID_LOW_128W] : x.w[BID_LOW_128W], b0 = swap ? x.w[BID_LOW_128W] : y.w[BID_LOW_128W];
    gap = swap ? -gap : gap;
    if ((gap > 33) || (a0 * p10lo(gap) != b0)) {
        return 0;
    }
    return d128bid_compareScaled(x.w[BID_LOW_128W], x1, bid_qExp(x), y.w[BID_LOW_128W], y1, bid_qExp(y)) == CMP754_EQ;
}

int d128bid_quiet_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
int d128bid_quiet_not_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

int d128bid_quiet_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) { return equal(x, y, pfpsf); }
int d128bid_quiet_not_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) { return !equal(x, y, pfpsf); }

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

QUIET(d128bid_quiet_greater, GT)
QUIET(d128bid_quiet_greater_equal, GT | EQ)
QUIET(d128bid_quiet_greater_unordered, GT | UN)
QUIET(d128bid_quiet_less, LT)
QUIET(d128bid_quiet_less_equal, LT | EQ)
QUIET(d128bid_quiet_less_unordered, LT | UN)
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
