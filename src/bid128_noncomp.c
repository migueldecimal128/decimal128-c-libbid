// SPDX-License-Identifier: MIT
// Checks, sign changes, ordering and special values. None of them raises a flag.
#include "bid128_internal.h"

#include <stddef.h>

#include "D128LogBScaleB.h"
#include "D128TotalOrder.h"

#define SIGN_BIT 0x8000000000000000u

BID_UINT128 __bid128_from_string(char *ps, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#define CHECK(name, test)                                                      \
    int name(BID_UINT128 x);                                                   \
    int name(BID_UINT128 x) {                                                  \
        D128 d = shim_decode(x);                                               \
        return test;                                                           \
    }

CHECK(__bid128_isFinite, d128_isFIN(d))
CHECK(__bid128_isNormal, d128_isNormal(d))
CHECK(__bid128_isSubnormal, d128_isSubnormal(d))
CHECK(__bid128_isZero, d128_isZER(d))
CHECK(__bid128_isInf, d128_isINF(d))
CHECK(__bid128_isNaN, d128_isNAN(d))
CHECK(__bid128_isSignaling, d128_isSNAN(d))

#define PAIR(name, op)                                                         \
    int name(BID_UINT128 x, BID_UINT128 y);                                    \
    int name(BID_UINT128 x, BID_UINT128 y) {                                   \
        return op(shim_decode(x), shim_decode(y));                             \
    }

PAIR(__bid128_sameQuantum, d128_isSameQuantum)
PAIR(__bid128_totalOrder, d128_isTotallyOrdered)
PAIR(__bid128_totalOrderMag, d128_isTotallyOrderedMag)

int __bid128_isSigned(BID_UINT128 x);
int __bid128_isCanonical(BID_UINT128 x);
int __bid128_class(BID_UINT128 x);
int __bid128_radix(BID_UINT128 x);
BID_UINT128 __bid128_copy(BID_UINT128 x);
BID_UINT128 __bid128_negate(BID_UINT128 x);
BID_UINT128 __bid128_abs(BID_UINT128 x);
BID_UINT128 __bid128_copySign(BID_UINT128 x, BID_UINT128 y);
BID_UINT128 __bid128_inf(void);
BID_UINT128 __bid128_nan(const char *tagp);
int __bid_is754(void);
int __bid_is754R(void);

int __bid128_isSigned(BID_UINT128 x) { return (int)(x.w[1] >> 63); }

// Decoding makes a value canonical, so only a canonical one comes back unchanged.
int __bid128_isCanonical(BID_UINT128 x) {
    BID_UINT128 y = shim_encode(shim_decode(x));
    return x.w[0] == y.w[0] && x.w[1] == y.w[1];
}

// In the order of libbid's class_types: signaling NaN, quiet NaN, then the negative
// classes from infinity to zero, then the positive ones from zero to infinity.
int __bid128_class(BID_UINT128 x) {
    D128 d = shim_decode(x);
    if (d128_isNAN(d)) {
        return (d128_isSNAN(d)) ? 0 : 1;
    }
    int size = (d128_isZER(d)) ? 0 : (d128_isINF(d)) ? 3 : (d128_isSubnormal(d)) ? 1 : 2;
    return (d128_signFlag(d)) ? 5 - size : 6 + size;
}

int __bid128_radix(BID_UINT128 x) {
    (void)x;
    return 10;
}

// The sign functions keep every other bit, canonical or not.
BID_UINT128 __bid128_copy(BID_UINT128 x) { return x; }

BID_UINT128 __bid128_negate(BID_UINT128 x) {
    x.w[1] ^= SIGN_BIT;
    return x;
}

BID_UINT128 __bid128_abs(BID_UINT128 x) {
    x.w[1] &= ~SIGN_BIT;
    return x;
}

BID_UINT128 __bid128_copySign(BID_UINT128 x, BID_UINT128 y) {
    x.w[1] = (x.w[1] & ~SIGN_BIT) | (y.w[1] & SIGN_BIT);
    return x;
}

BID_UINT128 __bid128_inf(void) {
    BID_UINT128 res = {{0, 0x7800000000000000u}};
    return res;
}

// The tag is read as a number, and the low 110 bits of its encoding are the payload.
BID_UINT128 __bid128_nan(const char *tagp) {
    BID_UINT128 res = {{0, 0x7c00000000000000u}};
    if (tagp != NULL) {
        _IDEC_flags ignored = 0;
        BID_UINT128 x = __bid128_from_string((char *)tagp, 0, &ignored);
        res.w[0] = x.w[0];
        res.w[1] |= x.w[1] & 0x00003fffffffffffu;
    }
    return res;
}

int __bid_is754(void) { return 0; }
int __bid_is754R(void) { return 1; }
