// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

#include <limits.h>
#include <stdint.h>

#include "D128ToIntegral.h"

// Conversions to an integer type with the range [min, max]. Out of range, infinity and
// NaN give libbid's fixed value (only the top bit set, for unsigned types too), and
// raise invalid and nothing else. libbid's "x" functions raise inexact.

static int64_t toSigned(BID_UINT128 x, Round round, bool exact, int64_t min, int64_t max, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(round, &flags);
    int64_t r = d128ConvertToInt64_ctxnull(shim_decode(x), round, !exact, &ctx);
    if (flags_isSet(&flags, EXC754_INVALID_OPERATION) || r < min || r > max) {
        *pfpsf |= 0x01;
        return min;
    }
    *pfpsf |= shim_flags(flags);
    return r;
}

static uint64_t toUnsigned(BID_UINT128 x, Round round, bool exact, uint64_t max, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(round, &flags);
    uint64_t r = d128ConvertToUInt64_ctxnull(shim_decode(x), round, !exact, &ctx);
    if (flags_isSet(&flags, EXC754_INVALID_OPERATION) || r > max) {
        *pfpsf |= 0x01;
        return max / 2 + 1;
    }
    *pfpsf |= shim_flags(flags);
    return r;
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
SIGNED_ALL(__bid128_to_int8, char, INT8_MIN, INT8_MAX)
SIGNED_ALL(__bid128_to_int16, short, INT16_MIN, INT16_MAX)
SIGNED_ALL(__bid128_to_int32, int, INT32_MIN, INT32_MAX)
SIGNED_ALL(__bid128_to_int64, long long, INT64_MIN, INT64_MAX)
UNSIGNED_ALL(__bid128_to_uint8, unsigned char, UINT8_MAX)
UNSIGNED_ALL(__bid128_to_uint16, unsigned short, UINT16_MAX)
UNSIGNED_ALL(__bid128_to_uint32, unsigned int, UINT32_MAX)
UNSIGNED_ALL(__bid128_to_uint64, unsigned long long, UINT64_MAX)

// long has its real size. libbid takes it as 32 bits on 64-bit ARM (LIBBID_QUIRKS.md D3).

// The rint functions treat an unknown rounding code as toward zero.
static Round rintRound(_IDEC_round rnd) {
    return (rnd < 5) ? shim_round(rnd) : ROUND_TOWARD_ZERO;
}

long __bid128_lrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
long long __bid128_llrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
long __bid128_lround(BID_UINT128 x, _IDEC_flags *pfpsf);
long long __bid128_llround(BID_UINT128 x, _IDEC_flags *pfpsf);

long __bid128_lrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return (long)toSigned(x, rintRound(rnd_mode), true, LONG_MIN, LONG_MAX, pfpsf);
}

long long __bid128_llrint(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return toSigned(x, rintRound(rnd_mode), true, INT64_MIN, INT64_MAX, pfpsf);
}

long __bid128_lround(BID_UINT128 x, _IDEC_flags *pfpsf) {
    return (long)toSigned(x, ROUND_TIES_TO_AWAY, false, LONG_MIN, LONG_MAX, pfpsf);
}

long long __bid128_llround(BID_UINT128 x, _IDEC_flags *pfpsf) {
    return toSigned(x, ROUND_TIES_TO_AWAY, false, INT64_MIN, INT64_MAX, pfpsf);
}
