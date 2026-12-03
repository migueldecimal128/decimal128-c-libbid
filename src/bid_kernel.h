// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_KERNEL_H
#define DECIMAL128_C_LIBBID_KERNEL_H

// For the kernels that work on the stored BID words, with no conversion: the sign is
// bit 63 of the high word, the biased exponent is bits 49 to 62, and the coefficient's
// high 49 bits are below. The design is csharp-bid's.

#include "bid128_internal.h"

#include "Compiler.h"
#include "FinalizeTte.h"

#define BID_SIGN INT64_MIN
#define BID_HI49 ((UINT64_C(1) << 49) - 1)
#define BID_EXP_MASK (INT64_C(0x3FFF) << 49)
#define BID_INEXACT 0x20u

PRIM_ALWAYS_INLINE BID_UINT128 bid_make(int64_t lo, int64_t hi) {
    BID_UINT128 r = {{(uint64_t)lo, (uint64_t)hi}};
    return r;
}

// 1 when bits 61 and 62 are both set (infinity, NaN, and the large-coefficient form,
// which is never canonical), and 0 otherwise.
PRIM_ALWAYS_INLINE uint64_t bid_special(uint64_t hi) { return ((hi & (hi << 1)) >> 62) & 1; }

// Whether x is finite and canonical. The kernels take nothing else.
PRIM_ALWAYS_INLINE bool bid_admit(BID_UINT128 x) {
    uint64_t c1 = x.w[1] & BID_HI49;
    return (bid_special(x.w[1]) == 0) && ((c1 < p10hi(34)) || ((c1 == p10hi(34)) && (x.w[0] < p10lo(34))));
}

// The unbiased exponent of a finite x.
PRIM_ALWAYS_INLINE int bid_qExp(BID_UINT128 x) { return (int)((x.w[1] >> 49) & 0x3fff) - 6176; }

// A function for what a kernel does not take: the engine's operation, with conversion.
#define BID_GENERAL2(name, op)                                                                                  \
    static PRIM_NOINLINE BID_UINT128 name(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { \
        Flags flags = flags_make();                                                                             \
        Context ctx = context_make(shim_round(rnd_mode), &flags);                                               \
        D128 r = op(shim_decode(x), shim_decode(y), &ctx);                                                      \
        *pfpsf |= shim_flags(flags);                                                                            \
        return shim_encode(r);                                                                                  \
    }

#endif
