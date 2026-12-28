// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Conversions between decimal128 and binary32 and binary64. Each multiplies by a power of
// ten of 192 bits, which is always enough: make_binary_tables.py --check is the proof.

#include <string.h>

#include "bid_fixed.h"

#include "bid_binary_tables.h"

BID_UINT128 d128bid_from_binary32(float x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_from_binary64(double x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
float d128bid_to_binary32(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
double d128bid_to_binary64(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#define BID_DENORMAL 0x02u
#define BID_OVERFLOW 0x08u
#define BID_UNDERFLOW 0x10u

// The floor of log2 10^k, and of log10 2^e.
PRIM_ALWAYS_INLINE int floorLog2Of10(int k) { return (k * 1741647) >> 19; }
PRIM_ALWAYS_INLINE int floorLog10Of2(int e) { return (e * 1262611) >> 22; }

PRIM_ALWAYS_INLINE const uint64_t *binaryP10(int k) { return BINARY_P10[k - BINARY_P10_LOW]; }

// Whether to round up; half is -1, 0 or 1 as the part dropped is below, at or above one half.
PRIM_ALWAYS_INLINE bool roundsUp(Round round, bool neg, bool odd, bool inexact, int half) {
    switch (round) {
    case ROUND_TIES_TO_EVEN:
        return (half > 0) || ((half == 0) && odd);
    case ROUND_TIES_TO_AWAY:
        return half >= 0;
    case ROUND_TOWARD_POSITIVE:
        return inexact && !neg;
    case ROUND_TOWARD_NEGATIVE:
        return inexact && neg;
    default:
        return false;
    }
}

// m * 2^e, rounded, for 2^63 <= m < 2^64.
PRIM_ALWAYS_INLINE BID_UINT128 fromBinary(uint64_t sign, uint64_t m, int e, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const u128 ten34 = 10 * powerOfTen128(33);
    // Exact values keep the exponent 0, or the largest one that holds them.
    int zeros = __builtin_ctzll(m);
    int a = -(e + zeros);
    if (a <= 0) {
        if (e <= 50) {
            u128 c = (e >= 0) ? (u128)m << e : m >> -e;
            if (c < ten34) {
                return bid_pack(sign, 6176, c);
            }
        }
    } else if (a <= 48) {
        // 10^a is exact in the table, so 5^a is too.
        const uint64_t *p = binaryP10(a);
        u128 five = pack_128_64x64(p[2], p[1]) >> (127 - (floorLog2Of10(a) - a));
        u128 high = (five >> 64) * (m >> zeros);
        if ((high >> 49) == 0) {
            u128 c = (high << 64) + (u128)(uint64_t)five * (m >> zeros);
            if (c < ten34) {
                return bid_pack(sign, 6176 - a, c);
            }
        }
    }
    // 10^d is at most the value, which is less than 20 * 10^d.
    int d = floorLog10Of2(e + 63);
    for (;;) {
        int k = 33 - d;
        const uint64_t *p = binaryP10(k);
        // m * 10^k, without the lowest word.
        u128 t = ((u128)m * p[0]) >> 64;
        t += (u128)m * p[1];
        uint64_t w1 = (uint64_t)t;
        t = (u128)m * p[2] + (uint64_t)(t >> 64);
        int shift = 63 - e - floorLog2Of10(k); // from 13 to 18
        u128 q = t >> shift;
        if (q >= ten34) {
            d++;
            continue;
        }
        u128 rest = ((u128)((uint64_t)t & ((UINT64_C(1) << shift) - 1)) << 64) | w1;
        u128 halfway = (u128)1 << (63 + shift);
        bool inexact = rest != 0;
        int half = (rest > halfway) - (rest < halfway);
        q += roundsUp(shim_round(rnd_mode), sign != 0, (q & 1) != 0, inexact, half);
        if (q == ten34) {
            q = powerOfTen128(33);
            d++;
        }
        *pfpsf |= inexact ? BID_INEXACT : 0;
        return bid_pack(sign, d - 33 + 6176, q);
    }
}

// An infinity or NaN. fraction is the fraction field, at the top of the word without its first bit.
static BID_UINT128 fromBinarySpecial(uint64_t sign, bool isInf, bool quiet, uint64_t fraction, _IDEC_flags *pfpsf) {
    if (isInf) {
        return bid_make(0, (int64_t)(sign | BID_INF_HI));
    }
    *pfpsf |= quiet ? 0 : BID_INVALID;
    u128 payload = (u128)fraction << 46; // at the top of 110 bits
    if (payload >= powerOfTen128(33)) {
        payload = 0;
    }
    return bid_make((int64_t)payload, (int64_t)(sign | BID_NAN_HI | (uint64_t)(payload >> 64)));
}

BID_UINT128 d128bid_from_binary32(float x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint32_t bits;
    memcpy(&bits, &x, sizeof bits);
    uint64_t sign = (uint64_t)(bits >> 31) << 63;
    int be = (int)(bits >> 23) & 0xff;
    uint32_t f = bits & 0x7fffffu;
    if (be == 0xff) {
        return fromBinarySpecial(sign, f == 0, (f >> 22) != 0, (uint64_t)f << 42, pfpsf);
    }
    if (be != 0) {
        return fromBinary(sign, (uint64_t)(f | 0x800000u) << 40, be - 150 - 40, rnd_mode, pfpsf);
    }
    if (f == 0) {
        return bid_pack(sign, 6176, 0);
    }
    *pfpsf |= BID_DENORMAL;
    int n = __builtin_clzll(f);
    return fromBinary(sign, (uint64_t)f << n, -149 - n, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_from_binary64(double x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    uint64_t sign = bits & (uint64_t)BID_SIGN;
    int be = (int)(bits >> 52) & 0x7ff;
    uint64_t f = bits & 0xfffffffffffffu;
    if (be == 0x7ff) {
        return fromBinarySpecial(sign, f == 0, (f >> 51) != 0, f << 13, pfpsf);
    }
    if (be != 0) {
        return fromBinary(sign, (f << 11) | (UINT64_C(1) << 63), be - 1075 - 11, rnd_mode, pfpsf);
    }
    if (f == 0) {
        return bid_pack(sign, 6176, 0);
    }
    *pfpsf |= BID_DENORMAL;
    int n = __builtin_clzll(f);
    return fromBinary(sign, f << n, -1074 - n, rnd_mode, pfpsf);
}

// The bits of x, without its sign, in the format with `bits` significant bits and exponents
// from 1 - emax to emax.
PRIM_ALWAYS_INLINE uint64_t toBinary(BID_UINT128 x, int bits, int emax, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const uint64_t infinity = (uint64_t)(2 * emax + 1) << (bits - 1);
    if (!bid_isFinite(x)) {
        if (bid_isInf(x)) {
            return infinity;
        }
        *pfpsf |= bid_isSNaN(x) ? BID_INVALID : 0;
        x = bid_canonical(x);
        u128 payload = pack_128_64x64(x.w[BID_HIGH_128W] & ((UINT64_C(1) << 46) - 1), x.w[BID_LOW_128W]);
        return infinity | (UINT64_C(1) << (bits - 2)) | (uint64_t)(payload >> (112 - bits));
    }
    if (bid_isZero(x)) {
        return 0;
    }
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    Round round = shim_round(rnd_mode);
    int k = bid_qExp(x);
    if (k > 308) {
        goto overflow;
    }
    // Anything below is less than half of the smallest number, so only its sign matters.
    k = (k < BINARY_P10_LOW) ? BINARY_P10_LOW : k;
    u128 c = bid_coeff(x);
    int n = ((uint64_t)(c >> 64) != 0) ? __builtin_clzll((uint64_t)(c >> 64)) : 64 + __builtin_clzll((uint64_t)c);
    c <<= n;
    // c * 10^k in 320 bits, without the lowest two words.
    const uint64_t *p = binaryP10(k);
    uint64_t c0 = (uint64_t)c, c1 = (uint64_t)(c >> 64);
    u128 t = ((u128)c0 * p[0]) >> 64;
    t += (u128)c0 * p[1];
    u128 u = (u128)c1 * p[0] + (uint64_t)t;
    t = (u128)c0 * p[2] + (uint64_t)(t >> 64);
    u = (u128)c1 * p[1] + (uint64_t)t + (uint64_t)(u >> 64);
    uint64_t w2 = (uint64_t)u;
    u = (u128)c1 * p[2] + (uint64_t)(t >> 64) + (uint64_t)(u >> 64);
    // Every bit that can be a result bit or the halfway bit is in v; the lowest bit of v also
    // stands for everything below.
    uint64_t v = (uint64_t)(u >> 64);
    v |= (((uint64_t)u | w2) != 0);
    int top = (int)(v >> 63);
    int e = 127 - n + floorLog2Of10(k) + top; // the value is at least 2^e and below 2^(e+1)
    int drop = 63 + top - bits;
    bool tiny = e < 1 - emax;
    if (tiny) {
        drop += 1 - emax - e;
        if (drop > 62) {
            int extra = drop - 62;
            v = (extra > 63) ? 1 : (v >> extra) | ((v << (64 - extra)) != 0);
            drop = 62;
        }
        e = 1 - emax;
    }
    uint64_t q = v >> drop, rest = v & ((UINT64_C(1) << drop) - 1), halfway = UINT64_C(1) << (drop - 1);
    bool inexact = rest != 0;
    q += roundsUp(round, neg, (q & 1) != 0, inexact, (rest > halfway) - (rest < halfway));
    if (inexact) {
        *pfpsf |= BID_INEXACT;
        if (tiny) {
            // Tiny is after rounding: a value that the next bit too would round up to the
            // smallest normal number is not.
            bool normal = false;
            if (q == UINT64_C(1) << (bits - 1)) {
                uint64_t q2 = v >> (drop - 1), rest2 = rest & (halfway - 1), half2 = halfway >> 1;
                q2 += roundsUp(round, neg, (q2 & 1) != 0, rest2 != 0, (rest2 > half2) - (rest2 < half2));
                normal = q2 == UINT64_C(1) << bits;
            }
            *pfpsf |= normal ? 0 : BID_UNDERFLOW;
        }
    }
    // The leading bit, or a carry past it, adds to the exponent.
    uint64_t r = ((uint64_t)(e + emax - 1) << (bits - 1)) + q;
    if (r < infinity) {
        return r;
    }
overflow:
    *pfpsf |= BID_OVERFLOW | BID_INEXACT;
    return roundsUp(round, neg, true, true, 1) ? infinity : infinity - 1;
}

float d128bid_to_binary32(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint32_t r = (uint32_t)(x.w[BID_HIGH_128W] >> 32) & 0x80000000u;
    r |= (uint32_t)toBinary(x, 24, 127, rnd_mode, pfpsf);
    float f;
    memcpy(&f, &r, sizeof f);
    return f;
}

double d128bid_to_binary64(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t r = (x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN) | toBinary(x, 53, 1023, rnd_mode, pfpsf);
    double f;
    memcpy(&f, &r, sizeof f);
    return f;
}
