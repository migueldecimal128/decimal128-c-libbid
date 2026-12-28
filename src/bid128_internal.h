// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_INTERNAL_H
#define DECIMAL128_C_LIBBID_INTERNAL_H

// libbid's types, and the translations of rounding codes and flags for the engine.
// The functions here take their arguments by value and are named d128bid_*. entry.c
// wraps them as the library's __bid128_* functions, in the configuration being built;
// in configuration 000 they are those functions (direct_names.h).
//
// The words of a BID_UINT128 are read as w[BID_HIGH_128W] and w[BID_LOW_128W], and
// written with BID128_INIT_LOW_HIGH, never as w[0] and w[1]: libbid's BID_BIG_ENDIAN
// (CMake's LIBBID_BIG_ENDIAN) decides which is which.

#include <stdint.h>

#include <stdbool.h>

#include "Round.h"

// entry.c includes libbid's headers, which have the same types.
#ifndef _BID_FUNCTIONS_H
typedef struct __attribute__((aligned(16))) {
    unsigned long long w[2];
} BID_UINT128;

typedef unsigned int _IDEC_round;
typedef unsigned int _IDEC_flags;

// The elements of w that hold the high and the low 64 bits, as in libbid's bid_conf.h.
// CMake sets BID_BIG_ENDIAN from LIBBID_BIG_ENDIAN.
#if BID_BIG_ENDIAN
#define BID_HIGH_128W 0
#define BID_LOW_128W 1
#else
#define BID_HIGH_128W 1
#define BID_LOW_128W 0
#endif
#endif

// A BID_UINT128 initializer from its low and high 64 bits, in either word order.
#if BID_BIG_ENDIAN
#define BID128_INIT_LOW_HIGH(lo, hi) {{(hi), (lo)}}
#else
#define BID128_INIT_LOW_HIGH(lo, hi) {{(lo), (hi)}}
#endif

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

#endif
