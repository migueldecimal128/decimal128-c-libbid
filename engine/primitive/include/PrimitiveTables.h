// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_PRIMITIVETABLES_H
#define DECIMAL128C_PRIMITIVE_PRIMITIVETABLES_H

#include <stdbool.h>
#include <stdint.h>

#include "U128Arith.h" // cmp_int_128x128 (for the pow10_34 predicates)
#include "Verify.h"    // verify (pow10_128_dw0/dw1 domain guard)

// Shared read-only power-of-ten tables (PrimitiveLayer.md Section 4.5, D16):
// 10^0..10^38 as 128-bit entries, 10^39..10^77 as 256-bit entries,
// and 5^0..5^13. Core reads only the dword surface
// (pow10_128_dw0/_dw1, pow10_256_dw0..3, pow5_64); Primitive composes
// whole values from those accessors. Every index is masked (POW10_BCE and its
// siblings), so each read is provably in bounds. The values are the same in every
// port; the storage layout is platform-local.
//
// In C: defined once in PrimitiveTables.c. The native build holds D128_POW10 as unsigned
// __int128 (GNU/Clang extension): 10^0..10^38 one entry each at index p, 10^39..10^77 a
// (lo128, hi128) pair at POW10_QUAD_BASE + ((p-39) << 1); 117 entries round up to 128,
// so & 0x7F (POW10_BCE) proves any index in bounds. A native element is 16-byte
// aligned, so it loads as a single 128-bit access. MSVC has no __int128, so the synth
// build holds the same 128 entries as one interleaved int64_t[256] that the accessors
// index.

// Whole-table BCE mask: the store is 128 elements, so masking any index with
// 0x7F proves 0 <= idx < 128. Valid indices never exceed 116, so the mask is a
// no-op on every in-contract access.
#define POW10_BCE 0x7F

// Index where the U256 (lo128, hi128) pair region begins: right after the 39
// single-unsigned-__int128 entries for 10^0..10^38.
#define POW10_QUAD_BASE 39

// BCE mask for the 16-element D128_POW5_64 store (5^0..5^13).
#define POW5_BCE 0xF

// Low 54 bits set -- the 54-bit chunk mask used by the Barrett pow5 kernels
// (Swift Primitive MASK54L). Carried as int64_t (the chunk kernels mask dwords).
#define MASK54L INT64_C(0x003FFFFFFFFFFFFF)

#if DECIMAL128_NATIVE_UINT128
extern const unsigned __int128 D128_POW10[128]; // Region A: 10^0..10^38, one u128 at p;
                                           // Region B: 10^39..10^77 (lo128,hi128) at +QUAD_BASE
#else
extern const int64_t D128_POW10[256]; // the 128 native entries as ONE interleaved int64
                                 // array (MSVC has no __int128); accessors index this
#endif
extern const int64_t D128_POW5_64[16];          // 5^0..5^13

// Dword read surface (core-facing): the lo/hi i64 dwords of the native u128
// element. Region A's 10^p is one element at index p; a Region B U256 value is a
// (lo128, hi128) pair at POW10_QUAD_BASE + (i<<1). The index is masked with
// POW10_BCE so the read is provably in-bounds (BCE); for in-contract p the mask
// is a no-op. Core reads only this dword surface; Primitive composes whole values
// from these accessors.
#if DECIMAL128_NATIVE_UINT128
// Region A -- 10^p (p <= 38), read as its (lo, hi) int64_t dwords for the
// core-facing surface. The index is masked with POW10_BCE so the read is
// provably in-bounds (BCE); for in-contract p the mask is a no-op.
static inline int64_t pow10_128_dw0(int p) { verify("", p <= 38); return (int64_t)D128_POW10[p & POW10_BCE]; }
static inline int64_t pow10_128_dw1(int p) { verify("", p <= 38); return (int64_t)(D128_POW10[p & POW10_BCE] >> 64); }

// Storage: a (lo128, hi128) pair at POW10_QUAD_BASE + (i << 1) -- one unsigned
// __int128 each on native builds, two dwords each on synth builds.

// Region B -- 10^(39+i) as its four dwords dw0..dw3, ascending. `i` is the
// 0-based index into the region (i = p - 39), so core call sites need no edits.
static inline int64_t pow10_256_dw0(int i) { return (int64_t)D128_POW10[(POW10_QUAD_BASE + (i << 1)) & POW10_BCE]; }
static inline int64_t pow10_256_dw1(int i) { return (int64_t)(D128_POW10[(POW10_QUAD_BASE + (i << 1)) & POW10_BCE] >> 64); }
static inline int64_t pow10_256_dw2(int i) { return (int64_t)D128_POW10[(POW10_QUAD_BASE + (i << 1) + 1) & POW10_BCE]; }
static inline int64_t pow10_256_dw3(int i) { return (int64_t)(D128_POW10[(POW10_QUAD_BASE + (i << 1) + 1) & POW10_BCE] >> 64); }
#else
static inline int64_t pow10_128_dw0(int p) { verify("", p <= 38); return D128_POW10[(p & POW10_BCE) << 1]; }
static inline int64_t pow10_128_dw1(int p) { verify("", p <= 38); return D128_POW10[((p & POW10_BCE) << 1) | 1]; }

