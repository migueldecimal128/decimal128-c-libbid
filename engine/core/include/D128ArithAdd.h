// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128ARITHADD_H
#define DECIMAL128C_CORE_D128ARITHADD_H

#include <stddef.h> // NULL

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Context.h"
#include "D128.h"
#include "Round.h"

// IEEE 754 add. `d128_add_rnd_ctxnull` is the general body; the `_tte` (bare), `_rnd`,
// and `_ctx` forms are thin specializations of it (rounding/ctx folded in). Its fast
// entry returns directly, with no rounding and no flags, for the same sign, the same
// exponent and coefficients that each fit in 64 bits; every other case tail-calls
// the out-of-line `d128_add_slow_rnd_ctxnull`. Subtract reaches the shared
// `addFnzFnz_rnd_ctxnull` for its aligned magnitude-add subcase.

// Cold path: non-finite, zero, and general (aligned/unaligned Fnz+Fnz) cases.
D128 d128_add_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);
// The round-05up route for add (Round05Up.h): toward zero, then fix the last digit.
D128 d128_add05Up_ctxnull(D128 x, D128 y, Context *ctxnull);

PRIM_ALWAYS_INLINE D128 d128_add_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);

// The ties-to-even add past its first path: the word paths, in a frameless leaf
// (D128ArithAdd.c, the body in AddSubTte.h; GoUbdKernelGapWorkOrder.md L4, L5).
// Everything else goes on to d128_add_rest_tte.
D128 d128_add_slow_tte(D128 x, D128 y, Context *ctxnull);

// The ties-to-even add past its word paths, in one frame (D128ArithAdd.c, the body in
// AddSubTte.h).
D128 d128_add_rest_tte(D128 x, D128 y, Context *ctxnull);

// The ties-to-even add without a context. One exponent and one sign, coefficients of
// one word: the sum and its carry into x's high word, inline in the caller as C's
// other fast entries are. Everything else goes to d128_add_slow_tte. Go writes both
// into one frame.
PRIM_ALWAYS_INLINE D128 d128_add_tte_ctxnull(D128 x, D128 y, Context *ctxnull) {
    uint64_t xh = (uint64_t)x.ubdHi64;
    if (((xh ^ (uint64_t)y.ubdHi64) | (xh << 15)) == 0) {
        uint64_t lo = (uint64_t)x.ubdLo64 + (uint64_t)y.ubdLo64;
        uint64_t hi = xh + (lo < (uint64_t)x.ubdLo64);
        return d128_make((int64_t)lo, (int64_t)hi);
    }
    return d128_add_slow_tte(x, y, ctxnull);
}

PRIM_ALWAYS_INLINE D128 d128_add_tte(D128 x, D128 y) { return d128_add_tte_ctxnull(x, y, NULL); }

PRIM_ALWAYS_INLINE D128 d128_add_rnd(D128 x, D128 y, Round rnd) {
    return d128_add_rnd_ctxnull(x, y, rnd, NULL);
}

PRIM_ALWAYS_INLINE D128 d128_add_ctx(D128 x, D128 y, Context *ctx) {
    if (ctx->round == ROUND_TIES_TO_EVEN) {
        return d128_add_tte_ctxnull(x, y, ctx);
    }
    return d128_add_rnd_ctxnull(x, y, ctx->round, ctx);
}

// Fast entry: same sign and exponent, and both coefficients below 2^64,
// returns directly (no rounding, no flags). Every other case tail-calls the
// out-of-line d128_add_slow_rnd_ctxnull.
PRIM_ALWAYS_INLINE D128 d128_add_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // One test: (xh ^ yh) | xh << 15 == 0 holds exactly when the high words
    // are equal (same qExp and sign) and hold no coefficient bits, which also
    // excludes the non-finite values (their coefficient bits are set). The
    // sum is below 2^65, so canonical; its carry goes into x's high word,
    // whose qExp and sign carry through unchanged.
    uint64_t xh = (uint64_t)x.ubdHi64;
    uint64_t gate = (xh ^ (uint64_t)y.ubdHi64) | (xh << 15);
    if (gate == 0) {
        uint64_t lo = (uint64_t)x.ubdLo64 + (uint64_t)y.ubdLo64;
        uint64_t hi = xh + (lo < (uint64_t)x.ubdLo64);
        return d128_make((int64_t)lo, (int64_t)hi);
    }
    if (rounding == ROUND_05_UP) {
        // Checked here, not in the slow entry, so that entry stays as it was.
        return d128_add05Up_ctxnull(x, y, ctxnull);
    }
    return d128_add_slow_rnd_ctxnull(x, y, rounding, ctxnull);
}

// Finite-nonzero + finite-nonzero add core: nearly aligned operands are
// aligned exactly, the rest go to the unaligned kernels. Subtract delegates
// here through subtract(x, y) = add(x, negate(y)), so it is module-internal
// rather than file-private.
D128 addFnzFnz_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull);

// Lowers x's exponent toward otherExp by scaling its coefficient up into the
// free digits, exactly (the value is unchanged). Returns x unchanged when
// there is no headroom or otherExp >= qExp(x). Shared with fma.
D128 preferMinimumQExp_exact(D128 x, int otherExp);

#endif
