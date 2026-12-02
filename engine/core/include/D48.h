// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48_H
#define DECIMAL128C_CORE_D48_H

// D48 -- the 48-digit internal extended-precision domain: round-half-even, no flags, no
// rounding modes, finite only, no -0, unbounded exponent; 48 digits, with 96-digit
// (U320) exact intermediates. The coefficient is three dword limbs (lo first, D23;
// < 10^48 < 2^160); qExpAndSignBit packs the signed quantum exponent over the sign
// bit. This file holds the type, its accessors, and multiply/square (which route
// through d48_finalize_320).

#include <stdbool.h>
#include <stdint.h>

#include "U320.h"      // U192, U320
#include "U320Pow10.h" // digitLen_320

typedef struct {
    int64_t coeffDw0;
    int64_t coeffDw1;
    int64_t coeffDw2;
    int32_t qExpAndSignBit;
} D48;

#define D48_DIGITS 48

extern const D48 D48_ZERO;

static inline D48 d48_fromSignQExp_64x64x64(bool sign, int qExp, int64_t dw0, int64_t dw1, int64_t dw2);

// From an explicit sign, qExp, and a coefficient below 10^48 (the value is
// < 2^160, held as a U192).
static inline D48 d48_fromSignQExp_160(bool sign, int qExp, U192 coeff) {
    return d48_fromSignQExp_64x64x64(sign, qExp, coeff.dw0, coeff.dw1, coeff.dw2);
}

// From an explicit sign, qExp, and raw coefficient dwords (lo first).
static inline D48 d48_fromSignQExp_64x64x64(bool sign, int qExp, int64_t dw0, int64_t dw1, int64_t dw2) {
    D48 d = {.coeffDw0 = dw0, .coeffDw1 = dw1, .coeffDw2 = dw2,
             .qExpAndSignBit = (int32_t)(((uint32_t)qExp << 1) | (uint32_t)((sign) ? 1 : 0))};
    return d;
}

// From a packed qExpAndSignBit field and the coefficient dwords (the raw-limb
// literal constructor; constants use this form).
static inline D48 d48_fromQExpAndSignBit_64x64x64(int32_t qExpAndSignBit, int64_t dw0, int64_t dw1, int64_t dw2) {
    D48 d = {.coeffDw0 = dw0, .coeffDw1 = dw1, .coeffDw2 = dw2, .qExpAndSignBit = qExpAndSignBit};
    return d;
}

// From a packed qExpAndSignBit field and a coefficient below 10^48.
static inline D48 d48_fromQExpAndSignBit_160(int32_t qExpAndSignBit, U192 coeff) {
    return d48_fromQExpAndSignBit_64x64x64(qExpAndSignBit, coeff.dw0, coeff.dw1, coeff.dw2);
}

static inline int d48_qExp(D48 x) { return (int)(x.qExpAndSignBit >> 1); }
static inline int d48_signBit(D48 x) { return (int)(x.qExpAndSignBit & 1); }
static inline bool d48_signFlag(D48 x) { return d48_signBit(x) != 0; }
static inline bool d48_isZero(D48 x) { return (x.coeffDw0 | x.coeffDw1 | x.coeffDw2) == 0; }
static inline D48 d48_negated(D48 x) {
    return d48_fromQExpAndSignBit_64x64x64(x.qExpAndSignBit ^ 1, x.coeffDw0, x.coeffDw1, x.coeffDw2);
}

// The coefficient as a U192 / U320 value.
static inline U192 d48_u160(D48 x) {
    U192 r = {.dw0 = x.coeffDw0, .dw1 = x.coeffDw1, .dw2 = x.coeffDw2};
    return r;
}
static inline U320 d48_u320(D48 x) { return u320_fromU192(d48_u160(x)); }

static inline int d48_digitLen(D48 x) { return digitLen_320(d48_u320(x)); }
static inline int d48_sciExp(D48 x) { return d48_qExp(x) + d48_digitLen(x) - 1; }

D48 d48_multiply(D48 x, D48 y);
D48 d48_square(D48 x);
// n as a D48 (exact, qExp 0); |n| is taken as unsigned, so the minimum is
// safe.
D48 d48_fromInt32(int64_t n);

// Parse an exact decimal string into a D48: an optional sign, digits with at
// most one '.', an optional exponent; at most 48 significant digits. Traps on
// malformed or inexact input. A zero parses to D48_ZERO (no -0). Defined in
// D128Parse.c.
D48 d48_parse(const char *s);

#endif
