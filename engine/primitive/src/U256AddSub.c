// SPDX-License-Identifier: MIT
#include "U256AddSub.h"

#include <stdbool.h>

#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + addCarry64 / subBorrow64
#include "U128.h"
#include "Verify.h"

U256 add_256_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo;
    bool c = __builtin_add_overflow(u128_pack(xDw0, xDw1), u128_pack(yDw0, yDw1), &lo);
    return u256_from_halves(lo, (unsigned __int128)((c) ? 1 : 0));
#else
    uint64_t r0, r1, c;
    c = addCarry64(0, (uint64_t)xDw0, (uint64_t)yDw0, &r0);
    c = addCarry64(c, (uint64_t)xDw1, (uint64_t)yDw1, &r1);
    U256 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)c, .dw3 = 0};
    return r;
#endif
}

U256 add_256_256x64(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int64_t y) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo;
    bool c1 = __builtin_add_overflow(u128_pack(xDw0, xDw1), (unsigned __int128)(uint64_t)y, &lo);
    unsigned __int128 hi;
    bool c2 = __builtin_add_overflow(u128_pack(xDw2, xDw3), (unsigned __int128)((c1) ? 1 : 0), &hi);
    if (c2) {
        impossible("add_256_256x64 overflow");
    }
    return u256_from_halves(lo, hi);
#else
    uint64_t r0, r1, r2, r3, c;
    c = addCarry64(0, (uint64_t)xDw0, (uint64_t)y, &r0);
    c = addCarry64(c, (uint64_t)xDw1, 0, &r1);
    c = addCarry64(c, (uint64_t)xDw2, 0, &r2);
    c = addCarry64(c, (uint64_t)xDw3, 0, &r3);
    if (c) {
        impossible("add_256_256x64 overflow");
    }
    U256 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3};
    return r;
#endif
}

U256 add_256_256x128(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo;
    bool c1 = __builtin_add_overflow(u128_pack(xDw0, xDw1), u128_pack(yDw0, yDw1), &lo);
    unsigned __int128 hi;
    bool c2 = __builtin_add_overflow(u128_pack(xDw2, xDw3), (unsigned __int128)((c1) ? 1 : 0), &hi);
    if (c2) {
        impossible("add_256_256x128 overflow");
    }
    return u256_from_halves(lo, hi);
#else
    uint64_t r0, r1, r2, r3, c;
    c = addCarry64(0, (uint64_t)xDw0, (uint64_t)yDw0, &r0);
    c = addCarry64(c, (uint64_t)xDw1, (uint64_t)yDw1, &r1);
    c = addCarry64(c, (uint64_t)xDw2, 0, &r2);
    c = addCarry64(c, (uint64_t)xDw3, 0, &r3);
    if (c) {
        impossible("add_256_256x128 overflow");
    }
    U256 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3};
    return r;
#endif
}

U256 add_256_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo;
    bool c1 = __builtin_add_overflow(u128_pack(xDw0, xDw1), u128_pack(yDw0, yDw1), &lo);
    unsigned __int128 hiTmp;
    bool c2 = __builtin_add_overflow(u128_pack(xDw2, xDw3), u128_pack(yDw2, yDw3), &hiTmp);
    unsigned __int128 hi;
    bool c3 = __builtin_add_overflow(hiTmp, (unsigned __int128)((c1) ? 1 : 0), &hi);
    if (c2 || c3) {
        impossible("add_256_256x256 overflow");
    }
    return u256_from_halves(lo, hi);
#else
    uint64_t r0, r1, r2, r3, c;
    c = addCarry64(0, (uint64_t)xDw0, (uint64_t)yDw0, &r0);
    c = addCarry64(c, (uint64_t)xDw1, (uint64_t)yDw1, &r1);
    c = addCarry64(c, (uint64_t)xDw2, (uint64_t)yDw2, &r2);
    c = addCarry64(c, (uint64_t)xDw3, (uint64_t)yDw3, &r3);
    if (c) {
        impossible("add_256_256x256 overflow");
    }
    U256 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3};
    return r;
#endif
}

