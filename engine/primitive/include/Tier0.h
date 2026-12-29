// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_TIER0_H
#define DECIMAL128C_PRIMITIVE_TIER0_H

#include <stdint.h>

#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + umulFull leaf
#include "Verify.h"

// Tier 0 (PrimitiveLayer.md Section 3.2): the irreducible scalar operations. Dword
// operands cross the uniform API as signed int64_t (the JVM's 64-bit contract); the u op
// prefix marks the unsigned semantics the bodies apply via bit-pattern
// reinterpretation (D11).
//
// In C: the unsigned semantics are reached by casting to uint64_t inside the body (D29).
// Per PrimitiveLayer.md Section 8.2, these are always-inline wrappers over native
// operations; the 64x64->128 product and the leading-zero count take their
// backend-specific form (native __int128 / MSVC intrinsic), so they compile to nothing
// but the instruction.

// High 64 bits of the unsigned 64*64 product.
static inline int64_t umulHi_64_64x64(int64_t a, int64_t b) {
#if DECIMAL128_NATIVE_UINT128
    return (int64_t)(((unsigned __int128)(uint64_t)a * (uint64_t)b) >> 64);
#else
    uint64_t hi;
    umulFull_64_64x64(&hi, (uint64_t)a, (uint64_t)b);
    return (int64_t)hi;
#endif
}

// Unsigned 64/64 quotient.
static inline int64_t udiv_64_64x64(int64_t a, int64_t b) {
    return (int64_t)((uint64_t)a / (uint64_t)b);
}

// Unsigned 64/64 remainder.
static inline int64_t urem_64_64x64(int64_t a, int64_t b) {
    return (int64_t)((uint64_t)a % (uint64_t)b);
}

// -1/0/+1 unsigned compare.
static inline int ucmp_int_64x64(int64_t a, int64_t b) {
    uint64_t ua = (uint64_t)a;
    uint64_t ub = (uint64_t)b;
    return (ua < ub) ? -1 : (ua == ub) ? 0 : 1;
}

// Leading zero count; `clz_int_64(0) == 64`.
static inline int clz_int_64(int64_t a) {
    // Both __builtin_clzll(0) and MSVC's _BitScanReverse64 are undefined on a zero
    // input, so the zero case is guarded explicitly first (a C-only concern --
    // Section 8.2).
    if (a == 0) {
        return 64;
    }
#if defined(_MSC_VER)
    unsigned long idx;
    _BitScanReverse64(&idx, (unsigned __int64)(uint64_t)a);
    return 63 - (int)idx;
#else
    return __builtin_clzll((unsigned long long)(uint64_t)a);
#endif
}

// Trailing zero count; ctz_int_64(0) == 64. Both __builtin_ctzll(0) and MSVC's
// _BitScanForward64 are undefined on zero, so it is guarded first.
static inline int ctz_int_64(int64_t a) {
    if (a == 0) {
        return 64;
    }
#if defined(_MSC_VER)
    unsigned long idx;
    _BitScanForward64(&idx, (unsigned __int64)(uint64_t)a);
    return (int)idx;
#else
    return __builtin_ctzll((unsigned long long)(uint64_t)a);
#endif
}

// Population count (number of set bits).
static inline int popcount_int_64(int64_t a) {
#if defined(_MSC_VER)
    return (int)__popcnt64((unsigned __int64)(uint64_t)a);
#else
    return __builtin_popcountll((unsigned long long)(uint64_t)a);
#endif
}

// Logical right shift; n in 0..<64.
static inline int64_t ushr_64_64(int64_t a, int n) {
    verify("", n >= 0 && n < 64);
    return (int64_t)((uint64_t)a >> n);
}

// High 32 bits of a dword, zero-extended (the value occupies bits 0..<32).
static inline int64_t hi32_64(int64_t dw) {
    return (int64_t)((uint64_t)dw >> 32);
}

// Low 32 bits of a dword, zero-extended.
static inline int64_t lo32_64(int64_t dw) {
    return (int64_t)((uint64_t)dw & 0xFFFFFFFFu);
}

#endif
