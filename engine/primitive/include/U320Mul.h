// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U320MUL_H
#define DECIMAL128C_PRIMITIVE_U320MUL_H

#include <stdint.h>

#include "Compiler.h"        // PRIM_ALWAYS_INLINE
#include "Native128.h"       // DECIMAL128_NATIVE_UINT128, umulFull_64_64x64, addCarry64
#include "PrimitiveTables.h" // pow10_128_dw*, pow10_256_dw*, pow10_320_dw*
#include "U320.h"
#include "Verify.h"

// U320 multiplies for the D48 domain. In every port but Zig, each product is written
// out as 64x64 -> 128 limb products in comba (column) order into an accumulator wide
// enough that a column sum never loses a carry -- the shape of mul512_256x256
// (DivPow10RecipMul256).
//
// In C: header-only, so the kernels inline them. Two backends for the comba accumulator
// (Native128.h): native keeps the low 128 bits in unsigned __int128; synth (MSVC) keeps
// three 64-bit words and forms each product with the umulFull / addCarry64 leaves. The
// operand-scanning mulTrunc_320 goes through the umulFull leaf, which is the native
// product on Clang/GCC and _umul128 on MSVC, so it needs one body.

// The full 640-bit product of two U320s, as (lo, hi) halves.
typedef struct {
    U320 lo;
    U320 hi;
} U640;

#if DECIMAL128_NATIVE_UINT128
#define U320MUL_ACC_DECL \
    unsigned __int128 accLo = 0; \
    uint64_t accHi = 0
#define U320MUL_MAC(a, b)                                                 \
    do {                                                                  \
        unsigned __int128 prod_ = (unsigned __int128)(a) * (uint64_t)(b); \
        unsigned __int128 s_ = accLo + prod_;                             \
        if (s_ < accLo) {                                                 \
            accHi++;                                                      \
        }                                                                 \
        accLo = s_;                                                       \
    } while (0)
#define U320MUL_EMIT(out)                                          \
    do {                                                           \
        (out) = (uint64_t)accLo;                                   \
        accLo = (accLo >> 64) | ((unsigned __int128)accHi << 64);  \
        accHi = 0;                                                 \
    } while (0)
#define U320MUL_LAST() ((uint64_t)accLo)
#else
// (accHi : accLo1 : accLo0) is a 192-bit column accumulator.
#define U320MUL_ACC_DECL \
    uint64_t accLo0 = 0, accLo1 = 0, accHi = 0
#define U320MUL_MAC(a, b)                                     \
    do {                                                      \
        uint64_t ph_;                                         \
        uint64_t pl_ = umulFull_64_64x64((a), (b), &ph_);     \
        uint64_t c1_ = addCarry64(0, accLo0, pl_, &accLo0);   \
        uint64_t c2_ = addCarry64(c1_, accLo1, ph_, &accLo1); \
        accHi += c2_;                                         \
    } while (0)
#define U320MUL_EMIT(out) \
    do {                  \
        (out) = accLo0;   \
        accLo0 = accLo1;  \
        accLo1 = accHi;   \
        accHi = 0;        \
    } while (0)
#define U320MUL_LAST() (accLo0)
#endif

PRIM_ALWAYS_INLINE U320 mulTrunc_320(U320 x, const uint64_t m[5], int mLen);

// x * y for two D48 coefficients (each < 2^160, so the product is < 2^320): the
// 3x3 comba, nine limb products.
static inline U320 mul_320_192x192(U192 x, U192 y) {
    uint64_t a0 = (uint64_t)x.dw0, a1 = (uint64_t)x.dw1, a2 = (uint64_t)x.dw2;
    uint64_t b0 = (uint64_t)y.dw0, b1 = (uint64_t)y.dw1, b2 = (uint64_t)y.dw2;
    uint64_t r0, r1, r2, r3, r4;
    U320MUL_ACC_DECL;
    U320MUL_MAC(a0, b0); U320MUL_EMIT(r0);
    U320MUL_MAC(a0, b1); U320MUL_MAC(a1, b0); U320MUL_EMIT(r1);
    U320MUL_MAC(a0, b2); U320MUL_MAC(a1, b1); U320MUL_MAC(a2, b0); U320MUL_EMIT(r2);
    U320MUL_MAC(a1, b2); U320MUL_MAC(a2, b1); U320MUL_EMIT(r3);
    U320MUL_MAC(a2, b2); U320MUL_EMIT(r4);
    verify("mul_320_192x192 overflow", U320MUL_LAST() == 0);
    U320 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3, .dw4 = (int64_t)r4};
    return r;
}

