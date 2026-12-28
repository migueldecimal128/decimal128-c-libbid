// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The total order, and making a NaN. The checks and sign changes are in bid_small.h.
#include "bid_kernel.h"

#include <stddef.h>

#define SIGN_BIT 0x8000000000000000u

BID_UINT128 d128bid_from_string(char *ps, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

int d128bid_totalOrder(BID_UINT128 x, BID_UINT128 y);
int d128bid_totalOrderMag(BID_UINT128 x, BID_UINT128 y);

// -1, 0 or 1 for two 128-bit numbers.
PRIM_ALWAYS_INLINE int compareWords(uint64_t x1, uint64_t x0, uint64_t y1, uint64_t y0) {
    if (x1 != y1) {
        return (x1 < y1) ? -1 : 1;
    }
    return (x0 > y0) - (x0 < y0);
}

// The total order of magnitudes: -1, 0 or 1.
PRIM_ALWAYS_INLINE int totalMag(BID_UINT128 x, BID_UINT128 y) {
    x = bid_canonical(x);
    y = bid_canonical(y);
    x.w[BID_HIGH_128W] &= ~SIGN_BIT;
    y.w[BID_HIGH_128W] &= ~SIGN_BIT;
    if (bid_isNaN(x) || bid_isNaN(y)) {
        if (!bid_isNaN(x)) {
            return -1;
        }
        if (!bid_isNaN(y)) {
            return 1;
        }
        if (bid_isSNaN(x) != bid_isSNaN(y)) {
            return (bid_isSNaN(x)) ? -1 : 1;
        }
        return compareWords(x.w[BID_HIGH_128W], x.w[BID_LOW_128W], y.w[BID_HIGH_128W], y.w[BID_LOW_128W]);
    }
    if (bid_isInf(x) || bid_isInf(y)) {
        return (int)bid_isInf(x) - (int)bid_isInf(y);
    }
    uint64_t xe = x.w[BID_HIGH_128W] >> 49, ye = y.w[BID_HIGH_128W] >> 49;
    int byExponent = (xe > ye) - (xe < ye);
    bool xz = (x.w[BID_LOW_128W] | (x.w[BID_HIGH_128W] & BID_HI49)) == 0, yz = (y.w[BID_LOW_128W] | (y.w[BID_HIGH_128W] & BID_HI49)) == 0;
    if (xz || yz) {
        return (xz && yz) ? byExponent : (xz) ? -1 : 1;
    }
    int c = bid_compareMag(x, y);
    return (c == CMP754_EQ) ? byExponent : (c == CMP754_LT) ? -1 : 1;
}

int d128bid_totalOrder(BID_UINT128 x, BID_UINT128 y) {
    bool xNeg = (x.w[BID_HIGH_128W] >> 63) != 0, yNeg = (y.w[BID_HIGH_128W] >> 63) != 0;
    if (xNeg != yNeg) {
        return xNeg;
    }
    int c = totalMag(x, y);
    return (xNeg) ? c >= 0 : c <= 0;
}

int d128bid_totalOrderMag(BID_UINT128 x, BID_UINT128 y) { return totalMag(x, y) <= 0; }

BID_UINT128 d128bid_nan(const char *tagp, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// The tag is read as a number, and the low 110 bits of its encoding are the payload.
BID_UINT128 d128bid_nan(const char *tagp, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 res = BID128_INIT_LOW_HIGH(0, 0x7c00000000000000u);
    if (tagp != NULL) {
        BID_UINT128 x = d128bid_from_string((char *)tagp, rnd_mode, pfpsf);
        res.w[BID_LOW_128W] = x.w[BID_LOW_128W];
        res.w[BID_HIGH_128W] |= x.w[BID_HIGH_128W] & 0x00003fffffffffffu;
    }
    return res;
}
