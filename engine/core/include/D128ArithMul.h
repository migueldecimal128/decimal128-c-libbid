// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHMUL_H
#define DECIMAL128C_CORE_D128ARITHMUL_H

#include <stddef.h> // NULL

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754 multiply and square. `d128_multiply_rnd_ctxnull` is the general body; the
// `_rnd` and `_ctx` forms are thin specializations of it (rounding/ctx folded in). The
// bare `_tte` multiply has its own compact entry and one-frame wide path (D128ArithMul.c); `d128_square_tte`
// is the general body at ties to even. Fast/slow split (as in add): the fast entry carries the cheap 64x64
// compact-product guard inline and tail-calls the slow entry
// `d128_multiply_slow_rnd_ctxnull` for every other case. The slow entry does the full
// 128x128->256 product (with its own fits-in-112 early-out before finalize), plus the
// FNZ and non-finite cases. Square's fast entry carries an x^2-specialized guard and
// tail-calls the same slow entry.

// Cold path: wide 128x128->256 product (with its own fits-in-112 early-out
// before finalize), plus the FNZ and non-finite cases. Also called by square's
// fast entry.
D128 d128_multiply_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
// The round-05up route for multiply (Round05Up.h): toward zero, then fix the last digit.
D128 d128_multiply05Up_ctxnull(D128 x, D128 y, Context *ctxnull);

PRIM_ALWAYS_INLINE D128 d128_multiply_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
PRIM_ALWAYS_INLINE D128 d128_square_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull);

// The ties-to-even wide product, in one frame (D128ArithMul.c): the 128x128 product
// rounded by half of 10^j and one reciprocal division (GoUbdKernelGapWorkOrder.md L1).
D128 d128_multiply_slow_tte(D128 x, D128 y, Context *ctxnull);

// The ties-to-even multiply without a context. The compact product (both
// coefficients one word, the 64x64 product below 2^112, the exponent sum in
// [-4096, 4095]) is three tests folded into one, without a branch, with the sign
// XORed in place; everything else goes to d128_multiply_slow_tte. Go writes both into
// one frame; C keeps the compact product inline in the caller, as its other fast
// entries do (one frame out of line cost the compact band 0.5 ns, P-gen mul CP
// 1.51 -> 2.02 ns).
PRIM_ALWAYS_INLINE D128 d128_multiply_tte_ctxnull(D128 x, D128 y, Context *ctxnull) {
    U128 prod = mul_128_64x64(x.ubdLo64, y.ubdLo64);
    int prodQExp = d128_qExp(x) + d128_qExp(y);
    if (((((uint64_t)x.ubdHi64 | (uint64_t)y.ubdHi64) << 15) | ((uint64_t)prod.dw1 >> 48)
         | ((uint64_t)(int64_t)(prodQExp + 4096) >> 13)) == 0) {
        // The sign is the XOR of the operands' sign bits (bit 49), taken in place.
        return d128_make(prod.dw0, (int64_t)((uint64_t)(int64_t)prodQExp << 50)
                                       | ((x.ubdHi64 ^ y.ubdHi64) & (INT64_C(1) << 49)) | prod.dw1);
    }
    return d128_multiply_slow_tte(x, y, ctxnull);
}

PRIM_ALWAYS_INLINE D128 d128_multiply_tte(D128 x, D128 y) { return d128_multiply_tte_ctxnull(x, y, NULL); }

PRIM_ALWAYS_INLINE D128 d128_multiply_rnd(D128 x, D128 y, Round rnd) {
    return d128_multiply_rnd_ctxnull(x, y, rnd, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_multiply_ctx(D128 x, D128 y, Context *ctx) {
    if (ctx->round == ROUND_TIES_TO_EVEN) {
        return d128_multiply_tte_ctxnull(x, y, ctx);
    }
    return d128_multiply_rnd_ctxnull(x, y, ctx->round, ctx);
}

// Fast entry: both coefficients fit in 64 bits, the exponent sum is in range,
// and the 64*64 product fits in 112 bits (a canonical coefficient): returns
// directly, no rounding, no flags. Every other case tail-calls the out-of-line
// d128_multiply_slow_rnd_ctxnull.
PRIM_ALWAYS_INLINE D128 d128_multiply_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // ubdHi64 is [ qExp:14 | sign:1 | coeffHi:49 ]; a 15-bit left shift drops
    // sign+qExp, so the OR is zero iff both coeffHi49 fields are zero (both
    // coefficients fit in 64 bits) -- no per-operand mask needed. Shift as
    // unsigned: a signed left shift into the sign bit is UB.
    uint64_t allHiBits = ((uint64_t)x.ubdHi64 | (uint64_t)y.ubdHi64) << 15;
    int prodQExp = d128_qExp(x) + d128_qExp(y);
    if (allHiBits == 0 && prodQExp >= -6176 && prodQExp <= 6111) {
        bool prodSignFlag = d128_signFlag(x) != d128_signFlag(y);
        U128 prod = mul_128_64x64(x.ubdLo64, y.ubdLo64);
        if (ushr_64_64(prod.dw1, 48) == 0) {
            return d128_fromSignQExpCoeff(prodSignFlag, prodQExp, prod);
        }
    }
    if (rounding == ROUND_05_UP) {
        // Checked here, not in the slow entry, so that entry stays as it was.
        return d128_multiply05Up_ctxnull(x, y, ctxnull);
    }
    return d128_multiply_slow_rnd_ctxnull(x, y, rounding, ctxnull);
}

PRIM_ALWAYS_INLINE D128 d128_square_tte(D128 x) {
    return d128_square_rnd_ctxnull(x, ROUND_TIES_TO_EVEN, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_square_rnd(D128 x, Round rnd) {
    return d128_square_rnd_ctxnull(x, rnd, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_square_ctx(D128 x, Context *ctx) {
    return d128_square_rnd_ctxnull(x, ctx->round, ctx);
}

// Square: x*x. The fast entry carries a square-specialized compact guard (one
// operand to check; the sign is always non-negative) and tail-calls the
// multiply slow entry for everything else.
PRIM_ALWAYS_INLINE D128 d128_square_rnd_ctxnull(D128 x, Round rounding, Context *ctxnull) {
    // See d128_multiply_rnd_ctxnull: the 15-bit left shift drops sign+qExp, so
    // this is zero iff x's coeffHi49 is zero (x fits in 64 bits).
    uint64_t allHiBits = (uint64_t)x.ubdHi64 << 15;
    int xQ = d128_qExp(x);
    int prodQExp = xQ + xQ;
    if (allHiBits == 0 && prodQExp >= -6176 && prodQExp <= 6111) {
        U128 prod = mul_128_64x64(x.ubdLo64, x.ubdLo64);
        if (ushr_64_64(prod.dw1, 48) == 0) {
            return d128_fromSignQExpCoeff(false, prodQExp, prod); // a square is always non-negative
        }
    }
    if (rounding == ROUND_05_UP) {
        // Checked here, not in the slow entry, so that entry stays as it was.
        return d128_multiply05Up_ctxnull(x, x, ctxnull);
    }
    return d128_multiply_slow_rnd_ctxnull(x, x, rounding, ctxnull);
}

#endif