// The full 640-bit product x * y as (lo, hi) halves: the 5x5 comba, 25 limb
// products. The recipmul divPow10 kernel's reciprocal multiply.
static inline U640 mulWide_640_320x320(U320 x, U320 y) {
    uint64_t a0 = (uint64_t)x.dw0, a1 = (uint64_t)x.dw1, a2 = (uint64_t)x.dw2;
    uint64_t a3 = (uint64_t)x.dw3, a4 = (uint64_t)x.dw4;
    uint64_t b0 = (uint64_t)y.dw0, b1 = (uint64_t)y.dw1, b2 = (uint64_t)y.dw2;
    uint64_t b3 = (uint64_t)y.dw3, b4 = (uint64_t)y.dw4;
    uint64_t r0, r1, r2, r3, r4, r5, r6, r7, r8, r9;
    U320MUL_ACC_DECL;
    U320MUL_MAC(a0, b0); U320MUL_EMIT(r0);
    U320MUL_MAC(a0, b1); U320MUL_MAC(a1, b0); U320MUL_EMIT(r1);
    U320MUL_MAC(a0, b2); U320MUL_MAC(a1, b1); U320MUL_MAC(a2, b0); U320MUL_EMIT(r2);
    U320MUL_MAC(a0, b3); U320MUL_MAC(a1, b2); U320MUL_MAC(a2, b1); U320MUL_MAC(a3, b0); U320MUL_EMIT(r3);
    U320MUL_MAC(a0, b4); U320MUL_MAC(a1, b3); U320MUL_MAC(a2, b2); U320MUL_MAC(a3, b1); U320MUL_MAC(a4, b0);
    U320MUL_EMIT(r4);
    U320MUL_MAC(a1, b4); U320MUL_MAC(a2, b3); U320MUL_MAC(a3, b2); U320MUL_MAC(a4, b1); U320MUL_EMIT(r5);
    U320MUL_MAC(a2, b4); U320MUL_MAC(a3, b3); U320MUL_MAC(a4, b2); U320MUL_EMIT(r6);
    U320MUL_MAC(a3, b4); U320MUL_MAC(a4, b3); U320MUL_EMIT(r7);
    U320MUL_MAC(a4, b4); U320MUL_EMIT(r8);
    r9 = U320MUL_LAST();
    U640 p = {
        .lo = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3, .dw4 = (int64_t)r4},
        .hi = {.dw0 = (int64_t)r5, .dw1 = (int64_t)r6, .dw2 = (int64_t)r7, .dw3 = (int64_t)r8, .dw4 = (int64_t)r9}};
    return p;
}

// x * 10^k, 0 <= k <= 96; the product must fit 320 bits.
//
// 10^k is read at its own width, never built as a five-limb value: 1 limb for
// k <= 19 (10^19 < 2^64), 2 for k <= 38 (region A), 3 for k <= 57 (10^57 <
// 2^192; region B's top dword is zero), 4 for k <= 77 (region B), 5 for
// 78..96 (region C). Only x's nonzero limbs take part, so a three-limb D48
// coefficient times 10^k (k <= 19) costs three limb products, not fifteen.
// Region B's zero low dword for k >= 64 is part of the value (2^64 divides
// 10^k), not padding, and is not special-cased.
static inline U320 mulPow10_320(U320 x, int k) {
    verify("", (k >= 0) && (k <= 96));
    if (k == 0) { return x; }
    uint64_t m[5] = {0, 0, 0, 0, 0};
    int mLen;
    if (k <= 38) {
        m[0] = (uint64_t)pow10_128_dw0(k);
        m[1] = (uint64_t)pow10_128_dw1(k);
        mLen = (k <= 19) ? 1 : 2;
    } else if (k <= 77) {
        int i = k - 39;
        m[0] = (uint64_t)pow10_256_dw0(i);
        m[1] = (uint64_t)pow10_256_dw1(i);
        m[2] = (uint64_t)pow10_256_dw2(i);
        m[3] = (uint64_t)pow10_256_dw3(i);
        mLen = (k <= 57) ? 3 : 4;
    } else {
        int i = k - 78;
        m[0] = (uint64_t)pow10_320_dw0(i);
        m[1] = (uint64_t)pow10_320_dw1(i);
        m[2] = (uint64_t)pow10_320_dw2(i);
        m[3] = (uint64_t)pow10_320_dw3(i);
        m[4] = (uint64_t)pow10_320_dw4(i);
        mLen = 5;
    }
    return mulTrunc_320(x, m, mLen);
}

#undef U320MUL_ACC_DECL
#undef U320MUL_MAC
#undef U320MUL_EMIT
#undef U320MUL_LAST

// x * m for an mLen-limb m, the product known to fit 320 bits: operand-scanning
// schoolbook over x's nonzero limbs and m's limbs only.
PRIM_ALWAYS_INLINE U320 mulTrunc_320(U320 x, const uint64_t m[5], int mLen) {
    uint64_t a[5] = {(uint64_t)x.dw0, (uint64_t)x.dw1, (uint64_t)x.dw2, (uint64_t)x.dw3, (uint64_t)x.dw4};
    int xLen = limbLen_320(x);
    verify("mulPow10_320 overflow", (xLen == 0) || (xLen + mLen <= 6));
    uint64_t r[5] = {0, 0, 0, 0, 0};
    int i = 0;
    while (i < xLen) {
        uint64_t carry = 0;
        int j = 0;
        while ((j < mLen) && (i + j < 5)) {
            uint64_t ph;
            uint64_t pl = umulFull_64_64x64(a[i], m[j], &ph);
            uint64_t s1 = pl + r[i + j];
            uint64_t o1 = s1 < pl;
            uint64_t s2 = s1 + carry;
            uint64_t o2 = s2 < s1;
            r[i + j] = s2;
            carry = ph + o1 + o2;
            j += 1;
        }
        if (i + mLen < 5) {
            r[i + mLen] = carry;
        } else {
            verify("mulPow10_320 overflow", carry == 0);
        }
        i += 1;
    }
    U320 out = {.dw0 = (int64_t)r[0], .dw1 = (int64_t)r[1], .dw2 = (int64_t)r[2], .dw3 = (int64_t)r[3],
                .dw4 = (int64_t)r[4]};
    return out;
}

// x * y for a one-limb y; the product must fit 320 bits (exp's range reduction
// n * ln10).
static inline U320 mul_320_320x64(U320 x, int64_t y) {
    uint64_t m[5] = {(uint64_t)y, 0, 0, 0, 0};
    return mulTrunc_320(x, m, (y == 0) ? 0 : 1);
}

#endif
