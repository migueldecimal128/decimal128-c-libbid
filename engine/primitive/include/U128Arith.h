// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U128ARITH_H
#define DECIMAL128C_PRIMITIVE_U128ARITH_H

#include <stdbool.h>
#include <stdint.h>

#include "Diff128Swap.h"
#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + the 64-bit leaf ops
#include "U128.h"
#include "Verify.h"

// The U128 core vocabulary (PrimitiveLayer.md Section 5, D5): the uniformly named
// operations through which core code expresses all 128-bit arithmetic. The limb forms
// (xDw0, xDw1, ... -- operand-major, ascending per D23) are the uniform-API
// implementations. Arithmetic is wrapping (bit-bucket semantics), matching the native
// &+ / &- / &* expressions these calls replace in core.
//
// In C: all header-only static inline, with two backends per op (PrimitiveLayer.md
// Section 8.2): DECIMAL128_NATIVE_UINT128 picks the native unsigned __int128 body (+/-/*
// wrap mod 2^128); the #else branch synthesizes the same result from 64-bit dword pairs
// via the Native128.h leaf ops (the MSVC backend).

static inline U128 add_128_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    return u128_unpack(u128_pack(xDw0, xDw1) + u128_pack(yDw0, yDw1));
#else
    uint64_t lo, hi;
    uint64_t c = addCarry64(&lo, 0, (uint64_t)xDw0, (uint64_t)yDw0);
    addCarry64(&hi, c, (uint64_t)xDw1, (uint64_t)yDw1);
    U128 r = {.dw0 = (int64_t)lo, .dw1 = (int64_t)hi};
    return r;
#endif
}

static inline U128 sub_128_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    return u128_unpack(u128_pack(xDw0, xDw1) - u128_pack(yDw0, yDw1));
#else
    uint64_t lo, hi;
    uint64_t b = subBorrow64(&lo, 0, (uint64_t)xDw0, (uint64_t)yDw0);
    subBorrow64(&hi, b, (uint64_t)xDw1, (uint64_t)yDw1);
    U128 r = {.dw0 = (int64_t)lo, .dw1 = (int64_t)hi};
    return r;
#endif
}

static inline U128 mul_128_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    return u128_unpack(u128_pack(xDw0, xDw1) * u128_pack(yDw0, yDw1));
#else
    // Low 128 bits: full low*low product, plus the two cross terms (low 64 only).
    uint64_t hi;
    uint64_t lo = umulFull_64_64x64(&hi, (uint64_t)xDw0, (uint64_t)yDw0);
    hi += (uint64_t)xDw0 * (uint64_t)yDw1 + (uint64_t)xDw1 * (uint64_t)yDw0; // wrapping
    U128 r = {.dw0 = (int64_t)lo, .dw1 = (int64_t)hi};
    return r;
#endif
}

static inline U128 shl_128_128(int64_t xDw0, int64_t xDw1, int n) {
    verify("", n >= 0 && n < 128);
#if DECIMAL128_NATIVE_UINT128
    return u128_unpack(u128_pack(xDw0, xDw1) << n);
#else
    uint64_t lo = (uint64_t)xDw0, hi = (uint64_t)xDw1;
    uint64_t rlo, rhi;
    if (n == 0) {
        rlo = lo;
        rhi = hi;
    } else if (n < 64) {
        rhi = (hi << n) | (lo >> (64 - n));
        rlo = lo << n;
    } else { // 64..127
        rhi = lo << (n - 64);
        rlo = 0;
    }
    U128 r = {.dw0 = (int64_t)rlo, .dw1 = (int64_t)rhi};
    return r;
#endif
}

static inline U128 shr_128_128(int64_t xDw0, int64_t xDw1, int n) {
    verify("", n >= 0 && n < 128);
#if DECIMAL128_NATIVE_UINT128
    return u128_unpack(u128_pack(xDw0, xDw1) >> n); // logical: unsigned __int128
#else
    uint64_t lo = (uint64_t)xDw0, hi = (uint64_t)xDw1;
    uint64_t rlo, rhi;
    if (n == 0) {
        rlo = lo;
        rhi = hi;
    } else if (n < 64) {
        rlo = (lo >> n) | (hi << (64 - n));
        rhi = hi >> n;
    } else { // 64..127
        rlo = hi >> (n - 64);
        rhi = 0;
    }
    U128 r = {.dw0 = (int64_t)rlo, .dw1 = (int64_t)rhi};
    return r;
#endif
}

static inline U128 and_128_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
    U128 r = {.dw0 = xDw0 & yDw0, .dw1 = xDw1 & yDw1};
    return r;
}

static inline U128 or_128_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
    U128 r = {.dw0 = xDw0 | yDw0, .dw1 = xDw1 | yDw1};
    return r;
}

static inline U128 not_128_128(int64_t xDw0, int64_t xDw1) {
    U128 r = {.dw0 = ~xDw0, .dw1 = ~xDw1};
    return r;
}

// -1/0/+1 unsigned 128-bit compare: high limb first, the low limb to break a
// tie.
static inline int cmp_int_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 x = u128_pack(xDw0, xDw1);
    unsigned __int128 y = u128_pack(yDw0, yDw1);
    return (x < y) ? -1 : (x == y) ? 0 : 1;
#else
    uint64_t xh = (uint64_t)xDw1, yh = (uint64_t)yDw1;
    if (xh != yh) {
        return (xh < yh) ? -1 : 1;
    }
    uint64_t xl = (uint64_t)xDw0, yl = (uint64_t)yDw0;
    return (xl < yl) ? -1 : (xl == yl) ? 0 : 1;
#endif
}

static inline bool isZero_bool_128(int64_t xDw0, int64_t xDw1) {
    return (xDw0 | xDw1) == 0;
}

// Composes a U128 from its low and high dwords (signed dwords, read as
// unsigned).
static inline U128 fromLoHi_128_64x64(int64_t dw0, int64_t dw1) {
    U128 r = {.dw0 = dw0, .dw1 = dw1};
    return r;
}

// Full-width 64*64->128 product (PrimitiveLayer.md Section 4.2).
static inline U128 mul_128_64x64(int64_t x, int64_t y) {
#if DECIMAL128_NATIVE_UINT128
    return u128_unpack((unsigned __int128)(uint64_t)x * (uint64_t)y);
#else
    uint64_t hi;
    uint64_t lo = umulFull_64_64x64(&hi, (uint64_t)x, (uint64_t)y);
    U128 r = {.dw0 = (int64_t)lo, .dw1 = (int64_t)hi};
    return r;
#endif
}

#endif
