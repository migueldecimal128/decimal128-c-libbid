// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_COMPILER_H
#define DECIMAL128C_PRIMITIVE_COMPILER_H

// Portable inline-control attributes. Standard C has no way to force or forbid
// inlining, so these wrap each compiler's extension (cf. PRIM_NORETURN in
// Verify.h). Used by the add/subtract fast/slow split: the fast entry and its
// thin _tte/_rnd/_ctx wrappers are PRIM_ALWAYS_INLINE in the header (C's
// @inlinable analog) so they collapse into the caller; the cold _slow_ body is
// PRIM_NOINLINE in the .c so it stays a single out-of-line symbol.
//
//   PRIM_ALWAYS_INLINE - force inline; includes `static inline` storage.
//   PRIM_NOINLINE      - forbid inline; a leading declaration specifier.

#if defined(__GNUC__) || defined(__clang__)
#  define PRIM_ALWAYS_INLINE static inline __attribute__((always_inline))
#  define PRIM_NOINLINE      __attribute__((noinline))
#elif defined(_MSC_VER)
#  define PRIM_ALWAYS_INLINE static __forceinline
#  define PRIM_NOINLINE      __declspec(noinline)
#else
#  define PRIM_ALWAYS_INLINE static inline
#  define PRIM_NOINLINE      /* no portable spelling */
#endif

#endif
