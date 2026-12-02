// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_INTERNAL_H
#define DECIMAL128_C_LIBBID_INTERNAL_H

// libbid's types, and the translations between libbid and the decimal128-c engine.
// The functions here take their arguments by value and are named d128bid_*. entry.c
// wraps them as the library's __bid128_* functions, in the configuration being built.
//
// Little-endian only: w[0] is the low 64 bits.

#include <stdint.h>

#include "Context.h"
#include "D128.h"
#include "D128CodecBid.h"

typedef struct __attribute__((aligned(16))) {
    unsigned long long w[2];
} BID_UINT128;

typedef unsigned int _IDEC_round;
typedef unsigned int _IDEC_flags;

static inline D128 shim_decode(BID_UINT128 x) {
    U128 bid = {.dw0 = (int64_t)x.w[0], .dw1 = (int64_t)x.w[1]};
    return d128_from_bid128(bid);
}

static inline BID_UINT128 shim_encode(D128 x) {
    U128 bid = d128_to_bid128(x);
    BID_UINT128 res = {{(uint64_t)bid.dw0, (uint64_t)bid.dw1}};
    return res;
}

// libbid's rounding codes are 0..4. Anything else is treated as ties-to-even; what
// libbid does with a bad code has not been checked.
static inline Round shim_round(_IDEC_round rnd) {
    static const signed char map[5] = {
        ROUND_TIES_TO_EVEN, ROUND_TOWARD_NEGATIVE, ROUND_TOWARD_POSITIVE,
        ROUND_TOWARD_ZERO, ROUND_TIES_TO_AWAY,
    };
    return (rnd < 5) ? map[rnd] : ROUND_TIES_TO_EVEN;
}

// libbid's bid_get_BID128 (bid128_from_string.c): rounds and packs a coefficient of at
// most 10^34 with a biased exponent in any range.
BID_UINT128 d128bid_getBid128(uint64_t sign, int expon, unsigned __int128 coeff, _IDEC_round rnd, _IDEC_flags *pfpsf);

// Engine flag bits to libbid's DEC_FE_* bits.
static inline _IDEC_flags shim_flags(Flags f) {
    _IDEC_flags r = 0;
    if (flags_isSet(&f, EXC754_INVALID_OPERATION)) r |= 0x01;
    if (flags_isSet(&f, EXC754_DIVISION_BY_ZERO)) r |= 0x04;
    if (flags_isSet(&f, EXC754_OVERFLOW)) r |= 0x08;
    if (flags_isSet(&f, EXC754_UNDERFLOW)) r |= 0x10;
    if (flags_isSet(&f, EXC754_INEXACT)) r |= 0x20;
    return r;
}

#endif
