// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHSUB_H
#define DECIMAL128C_CORE_D128ARITHSUB_H

#include <stddef.h> // NULL

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Context.h"
#include "D128.h"
#include "Round.h"
#include "U256AddSub.h"  // subAbs_d128swap_128x128

// IEEE 754 subtract. Subtraction is add-with-negated-y after its own aligned fast
// path: `d128_subtract_rnd_ctxnull` is the general body under the `_tte`, `_rnd` and
// `_ctx` forms. The aligned magnitude-add subcase delegates to add's
// `addFnzFnz_rnd_ctxnull`; the unaligned magnitude-subtract kernel
// `subMagUnalignedFnzFnz_rnd_ctxnull` lives here, and add's unlike-sign path reaches it
// too.

// Cold path: NaN, non-finite, zero, and general (unaligned / equal-magnitude)
// cases.
D128 d128_subtract_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
// The round-05up route for subtract (Round05Up.h): toward zero, then fix the last digit.
D128 d128_subtract05Up_ctxnull(D128 x, D128 y, Context *ctxnull);

D128 subMagUnalignedFnzFnz_rnd_ctxnull(bool zSign, D128 m, D128 s, Round rounding,
                                       Context *ctxnull);

PRIM_ALWAYS_INLINE D128 d128_subtract_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);

// The ties-to-even subtract past its first path: the word paths, in a frameless leaf
// (D128ArithSub.c, the body in AddSubTte.h; GoUbdKernelGapWorkOrder.md L4, L5).
// Everything else goes on to d128_subtract_rest_tte.
D128 d128_subtract_slow_tte(D128 x, D128 y, Context *ctxnull);

// The ties-to-even subtract past its word paths, in one frame (D128ArithSub.c, the
// body in AddSubTte.h).
D128 d128_subtract_rest_tte(D128 x, D128 y, Context *ctxnull);

// The ties-to-even subtract without a context: d128_add_tte with y's sign flipped
// (x - y = x + (-y)). One exponent, opposite signs, coefficients of one word: the
// sum of the magnitudes and its carry into x's high word, inline in the caller.
// Everything else goes to d128_subtract_slow_tte.
PRIM_ALWAYS_INLINE D128 d128_subtract_tte_ctxnull(D128 x, D128 y, Context *ctxnull) {
    uint64_t xh = (uint64_t)x.ubdHi64;
    if (((xh ^ (uint64_t)y.ubdHi64 ^ ((uint64_t)1 << 49)) | (xh << 15)) == 0) {
        uint64_t lo = (uint64_t)x.ubdLo64 + (uint64_t)y.ubdLo64;
        uint64_t hi = xh + (lo < (uint64_t)x.ubdLo64);
        return d128_make((int64_t)lo, (int64_t)hi);
    }
    return d128_subtract_slow_tte(x, y, ctxnull);
}

PRIM_ALWAYS_INLINE D128 d128_subtract_tte(D128 x, D128 y) { return d128_subtract_tte_ctxnull(x, y, NULL); }

PRIM_ALWAYS_INLINE D128 d128_subtract_rnd(D128 x, D128 y, Round rnd) {
    return d128_subtract_rnd_ctxnull(x, y, rnd, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_subtract_ctx(D128 x, D128 y, Context *ctx) {
    if (ctx->round == ROUND_TIES_TO_EVEN) {
        return d128_subtract_tte_ctxnull(x, y, ctx);
    }
    return d128_subtract_rnd_ctxnull(x, y, ctx->round, ctx);
}

// Fast entry: same sign and exponent, and both coefficients below 2^64 (an
// effective subtraction), returns directly unless the difference is zero. A
// zero difference, and every other case, tail-calls the out-of-line
// d128_subtract_slow_rnd_ctxnull.
PRIM_ALWAYS_INLINE D128 d128_subtract_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // Add's one-test guard: same qExp, same sign, no coefficient bits in
    // either high word. A borrow means |y| > |x|: the difference is negated
    // by the borrow mask and the sign flipped. A zero difference goes to the
    // slow entry, since its sign depends on the rounding direction.
    uint64_t xh = (uint64_t)x.ubdHi64;
    uint64_t gate = (xh ^ (uint64_t)y.ubdHi64) | (xh << 15);
    if (gate == 0) {
        uint64_t xl = (uint64_t)x.ubdLo64;
        uint64_t yl = (uint64_t)y.ubdLo64;
        uint64_t d = xl - yl;
        if (d != 0) {
            uint64_t m = (uint64_t)0 - (uint64_t)(xl < yl); // all ones on a borrow
            uint64_t lo = (d ^ m) - m;
            uint64_t hi = xh ^ (m & ((uint64_t)1 << 49));
            return d128_make((int64_t)lo, (int64_t)hi);
        }
    }
    if (rounding == ROUND_05_UP) {
        // Checked here, not in the slow entry, so that entry stays as it was.
        return d128_subtract05Up_ctxnull(x, y, ctxnull);
    }
    return d128_subtract_slow_rnd_ctxnull(x, y, rounding, ctxnull);
}

#endif
