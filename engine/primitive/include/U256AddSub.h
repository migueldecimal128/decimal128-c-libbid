// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U256ADDSUB_H
#define DECIMAL128C_PRIMITIVE_U256ADDSUB_H

#include <stdbool.h>
#include <stdint.h>

#include "Diff128Swap.h"
#include "Diff256Swap.h"
#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + the 64-bit leaf ops
#include "U128.h"
#include "U256.h"

// The U256 add/sub/subAbs family (PrimitiveLayer.md Section 4.2), in the D9 full
// segment grammar op_result_operands. The limb forms (operand-major, ascending per D23)
// are the uniform-API implementations. Unlike the wrapping U128 vocabulary, the add/sub
// forms trap where the result must fit: overflow on add, underflow on sub.
//
// In C: two backends (PrimitiveLayer.md Section 8.2). The native bodies add/subtract the
// 128-bit halves via unsigned __int128 and __builtin_{add,sub}_overflow (the analog of
// Swift's addingReportingOverflow); the synth bodies (MSVC) run the carry/borrow chain
// across the four dwords with the Native128.h leaves.

// Returns `x + y` as a U256; cannot overflow.
U256 add_256_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1);
// Returns `x + y`, trapping on 256-bit overflow.
U256 add_256_256x64(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int64_t y);
// Returns `x + y`, trapping on 256-bit overflow.
U256 add_256_256x128(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1);
// Returns `x + y`, trapping on 256-bit overflow.
U256 add_256_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3);
// Returns `x - y`, trapping on underflow.
U256 sub_256_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3);
// Returns `|x - y|` and whether the operands were swapped (y > x).
// Single-pass borrow chain + branch-free conditional negate (D2).
Diff256Swap subAbs_d256swap_256x128(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                    int64_t yDw0, int64_t yDw1);
Diff256Swap subAbs_d256swap_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                    int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3);

// Returns `|x - y|` and whether the operands were swapped (y > x).
// Branch-free conditional negate; the borrow flag is the swap flag (D14).
static inline Diff128Swap subAbs_d128swap_128x128(int64_t xDw0, int64_t xDw1,
                                                  int64_t yDw0, int64_t yDw1) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 x = u128_pack(xDw0, xDw1);
    unsigned __int128 y = u128_pack(yDw0, yDw1);
    unsigned __int128 diff = x - y;
    bool swap = x < y;
    unsigned __int128 mask = (swap) ? ~(unsigned __int128)0 : 0;
    unsigned __int128 r = (diff ^ mask) - mask;
    U128 u = u128_unpack(r);
    Diff128Swap d = {.diffDw0 = u.dw0, .diffDw1 = u.dw1, .swap = swap};
    return d;
#else
    uint64_t dlo, dhi;
    uint64_t borrow = subBorrow64(0, (uint64_t)xDw0, (uint64_t)yDw0, &dlo);
    borrow = subBorrow64(borrow, (uint64_t)xDw1, (uint64_t)yDw1, &dhi);
    bool swap = (borrow != 0);
    // (diff ^ mask) - mask over 128 bits, mask = swap ? all-ones : 0.
    uint64_t mask = (uint64_t)0 - (uint64_t)swap;
    uint64_t rlo, rhi;
    uint64_t b = subBorrow64(0, dlo ^ mask, mask, &rlo);
    subBorrow64(b, dhi ^ mask, mask, &rhi);
    Diff128Swap d = {.diffDw0 = (int64_t)rlo, .diffDw1 = (int64_t)rhi, .swap = swap};
    return d;
#endif
}

#endif
