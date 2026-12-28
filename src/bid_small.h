// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_SMALL_H
#define DECIMAL128_C_LIBBID_SMALL_H

// The functions of a few instructions. entry.c includes them, so that the library's
// functions contain them rather than call them.

#include <limits.h>

#include "bid_kernel.h"

#define SIGN_BIT 0x8000000000000000u

// The d128bid_* functions of entry.c's table. In configuration 000 they are the library's
// own functions (direct_names.h); otherwise entry.c's wrappers contain them.
#ifdef D128BID_DIRECT_NAMES
#define SMALL_ENTRY
#else
#define SMALL_ENTRY PRIM_ALWAYS_INLINE
#endif

// Whether x, finite, canonical and nonzero, is below 10^-6143 in magnitude.
PRIM_ALWAYS_INLINE bool isTiny(BID_UINT128 x) {
    int biased = (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff);
    if (biased > 32) {
        return false;
    }
    // Below 10^33 units of 10^-6176.
    int k = 33 - biased;
    uint64_t hi = x.w[BID_HIGH_128W] & BID_HI49;
    return (hi < p10hi(k)) || ((hi == p10hi(k)) && (x.w[BID_LOW_128W] < p10lo(k)));
}

PRIM_ALWAYS_INLINE bool isNonzero(BID_UINT128 x) { return bid_admit(x) && ((x.w[BID_LOW_128W] | (x.w[BID_HIGH_128W] & BID_HI49)) != 0); }

// As bid_isZero. First the usual case: not in the large-coefficient form (so not special)
// and a high word below 10^34's, so canonical: zero when the coefficient is. The rest,
// without a branch or a table.
PRIM_ALWAYS_INLINE bool isZero(BID_UINT128 x) {
    const uint64_t maxHi = UINT64_C(0x1ED09BEAD87C0), maxLo = UINT64_C(0x378D8E63FFFFFFFF); // 10^34 - 1
    uint64_t hi = x.w[BID_HIGH_128W] & BID_HI49;
    if (((x.w[BID_HIGH_128W] & BID_STEERING) != BID_STEERING) && (hi < maxHi)) {
        return (hi | x.w[BID_LOW_128W]) == 0;
    }
    bool none = (hi | x.w[BID_LOW_128W]) == 0;
    bool over = (hi > maxHi) | ((hi == maxHi) & (x.w[BID_LOW_128W] > maxLo));
    bool large = (x.w[BID_HIGH_128W] & BID_STEERING) == BID_STEERING;
    return (none | over | large) & ((x.w[BID_HIGH_128W] & BID_INF_HI) != BID_INF_HI);
}

#define CHECK(name, test) SMALL_ENTRY int name(BID_UINT128 x) { return test; }

CHECK(d128bid_isFinite, bid_isFinite(x))
CHECK(d128bid_isNormal, isNonzero(x) && !isTiny(x))
CHECK(d128bid_isSubnormal, isNonzero(x) && isTiny(x))
CHECK(d128bid_isZero, isZero(x))
CHECK(d128bid_isInf, bid_isInf(x))
CHECK(d128bid_isNaN, bid_isNaN(x))
CHECK(d128bid_isSignaling, bid_isSNaN(x))


SMALL_ENTRY int d128bid_sameQuantum(BID_UINT128 x, BID_UINT128 y) {
    if (bid_isFinite(x) && bid_isFinite(y)) {
        return bid_biased(x.w[BID_HIGH_128W]) == bid_biased(y.w[BID_HIGH_128W]);
    }
    return (bid_isNaN(x) && bid_isNaN(y)) || (bid_isInf(x) && bid_isInf(y));
}

SMALL_ENTRY int d128bid_isSigned(BID_UINT128 x) { return (int)(x.w[BID_HIGH_128W] >> 63); }

SMALL_ENTRY int d128bid_isCanonical(BID_UINT128 x) {
    BID_UINT128 y = bid_canonical(x);
    return x.w[BID_LOW_128W] == y.w[BID_LOW_128W] && x.w[BID_HIGH_128W] == y.w[BID_HIGH_128W];
}

// In the order of libbid's class_types: signaling NaN, quiet NaN, then the negative
// classes from infinity to zero, then the positive ones from zero to infinity.
PRIM_ALWAYS_INLINE int d128bid_class(BID_UINT128 x) {
    if (bid_isNaN(x)) {
        return (bid_isSNaN(x)) ? 0 : 1;
    }
    int size = (bid_isInf(x)) ? 3 : (!isNonzero(x)) ? 0 : (isTiny(x)) ? 1 : 2;
    return ((x.w[BID_HIGH_128W] >> 63) != 0) ? 5 - size : 6 + size;
}

SMALL_ENTRY int d128bid_radix(BID_UINT128 x) {
    (void)x;
    return 10;
}

