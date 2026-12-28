// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U128_H
#define DECIMAL128C_PRIMITIVE_U128_H

// U128 -- a pure 128-bit arithmetic magnitude (PrimitiveLayer.md Section 4.2). No
// role-specific meaning: coefficient, quotient and intermediate are roles layered on by
// usage, not subtypes. Core sees only the signed dword surface dw0/dw1, dw0 least
// significant (D23); the arithmetic vocabulary over this type lives in U128Arith.
//
// In C: a struct of two signed int64_t dwords. The native backend (PrimitiveLayer.md
// Section 8.2) reaches 128-bit arithmetic through unsigned __int128, the synth backend
// (MSVC) through the 64-bit leaf ops.

#include <stdint.h>

#include "Native128.h" // DECIMAL128_NATIVE_UINT128

typedef struct {
    int64_t dw0;
    int64_t dw1;
} U128;

#if defined(__SIZEOF_INT128__)
// Pack/unpack between the dword surface and a native unsigned __int128. The
// compiler is expected to fuse these to nothing. Defined whenever the compiler
// HAS __int128 (keyed on capability, not the selected backend) so that during
// the MSVC port's incremental conversion a forced-synth build still compiles
// the not-yet-converted concerns. Absent on MSVC, where every concern is synth.
static inline unsigned __int128 u128_pack(int64_t dw0, int64_t dw1) {
    return ((unsigned __int128)(uint64_t)dw1 << 64) | (uint64_t)dw0;
}

static inline U128 u128_unpack(unsigned __int128 v) {
    U128 r = {.dw0 = (int64_t)(uint64_t)v, .dw1 = (int64_t)(uint64_t)(v >> 64)};
    return r;
}
#endif

#endif
