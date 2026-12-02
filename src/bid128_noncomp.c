// SPDX-License-Identifier: MIT
// Checks, sign changes, ordering and special values. None of them raises a flag.
#include "bid128_internal.h"

#include <stddef.h>

#include "D128LogBScaleB.h"
#include "D128TotalOrder.h"

#define SIGN_BIT 0x8000000000000000u

BID_UINT128 d128bid_from_string(char *ps, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#define CHECK(name, test)                                                      \
    int name(BID_UINT128 x);                                                   \
    int name(BID_UINT128 x) {                                                  \
        D128 d = shim_decode(x);                                               \
        return test;                                                           \
    }

CHECK(d128bid_isFinite, d128_isFIN(d))
CHECK(d128bid_isNormal, d128_isNormal(d))
CHECK(d128bid_isSubnormal, d128_isSubnormal(d))
CHECK(d128bid_isZero, d128_isZER(d))
CHECK(d128bid_isInf, d128_isINF(d))
CHECK(d128bid_isNaN, d128_isNAN(d))
CHECK(d128bid_isSignaling, d128_isSNAN(d))

#define PAIR(name, op)                                                         \
    int name(BID_UINT128 x, BID_UINT128 y);                                    \
    int name(BID_UINT128 x, BID_UINT128 y) {                                   \
        return op(shim_decode(x), shim_decode(y));                             \
    }

PAIR(d128bid_sameQuantum, d128_isSameQuantum)
PAIR(d128bid_totalOrder, d128_isTotallyOrdered)
PAIR(d128bid_totalOrderMag, d128_isTotallyOrderedMag)

int d128bid_isSigned(BID_UINT128 x);
int d128bid_isCanonical(BID_UINT128 x);
int d128bid_class(BID_UINT128 x);
int d128bid_radix(BID_UINT128 x);
BID_UINT128 d128bid_copy(BID_UINT128 x);
BID_UINT128 d128bid_negate(BID_UINT128 x);
BID_UINT128 d128bid_abs(BID_UINT128 x);
BID_UINT128 d128bid_copySign(BID_UINT128 x, BID_UINT128 y);
BID_UINT128 d128bid_inf(void);
BID_UINT128 d128bid_nan(const char *tagp, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

int d128bid_isSigned(BID_UINT128 x) { return (int)(x.w[1] >> 63); }

// Decoding makes a value canonical, so only a canonical one comes back unchanged.
int d128bid_isCanonical(BID_UINT128 x) {
    BID_UINT128 y = shim_encode(shim_decode(x));
    return x.w[0] == y.w[0] && x.w[1] == y.w[1];
}

// In the order of libbid's class_types: signaling NaN, quiet NaN, then the negative
// classes from infinity to zero, then the positive ones from zero to infinity.
int d128bid_class(BID_UINT128 x) {
    D128 d = shim_decode(x);
    if (d128_isNAN(d)) {
        return (d128_isSNAN(d)) ? 0 : 1;
    }
    int size = (d128_isZER(d)) ? 0 : (d128_isINF(d)) ? 3 : (d128_isSubnormal(d)) ? 1 : 2;
    return (d128_signFlag(d)) ? 5 - size : 6 + size;
}

int d128bid_radix(BID_UINT128 x) {
    (void)x;
    return 10;
}

// The sign functions keep every other bit, canonical or not.
BID_UINT128 d128bid_copy(BID_UINT128 x) { return x; }

BID_UINT128 d128bid_negate(BID_UINT128 x) {
    x.w[1] ^= SIGN_BIT;
    return x;
}

BID_UINT128 d128bid_abs(BID_UINT128 x) {
    x.w[1] &= ~SIGN_BIT;
    return x;
}

BID_UINT128 d128bid_copySign(BID_UINT128 x, BID_UINT128 y) {
    x.w[1] = (x.w[1] & ~SIGN_BIT) | (y.w[1] & SIGN_BIT);
    return x;
}

BID_UINT128 d128bid_inf(void) {
    BID_UINT128 res = {{0, 0x7800000000000000u}};
    return res;
}

// The tag is read as a number, and the low 110 bits of its encoding are the payload.
BID_UINT128 d128bid_nan(const char *tagp, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 res = {{0, 0x7c00000000000000u}};
    if (tagp != NULL) {
        BID_UINT128 x = d128bid_from_string((char *)tagp, rnd_mode, pfpsf);
        res.w[0] = x.w[0];
        res.w[1] |= x.w[1] & 0x00003fffffffffffu;
    }
    return res;
}