// The sign functions keep every other bit, canonical or not.
SMALL_ENTRY BID_UINT128 d128bid_copy(BID_UINT128 x) { return x; }

SMALL_ENTRY BID_UINT128 d128bid_negate(BID_UINT128 x) {
    x.w[BID_HIGH_128W] ^= SIGN_BIT;
    return x;
}

SMALL_ENTRY BID_UINT128 d128bid_abs(BID_UINT128 x) {
    x.w[BID_HIGH_128W] &= ~SIGN_BIT;
    return x;
}

SMALL_ENTRY BID_UINT128 d128bid_copySign(BID_UINT128 x, BID_UINT128 y) {
    x.w[BID_HIGH_128W] = (x.w[BID_HIGH_128W] & ~SIGN_BIT) | (y.w[BID_HIGH_128W] & SIGN_BIT);
    return x;
}

PRIM_ALWAYS_INLINE BID_UINT128 d128bid_inf(void) {
    BID_UINT128 res = BID128_INIT_LOW_HIGH(0, 0x7800000000000000u);
    return res;
}

// The bodies of the integer conversions. The 32-bit entries do not call the 64-bit ones:
// in a position-independent build an exported function may be replaced at link time, so
// the compiler calls it, with a stack frame, rather than inline it.
PRIM_ALWAYS_INLINE BID_UINT128 fromInt64(long long x) {
    uint64_t neg = (uint64_t)(x >> 63);
    BID_UINT128 r = BID128_INIT_LOW_HIGH(((uint64_t)x ^ neg) - neg, (neg << 63) | UINT64_C(0x3040000000000000));
    return r;
}

PRIM_ALWAYS_INLINE BID_UINT128 fromUInt64(unsigned long long x) {
    BID_UINT128 r = BID128_INIT_LOW_HIGH(x, UINT64_C(0x3040000000000000));
    return r;
}

SMALL_ENTRY BID_UINT128 d128bid_from_int64(long long x) { return fromInt64(x); }
SMALL_ENTRY BID_UINT128 d128bid_from_uint64(unsigned long long x) { return fromUInt64(x); }
SMALL_ENTRY BID_UINT128 d128bid_from_int32(int x) { return fromInt64(x); }
SMALL_ENTRY BID_UINT128 d128bid_from_uint32(unsigned int x) { return fromUInt64(x); }

SMALL_ENTRY BID_UINT128 d128bid_quantum(BID_UINT128 x, _IDEC_flags *pfpsf) {
    (void)pfpsf;
    uint64_t hi = x.w[BID_HIGH_128W];
    BID_UINT128 res = BID128_INIT_LOW_HIGH(1, (uint64_t)bid_biased(hi) << 49);
    if (!bid_isFinite(x)) {
        bool isNaN = (hi & 0x7c00000000000000u) == 0x7c00000000000000u;
        // libbid leaves a NaN's low word unset.
        res.w[BID_LOW_128W] = (isNaN) ? x.w[BID_LOW_128W] : 0;
        res.w[BID_HIGH_128W] = (isNaN) ? (hi & 0xfdffffffffffffffu) : BID_INF_HI;
    }
    return res;
}

SMALL_ENTRY int d128bid_quantexp(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (!bid_isFinite(x)) {
        *pfpsf |= 0x01;
        return INT_MIN;
    }
    return bid_biased(x.w[BID_HIGH_128W]) - 6176;
}

SMALL_ENTRY long long d128bid_llquantexp(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (!bid_isFinite(x)) {
        *pfpsf |= 0x01;
        return LLONG_MIN;
    }
    return bid_biased(x.w[BID_HIGH_128W]) - 6176;
}

// Unordered: 1 if either is a NaN. A signaling one raises invalid.
SMALL_ENTRY int d128bid_quiet_unordered(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    if (!bid_isNaN(x) && !bid_isNaN(y)) {
        return 0;
    }
    if (bid_isSNaN(x) || bid_isSNaN(y)) {
        *pfpsf |= BID_INVALID;
    }
    return 1;
}

SMALL_ENTRY int d128bid_quiet_ordered(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return 1 - d128bid_quiet_unordered(x, y, pfpsf);
}

BID_UINT128 d128bid_scalbnRest(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// Usually only the exponent changes.
SMALL_ENTRY BID_UINT128 d128bid_scalbn(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t e = ((x.w[BID_HIGH_128W] >> 49) & 0x3fff) + (uint64_t)(int64_t)n;
    if (bid_plain(x) && (e <= 12287)) {
        x.w[BID_HIGH_128W] += (uint64_t)(int64_t)n << 49;
        return x;
    }
    return d128bid_scalbnRest(x, n, rnd_mode, pfpsf);
}

SMALL_ENTRY BID_UINT128 d128bid_ldexp(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return d128bid_scalbn(x, n, rnd_mode, pfpsf);
}

#undef CHECK

#endif