U256 sub_256_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo;
    bool b1 = __builtin_sub_overflow(u128_pack(xDw0, xDw1), u128_pack(yDw0, yDw1), &lo);
    unsigned __int128 hiTmp;
    bool b2 = __builtin_sub_overflow(u128_pack(xDw2, xDw3), u128_pack(yDw2, yDw3), &hiTmp);
    unsigned __int128 hi;
    bool b3 = __builtin_sub_overflow(hiTmp, (unsigned __int128)((b1) ? 1 : 0), &hi);
    if (b2 || b3) {
        impossible("sub_256_256x256 underflow");
    }
    return u256_from_halves(lo, hi);
#else
    uint64_t r0, r1, r2, r3, b;
    b = subBorrow64(0, (uint64_t)xDw0, (uint64_t)yDw0, &r0);
    b = subBorrow64(b, (uint64_t)xDw1, (uint64_t)yDw1, &r1);
    b = subBorrow64(b, (uint64_t)xDw2, (uint64_t)yDw2, &r2);
    b = subBorrow64(b, (uint64_t)xDw3, (uint64_t)yDw3, &r3);
    if (b) {
        impossible("sub_256_256x256 underflow");
    }
    U256 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3};
    return r;
#endif
}

Diff256Swap subAbs_d256swap_256x128(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                    int64_t yDw0, int64_t yDw1) {
    return subAbs_d256swap_256x256(xDw0, xDw1, xDw2, xDw3, yDw0, yDw1, 0, 0);
}

// Returns `|x - y|` and whether the operands were swapped (y > x).
// Single-pass borrow chain + branch-free conditional negate (D2).
Diff256Swap subAbs_d256swap_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                    int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 lo;
    bool b1 = __builtin_sub_overflow(u128_pack(xDw0, xDw1), u128_pack(yDw0, yDw1), &lo);
    unsigned __int128 hiTmp;
    bool b2 = __builtin_sub_overflow(u128_pack(xDw2, xDw3), u128_pack(yDw2, yDw3), &hiTmp);
    unsigned __int128 hi;
    bool b3 = __builtin_sub_overflow(hiTmp, (unsigned __int128)((b1) ? 1 : 0), &hi);

    bool swap = b2 || b3;
    unsigned __int128 mask = (swap) ? ~(unsigned __int128)0 : 0;
    unsigned __int128 newLo;
    bool c = __builtin_add_overflow(lo ^ mask, mask & 1, &newLo);
    unsigned __int128 newHi = (hi ^ mask) + (unsigned __int128)((c) ? 1 : 0);

    U256 u = u256_from_halves(newLo, newHi);
    Diff256Swap d = {
        .diffDw0 = u.dw0, .diffDw1 = u.dw1, .diffDw2 = u.dw2, .diffDw3 = u.dw3, .swap = swap};
    return d;
#else
    uint64_t d0, d1, d2, d3, b;
    b = subBorrow64(0, (uint64_t)xDw0, (uint64_t)yDw0, &d0);
    b = subBorrow64(b, (uint64_t)xDw1, (uint64_t)yDw1, &d1);
    b = subBorrow64(b, (uint64_t)xDw2, (uint64_t)yDw2, &d2);
    b = subBorrow64(b, (uint64_t)xDw3, (uint64_t)yDw3, &d3);

    bool swap = (b != 0);
    uint64_t mask = (uint64_t)0 - (uint64_t)swap; // 0 or all-ones
    // (diff ^ mask) + (mask & 1) over 256 bits: two's-complement negate when swap.
    uint64_t n0, n1, n2, n3, c;
    c = addCarry64(0, d0 ^ mask, mask & 1, &n0);
    c = addCarry64(c, d1 ^ mask, 0, &n1);
    c = addCarry64(c, d2 ^ mask, 0, &n2);
    c = addCarry64(c, d3 ^ mask, 0, &n3);
    Diff256Swap d = {.diffDw0 = (int64_t)n0, .diffDw1 = (int64_t)n1, .diffDw2 = (int64_t)n2,
                     .diffDw3 = (int64_t)n3, .swap = swap};
    return d;
#endif
}
