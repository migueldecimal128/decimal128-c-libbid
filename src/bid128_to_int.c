// SPDX-License-Identifier: MIT
#include "bid_kernel.h"

#include <limits.h>
#include <stdint.h>


// On the stored BID words. Conversions to an integer type with the range [min, max]. Out of range, infinity and
// NaN give libbid's fixed value (only the top bit set, for unsigned types too), and
// raise invalid and nothing else. libbid's "x" functions raise inexact.

// Rounds |x| to an integer below 2^64. False if it is not below that, or x is an infinity
// or a NaN. A non-canonical x is a zero.
PRIM_ALWAYS_INLINE bool magnitude(BID_UINT128 x, Round round, uint64_t *mag, bool *inexact) {
    *inexact = false;
    *mag = 0;
    if (!bid_admit(x)) {
        return (x.w[1] & 0x7800000000000000u) != 0x7800000000000000u;
    }
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    int expon = bid_qExp(x);
    if ((c0 | c1) == 0) {
        return true;
    }
    if (expon >= 0) {
        if ((expon > 19) || (c1 != 0)) {
            return false;
        }
        uint64_t hi = mul64(c0, p10lo(expon), mag);
        return hi == 0;
    }
    bool negative = (x.w[1] >> 63) != 0;
    uint64_t q0 = 0, q1 = 0;
    int half = -1; // the discarded part against one half: -1 below, 0 equal, 1 above
    *inexact = true;
    if (expon >= -34) {
        uint64_t r0, r1;
        divRemPow10_recip128(c0, c1, -expon, &q0, &q1, &r0, &r1);
        uint64_t d0 = p10lo(-expon), d1 = p10hi(-expon);
        uint64_t h0 = (d0 >> 1) | (d1 << 63), h1 = d1 >> 1;
        *inexact = (r0 | r1) != 0;
        half = ((r0 == h0) && (r1 == h1)) ? 0 : ((r1 > h1) || ((r1 == h1) && (r0 > h0))) ? 1 : -1;
    }
    bool up;
    switch (round) {
    case ROUND_TIES_TO_EVEN:
        up = (half > 0) || ((half == 0) && ((q0 & 1) != 0));
        break;
    case ROUND_TIES_TO_AWAY:
        up = half >= 0;
        break;
    case ROUND_TOWARD_POSITIVE:
        up = *inexact && !negative;
        break;
    case ROUND_TOWARD_NEGATIVE:
        up = *inexact && negative;
        break;
    default:
        up = false;
        break;
    }
    *mag = q0 + up;
    return (q1 == 0) && (*mag >= q0);
}

static int64_t toSigned(BID_UINT128 x, Round round, bool exact, int64_t min, int64_t max, _IDEC_flags *pfpsf) {
    uint64_t mag;
    bool inexact;
    bool negative = (x.w[1] >> 63) != 0;
    uint64_t limit = (uint64_t)max + negative; // -min is max + 1
    if (!magnitude(x, round, &mag, &inexact) || (mag > limit)) {
        *pfpsf |= 0x01;
        return min;
    }
    *pfpsf |= (exact && inexact) ? BID_INEXACT : 0;
    return (int64_t)((negative) ? 0 - mag : mag);
}

static uint64_t toUnsigned(BID_UINT128 x, Round round, bool exact, uint64_t max, _IDEC_flags *pfpsf) {
    uint64_t mag;
    bool inexact;
    bool negative = (x.w[1] >> 63) != 0;
    if (!magnitude(x, round, &mag, &inexact) || (mag > ((negative) ? 0 : max))) {
        *pfpsf |= 0x01;
        return max / 2 + 1;
    }
    *pfpsf |= (exact && inexact) ? BID_INEXACT : 0;
    return mag;
}

#define SIGNED(name, type, round, exact, min, max)                                         \
    type name(BID_UINT128 x, _IDEC_flags *pfpsf);                                          \
    type name(BID_UINT128 x, _IDEC_flags *pfpsf) {                                         \
        return (type)toSigned(x, round, exact, min, max, pfpsf);                           \
    }

#define UNSIGNED(name, type, round, exact, max)                                            \
    type name(BID_UINT128 x, _IDEC_flags *pfpsf);                                          \
    type name(BID_UINT128 x, _IDEC_flags *pfpsf) {                                         \
        return (type)toUnsigned(x, round, exact, max, pfpsf);                              \
    }