static inline int64_t pow10_256_dw0(int i) { return D128_POW10[((POW10_QUAD_BASE + (i << 1)) & POW10_BCE) << 1]; }
static inline int64_t pow10_256_dw1(int i) { return D128_POW10[(((POW10_QUAD_BASE + (i << 1)) & POW10_BCE) << 1) | 1]; }
static inline int64_t pow10_256_dw2(int i) { return D128_POW10[((POW10_QUAD_BASE + (i << 1) + 1) & POW10_BCE) << 1]; }
static inline int64_t pow10_256_dw3(int i) { return D128_POW10[(((POW10_QUAD_BASE + (i << 1) + 1) & POW10_BCE) << 1) | 1]; }
#endif

// D128_POW5_64 region -- 5^p (p <= 13) as a single int64_t limb (5^13 < 2^31, so the
// sign bit is always clear).
static inline int64_t pow5_64(int p) { verify("", p <= 13); return D128_POW5_64[p & POW5_BCE]; }

// Whole-value read of table ENTRY e as a U128. Region-A entries are 10^e;
// Region-B entries are the lo128/hi128 halves of 10^(39 + (e - 39)/2).
static inline U128 pow10U128(int p) { return fromLoHi_128_64x64(pow10_128_dw0(p), pow10_128_dw1(p)); }

// The FNZ/canonical coefficient bound predicates over 10^34, the seam form of
// Core's `coeff < 10^34` / `coeff >= 10^34`. Naming follows isZero_bool_128. Non-verify Core reads the dword
// surface, so the body does too. No fixed _38 pair was added: the general
// cmp_int_128x128_pow10 (below) serves the 10^38 and variable-power compares (D40).
static inline bool isLt_pow10_34_bool_128(int64_t dw0, int64_t dw1) {
    // C has no named whole-value D128_POW10 constants.
    return cmp_int_128x128(dw0, dw1, pow10_128_dw0(34), pow10_128_dw1(34)) < 0;
}

static inline bool isGe_pow10_34_bool_128(int64_t dw0, int64_t dw1) {
    return cmp_int_128x128(dw0, dw1, pow10_128_dw0(34), pow10_128_dw1(34)) >= 0;
}

// Core's `cmp(coeff, 10^p)` against the D128_POW10 table, with both dword lookups
// folded into the Primitive layer so Core carries no table reads. Returns the
// cmp_int_128x128 sign code (<0 / 0 / >0); Core applies the relational test.
static inline int cmp_int_128x128_pow10(int64_t dw0, int64_t dw1, int p) {
    return cmp_int_128x128(dw0, dw1, pow10_128_dw0(p), pow10_128_dw1(p));
}

// Barrett reciprocals mu[i] = floor(2^64 / 5^i) (D20).
extern const int64_t D128_BARRETT_POW5_MU[14];

// The ties-to-even kernels' reciprocals of 10^j (FinalizeTte.h). Each read is masked,
// so it is provably in bounds.
extern const int64_t D128_RECIP10_128_M[256];
extern const uint8_t D128_RECIP10_128_S[128];

// The reciprocal m = floor(2^(128+s) / 10^j) as dwords: index (j<<1) is the low dword, (j<<1)|1
// the high, for j in [1, 76].
static inline uint64_t recip10_128_m(int i) { return (uint64_t)D128_RECIP10_128_M[i & 255]; }
// The shift s of recip10_128_m's entry j.
static inline int recip10_128_s(int j) { return D128_RECIP10_128_S[j & 127]; }

// c / 10^k = ((c >> k) * recip5_64_m(k)) >> 64 >> recip5_64_s(k) (D128LogBScaleB.h).
extern const int64_t D128_RECIP5_64_M[32];
extern const uint8_t D128_RECIP5_64_S[32];
static inline uint64_t recip5_64_m(int k) { return (uint64_t)D128_RECIP5_64_M[k & 31]; }
static inline int recip5_64_s(int k) { return D128_RECIP5_64_S[k & 31]; }

extern const int64_t D128_INV5POW_128[128];
extern const uint16_t D128_RECIP_V0[256];

// The inverse of 5^s modulo 2^128 as dwords: index (s<<1) low, (s<<1)|1 high, s in [0, 34].
static inline uint64_t inv5pow_128(int i) { return (uint64_t)D128_INV5POW_128[i & 127]; }
// The Moller & Granlund Alg. 2 seed floor((2^19 - 3*2^8) / (256 + i)), i in [0, 255].
static inline uint64_t recip_v0(int i) { return (uint64_t)D128_RECIP_V0[i & 255]; }

// The 5^k reciprocal tables for the recipmul divPow10 kernels live alongside
// their kernels (DivPow10RecipMul128.c, DivPow10RecipMul256Tables.h) per D45/D47.

#endif
