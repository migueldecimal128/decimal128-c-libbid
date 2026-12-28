// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U256_H
#define DECIMAL128C_PRIMITIVE_U256_H

// U256 -- a pure 256-bit arithmetic magnitude (PrimitiveLayer.md Section 4.2): four
// signed int64_t dwords, dw0 least significant (D23/D28). The field list (names, types,
// order) is the uniform cross-platform surface.
//
// In C: the native backend works on the two 128-bit halves (lo = dw0,dw1; hi = dw2,dw3)
// via unsigned __int128 (PrimitiveLayer.md Section 8.2); the synth backend works on the
// four dwords directly.

#include <stdint.h>

#include "U128.h" // u128_pack, DECIMAL128_NATIVE_UINT128
#include "Verify.h"

typedef struct {
    int64_t dw0;
    int64_t dw1;
    int64_t dw2;
    int64_t dw3;
} U256;

#if defined(__SIZEOF_INT128__)
// Build a U256 from its two native 128-bit halves. Defined whenever the compiler
// has __int128 (the native backend's convenience); the synth backend builds the
// U256 from dwords directly.
static inline U256 u256_from_halves(unsigned __int128 lo, unsigned __int128 hi) {
    U256 r = {
        .dw0 = (int64_t)(uint64_t)lo,
        .dw1 = (int64_t)(uint64_t)(lo >> 64),
        .dw2 = (int64_t)(uint64_t)hi,
        .dw3 = (int64_t)(uint64_t)(hi >> 64)};
    return r;
}
#endif

// -1/0/+1 unsigned 256-bit compare over the two 128-bit halves (hi first).
// Swift Core reaches this through the native U256 `<`/`==`; the limb form is
// the seam the C/JVM cores need (the cross-language uniform surface).
static inline int cmp_int_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                  int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 xHi = u128_pack(xDw2, xDw3);
    unsigned __int128 yHi = u128_pack(yDw2, yDw3);
    if (xHi != yHi) {
        return (xHi < yHi) ? -1 : 1;
    }
    unsigned __int128 xLo = u128_pack(xDw0, xDw1);
    unsigned __int128 yLo = u128_pack(yDw0, yDw1);
    return (xLo < yLo) ? -1 : (xLo == yLo) ? 0 : 1;
#else
    uint64_t xh1 = (uint64_t)xDw3, yh1 = (uint64_t)yDw3;
    if (xh1 != yh1) {
        return (xh1 < yh1) ? -1 : 1;
    }
    uint64_t xh0 = (uint64_t)xDw2, yh0 = (uint64_t)yDw2;
    if (xh0 != yh0) {
        return (xh0 < yh0) ? -1 : 1;
    }
    uint64_t xl1 = (uint64_t)xDw1, yl1 = (uint64_t)yDw1;
    if (xl1 != yl1) {
        return (xl1 < yl1) ? -1 : 1;
    }
    uint64_t xl0 = (uint64_t)xDw0, yl0 = (uint64_t)yDw0;
    return (xl0 < yl0) ? -1 : (xl0 == yl0) ? 0 : 1;
#endif
}

// The U256 shift family (PrimitiveLayer.md Section 4.2). The native backend
// works on the two 128-bit halves (lo = dw0,dw1; hi = dw2,dw3) via `unsigned
// __int128`; the synth backend (MSVC) funnels across the four dwords. There is
// no native 256-bit type either way. Logical (unsigned) shifts throughout.

// Returns `x` shifted left by exactly 1 bit.
static inline U256 shl1_256_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo = u128_pack(xDw0, xDw1);
    unsigned __int128 hi = u128_pack(xDw2, xDw3);
    return u256_from_halves(lo << 1, (hi << 1) | (lo >> 127));
#else
    uint64_t d0 = (uint64_t)xDw0, d1 = (uint64_t)xDw1, d2 = (uint64_t)xDw2, d3 = (uint64_t)xDw3;
    U256 r = {.dw0 = (int64_t)(d0 << 1),
              .dw1 = (int64_t)((d1 << 1) | (d0 >> 63)),
              .dw2 = (int64_t)((d2 << 1) | (d1 >> 63)),
              .dw3 = (int64_t)((d3 << 1) | (d2 >> 63))};
    return r;
#endif
}

// Returns `x` shifted right by exactly 1 bit.
// The bottom bit of `hi` flows into the top bit of the new `lo`.
static inline U256 shr1_256_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo = u128_pack(xDw0, xDw1);
    unsigned __int128 hi = u128_pack(xDw2, xDw3);
    return u256_from_halves((lo >> 1) | (hi << 127), hi >> 1);
#else
    uint64_t d0 = (uint64_t)xDw0, d1 = (uint64_t)xDw1, d2 = (uint64_t)xDw2, d3 = (uint64_t)xDw3;
    U256 r = {.dw0 = (int64_t)((d0 >> 1) | (d1 << 63)),
              .dw1 = (int64_t)((d1 >> 1) | (d2 << 63)),
              .dw2 = (int64_t)((d2 >> 1) | (d3 << 63)),
              .dw3 = (int64_t)(d3 >> 1)};
    return r;
#endif
}

// Returns `x` shifted right by `n` bits; `n` in `0..<256`.
static inline U256 shr_256_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int n) {
    verify("", n >= 0 && n < 256);
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo = u128_pack(xDw0, xDw1);
    unsigned __int128 hi = u128_pack(xDw2, xDw3);
    if (n == 0) {
        return u256_from_halves(lo, hi);
    }
    if (n < 128) {
        // 128 - n is in 1..127 here, so neither shift hits the 128-bit UB edge.
        return u256_from_halves((lo >> n) | (hi << (128 - n)), hi >> n);
    }
    // 128 <= n < 256: result fits in the low half.
    return u256_from_halves(hi >> (n - 128), 0);
#else
    // Limb + bit decomposition; the bitShift==0 guard avoids the <<64 UB edge.
    uint64_t src[4] = {(uint64_t)xDw0, (uint64_t)xDw1, (uint64_t)xDw2, (uint64_t)xDw3};
    uint64_t out[4] = {0, 0, 0, 0};
    int limbShift = n >> 6;
    int bitShift = n & 63;
    int i = 0;
    while ((i + limbShift) < 4) {
        uint64_t part = src[i + limbShift] >> bitShift;
        if ((bitShift != 0) && ((i + limbShift + 1) < 4)) {
            part |= src[i + limbShift + 1] << (64 - bitShift);
        }
        out[i] = part;
        i += 1;
    }
    U256 r = {.dw0 = (int64_t)out[0], .dw1 = (int64_t)out[1],
              .dw2 = (int64_t)out[2], .dw3 = (int64_t)out[3]};
    return r;
#endif
}

#endif