// The ten functions of one type: five directions, without and with inexact.
#define SIGNED_ALL(prefix, type, min, max)                                                 \
    SIGNED(prefix##_rnint, type, ROUND_TIES_TO_EVEN, false, min, max)                      \
    SIGNED(prefix##_rninta, type, ROUND_TIES_TO_AWAY, false, min, max)                     \
    SIGNED(prefix##_int, type, ROUND_TOWARD_ZERO, false, min, max)                         \
    SIGNED(prefix##_floor, type, ROUND_TOWARD_NEGATIVE, false, min, max)                   \
    SIGNED(prefix##_ceil, type, ROUND_TOWARD_POSITIVE, false, min, max)                    \
    SIGNED(prefix##_xrnint, type, ROUND_TIES_TO_EVEN, true, min, max)                      \
    SIGNED(prefix##_xrninta, type, ROUND_TIES_TO_AWAY, true, min, max)                     \
    SIGNED(prefix##_xint, type, ROUND_TOWARD_ZERO, true, min, max)                         \
    SIGNED(prefix##_xfloor, type, ROUND_TOWARD_NEGATIVE, true, min, max)                   \
    SIGNED(prefix##_xceil, type, ROUND_TOWARD_POSITIVE, true, min, max)

#define UNSIGNED_ALL(prefix, type, max)                                                    \
    UNSIGNED(prefix##_rnint, type, ROUND_TIES_TO_EVEN, false, max)                         \
    UNSIGNED(prefix##_rninta, type, ROUND_TIES_TO_AWAY, false, max)                        \
    UNSIGNED(prefix##_int, type, ROUND_TOWARD_ZERO, false, max)                            \
    UNSIGNED(prefix##_floor, type, ROUND_TOWARD_NEGATIVE, false, max)                      \
    UNSIGNED(prefix##_ceil, type, ROUND_TOWARD_POSITIVE, false, max)                       \
    UNSIGNED(prefix##_xrnint, type, ROUND_TIES_TO_EVEN, true, max)                         \
    UNSIGNED(prefix##_xrninta, type, ROUND_TIES_TO_AWAY, true, max)                        \
    UNSIGNED(prefix##_xint, type, ROUND_TOWARD_ZERO, true, max)                            \
    UNSIGNED(prefix##_xfloor, type, ROUND_TOWARD_NEGATIVE, true, max)                      \
    UNSIGNED(prefix##_xceil, type, ROUND_TOWARD_POSITIVE, true, max)

// libbid's int8 type is plain char.
SIGNED_ALL(d128bid_to_int8, char, INT8_MIN, INT8_MAX)
SIGNED_ALL(d128bid_to_int16, short, INT16_MIN, INT16_MAX)
SIGNED_ALL(d128bid_to_int32, int, INT32_MIN, INT32_MAX)
SIGNED_ALL(d128bid_to_int64, long long, INT64_MIN, INT64_MAX)
UNSIGNED_ALL(d128bid_to_uint8, unsigned char, UINT8_MAX)
UNSIGNED_ALL(d128bid_to_uint16, unsigned short, UINT16_MAX)
UNSIGNED_ALL(d128bid_to_uint32, unsigned int, UINT32_MAX)
UNSIGNED_ALL(d128bid_to_uint64, unsigned long long, UINT64_MAX)

// long has its real size. libbid takes it as 32 bits on 64-bit ARM (LIBBID_QUIRKS.md D3).

// The rint functions treat an unknown rounding code as toward zero.
static Round rintRound(_IDEC_round rnd) {
    return (rnd < 5) ? shim_round(rnd) : ROUND_TOWARD_ZERO;
}

long d128bid_lrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
long long d128bid_llrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
long d128bid_lround(BID_UINT128 x, _IDEC_flags *pfpsf);
long long d128bid_llround(BID_UINT128 x, _IDEC_flags *pfpsf);

long d128bid_lrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return (long)toSigned(x, rintRound(rnd_mode), true, LONG_MIN, LONG_MAX, pfpsf);
}

long long d128bid_llrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return toSigned(x, rintRound(rnd_mode), true, INT64_MIN, INT64_MAX, pfpsf);
}

long d128bid_lround(BID_UINT128 x, _IDEC_flags *pfpsf) {
    return (long)toSigned(x, ROUND_TIES_TO_AWAY, false, LONG_MIN, LONG_MAX, pfpsf);
}

long long d128bid_llround(BID_UINT128 x, _IDEC_flags *pfpsf) {
    return toSigned(x, ROUND_TIES_TO_AWAY, false, INT64_MIN, INT64_MAX, pfpsf);
}
