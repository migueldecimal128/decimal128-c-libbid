// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_NATIVE128_H
#define DECIMAL128C_PRIMITIVE_NATIVE128_H

#include <stdint.h>

// DECIMAL128_NATIVE_UINT128 selects the 128-bit arithmetic backend for the
// primitive layer (PrimitiveLayer.md Section 8.2):
//   1 -> native `unsigned __int128`  (GCC / Clang / ICX)
//   0 -> synthesize from 64-bit limbs (MSVC, which has no __int128)
//
// It is derived from the compiler's `__SIZEOF_INT128__` unless the build forces
// it. -DDECIMAL128C_FORCE_SYNTH128 predefines it to 0 so the synthesize-from-
// limbs path can be exercised on a Clang/GCC host -- the local-test lever for
// the MSVC backend, since MSVC x64 cannot be built on this platform.
#if !defined(DECIMAL128_NATIVE_UINT128)
#  if defined(DECIMAL128C_FORCE_SYNTH128)
#    define DECIMAL128_NATIVE_UINT128 0
#  elif defined(__SIZEOF_INT128__)
#    define DECIMAL128_NATIVE_UINT128 1
#  else
#    define DECIMAL128_NATIVE_UINT128 0
#  endif
#endif

#if defined(_MSC_VER)
#  include <intrin.h>
#endif

// --- The 64-bit leaf ops: the seam the synthesize-from-limbs backend funnels
// through. On MSVC they are the x64 wide-arithmetic intrinsics (`_umul128`,
// `_addcarry_u64`, `_subborrow_u64`); on any other compiler they fall back to
// `unsigned __int128`. The fallback is reached only when the synth path is
// exercised on a Clang/GCC host (the local-test lever) -- the shipped native
// build selects the native bodies and never calls these leaves, and the shipped
// MSVC build takes the intrinsic branch. The leaves are the only place an MSVC
// build's wide arithmetic lives. ---

// Clang's add/subtract-with-carry builtins, where the compiler has them.
#if !defined(_MSC_VER) && defined(__has_builtin)
#  if __has_builtin(__builtin_addcll) && __has_builtin(__builtin_subcll)
#    define DECIMAL128C_HAS_CARRY_BUILTINS 1
#  endif
#endif
#if !defined(DECIMAL128C_HAS_CARRY_BUILTINS)
#  define DECIMAL128C_HAS_CARRY_BUILTINS 0
#endif

// Full unsigned 64x64 -> 128 product: returns the low 64, writes the high 64.
static inline uint64_t umulFull_64_64x64(uint64_t *hi, uint64_t a, uint64_t b) {
#if defined(_MSC_VER)
    return _umul128(a, b, hi);
#else
    unsigned __int128 p = (unsigned __int128)a * b;
    *hi = (uint64_t)(p >> 64);
    return (uint64_t)p;
#endif
}

// Add with carry: *out = a + b + cIn (mod 2^64), returns the carry-out (0 or 1).
static inline uint64_t addCarry64(uint64_t *out, uint64_t cIn, uint64_t a, uint64_t b) {
#if defined(_MSC_VER)
    return (uint64_t)_addcarry_u64((unsigned char)cIn, a, b, (unsigned long long *)out);
#elif DECIMAL128C_HAS_CARRY_BUILTINS
    // Clang's carry builtins: a chain compiles to adds/adcs (the __int128 form
    // below leaves the carry in a register between steps).
    unsigned long long co;
    *out = __builtin_addcll(a, b, cIn, &co);
    return co;
#else
    unsigned __int128 s = (unsigned __int128)a + b + cIn;
    *out = (uint64_t)s;
    return (uint64_t)(s >> 64);
#endif
}

// Subtract with borrow: *out = a - b - bIn (mod 2^64), returns the borrow-out (0 or 1).
static inline uint64_t subBorrow64(uint64_t *out, uint64_t bIn, uint64_t a, uint64_t b) {
#if defined(_MSC_VER)
    return (uint64_t)_subborrow_u64((unsigned char)bIn, a, b, (unsigned long long *)out);
#elif DECIMAL128C_HAS_CARRY_BUILTINS
    unsigned long long bo;
    *out = __builtin_subcll(a, b, bIn, &bo);
    return bo;
#else
    unsigned __int128 d = (unsigned __int128)a - b - bIn;
    *out = (uint64_t)d;
    return (uint64_t)((d >> 64) & 1);
#endif
}

// 128/64 -> 64 unsigned divide: returns (hi:lo) / d, writes (hi:lo) % d to *rem.
// CONTRACT: d != 0 and hi < d (so the quotient fits in 64 bits). Both backends
// fault/UB otherwise -- callers (the MG reciprocal build, the small-divisor
// divide arm) guarantee it. MSVC's _udiv128 is x64-only.
static inline uint64_t udiv128(uint64_t *rem, uint64_t hi, uint64_t lo, uint64_t d) {
#if defined(_MSC_VER)
    return _udiv128(hi, lo, d, rem);
#else
    unsigned __int128 n = ((unsigned __int128)hi << 64) | lo;
    *rem = (uint64_t)(n % d);
    return (uint64_t)(n / d);
#endif
}

#endif
