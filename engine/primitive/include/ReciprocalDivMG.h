// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_RECIPROCALDIVMG_H
#define DECIMAL128C_PRIMITIVE_RECIPROCALDIVMG_H

#include <stdint.h>

#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + udiv128 / umulFull / addCarry64 / subBorrow64
#include "Quot64Rem128.h"
#include "Quot64Rem64.h"
#include "PrimitiveTables.h" // recip_v0

// Moller & Granlund 2011 ("Improved division by invariant integers") reciprocal
// division primitives (tier-1, like barrettStep). Each division STEP estimates a
// quotient word by multiplying the numerator by a precomputed reciprocal v, then
// applies <= 2 compare-subtract corrections -- no hardware divide in the step. One
// 128/64 divide remains in the reciprocal build (vReciprocal_*); a table+Newton build
// would remove even that (MgDivideProductionMigrationWorkOrder.md Section 9).
// Algorithm numbering (M&G): Alg. 3 = single-word reciprocal; Alg. 4 = DIV2BY1 (2-word
// / 1-word); Alg. 5 = DIV3BY2 (3-word / 2-word). GMP symbols: invert_limb, invert_pi1,
// udiv_qrnnd_preinv, udiv_qr_3by2.
//
// In C: two backends (PrimitiveLayer.md Section 8.2). The native bodies carry the
// 128-bit intermediates in unsigned __int128; the synth bodies (MSVC) form them from
// dwords via the Native128.h leaves. The primitives are header-only static inline.

// --- Single-word reciprocal (M&G Alg. 3, GMP invert_limb) ---

// Single-word reciprocal `v` of a normalized 1-word divisor `d` (top bit set):
// `v = floor((2^128 - 1) / d) - 2^64`. The value DIV2BY1 (Alg. 4) consumes.
// One 128/64 divide. Precondition: `d` normalized (`d >= 2^63`).
static inline int64_t vReciprocal_64_64_mg(int64_t d) {
    uint64_t ud = (uint64_t)d;
    uint64_t x = -ud - 1; // < ud since ud is normalized (>= 2^63)
#if DECIMAL128_NATIVE_UINT128
    return (int64_t)(uint64_t)((((unsigned __int128)x << 64) | (uint64_t)-1) / ud);
#else
    uint64_t rem;
    return (int64_t)udiv128(&rem, x, (uint64_t)-1, ud);
#endif
}

// --- Two-word reciprocal (extends Alg. 3; GMP invert_pi1) ---

// Single-word reciprocal `v` of the normalized 2-word divisor `(d1:d0)` (d1's
// top bit set): extends the Alg. 3 single-word reciprocal of `d1` to the
// two-word divisor. Returns the value DIV3BY2 (Alg. 5) consumes. One 128/64
// divide. Precondition: `d1 >= 2^63`.
static inline int64_t vReciprocal_64_128_mg(int64_t d1in, int64_t d0in) {
    uint64_t d1 = (uint64_t)d1in, d0 = (uint64_t)d0in;
    uint64_t x = -d1 - 1; // < d1 since d1 is normalized (>= 2^63)
    uint64_t v;
#if DECIMAL128_NATIVE_UINT128
    v = (uint64_t)((((unsigned __int128)x << 64) | (uint64_t)-1) / d1);
#else
    uint64_t vrem;
    v = udiv128(&vrem, x, (uint64_t)-1, d1);
#endif
    uint64_t p = d1 * v + d0;
    if (p < d0) {
        v -= 1;
        if (p >= d1) { v -= 1; p -= d1; }
        p -= d1;
    }
    uint64_t t1, t0;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 t = (unsigned __int128)d0 * v;
    t1 = (uint64_t)(t >> 64);
    t0 = (uint64_t)t;
#else
    t0 = umulFull_64_64x64(&t1, d0, v);
#endif
    p += t1;
    if (p < t1) {
        v -= 1;
        if ((p >= d1) && ((p > d1) || (t0 >= d0))) { v -= 1; }
    }
    return (int64_t)v;
}

// --- 2-by-1 word division (M&G Alg. 4, GMP udiv_qrnnd_preinv) ---

// Divide the 2-word numerator (u1:u0) by the normalized 1-word divisor d
// (top bit set) using the precomputed reciprocal v. Requires u1 < d. Returns
// the 64-bit quotient and the < d remainder. No hardware divide.
static inline Quot64Rem64 divRem_q64r64_128x64x64_v_mg(int64_t u1in, int64_t u0in,
                                                       int64_t din, int64_t vin) {
    uint64_t u1 = (uint64_t)u1in, u0 = (uint64_t)u0in, d = (uint64_t)din, v = (uint64_t)vin;
    uint64_t q, q0;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 prod = (unsigned __int128)u1 * v;
    uint64_t pHi = (uint64_t)(prod >> 64), pLo = (uint64_t)prod;
    unsigned __int128 qfull = (((unsigned __int128)pHi << 64) | pLo)
                            + (((unsigned __int128)u1 << 64) | u0);
    q = (uint64_t)(qfull >> 64);
    q0 = (uint64_t)qfull;
#else
    // (q : q0) = u1*v + (u1 : u0)
    uint64_t pHi;
    uint64_t pLo = umulFull_64_64x64(&pHi, u1, v);
    uint64_t cc = addCarry64(&q0, 0, pLo, u0);
    addCarry64(&q, cc, pHi, u1);
#endif
    q += 1;
    uint64_t r = u0 - q * d;
    if (r > q0) { q -= 1; r += d; }   // estimate one too large
    if (r >= d) { q += 1; r -= d; }   // still one short (rare)
    Quot64Rem64 result = {.quotDw0 = (int64_t)q, .remDw0 = (int64_t)r};
    return result;
}

// --- 3-by-2 word division (M&G Alg. 5, GMP udiv_qr_3by2) ---

// Divide the 3-word numerator (n2:n1:n0) by the normalized 2-word divisor
// (d1:d0) using the precomputed reciprocal v. Requires (n2:n1) < (d1:d0).
// Returns the 64-bit quotient and the < d 128-bit remainder. No hardware divide.
static inline Quot64Rem128 divRem_q64r128_192x128x64_v_mg(int64_t n2in, int64_t n1in,
                                                          int64_t n0in, int64_t d1in,
                                                          int64_t d0in, int64_t vin) {
    uint64_t n2 = (uint64_t)n2in, n1 = (uint64_t)n1in, n0 = (uint64_t)n0in;
    uint64_t d1 = (uint64_t)d1in, d0 = (uint64_t)d0in, v = (uint64_t)vin;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 d = ((unsigned __int128)d1 << 64) | d0;

    // (q : q0) = n2*v + (n2 : n1)
    unsigned __int128 prod = (unsigned __int128)n2 * v;
    uint64_t pHi = (uint64_t)(prod >> 64), pLo = (uint64_t)prod;
    unsigned __int128 qfull = (((unsigned __int128)pHi << 64) | pLo)
                            + (((unsigned __int128)n2 << 64) | n1);
    uint64_t q = (uint64_t)(qfull >> 64);
    uint64_t q0 = (uint64_t)qfull;

    // rem = (n1 : n0) - (q+1)*d  (low 128 bits exact; true rem < d)
    unsigned __int128 n10 = ((unsigned __int128)n1 << 64) | n0;
    unsigned __int128 rem = n10 - ((unsigned __int128)q * d) - d;
    q += 1;

    if ((uint64_t)(rem >> 64) >= q0) { q -= 1; rem += d; }  // estimate one too large
    if (rem >= d) { q += 1; rem -= d; }                     // still one short (rare)
    Quot64Rem128 result = {.quotDw0 = (int64_t)q,
                           .remDw0 = (int64_t)(uint64_t)rem,
                           .remDw1 = (int64_t)(uint64_t)(rem >> 64)};
    return result;
#else
    // (q : q0) = n2*v + (n2 : n1)
    uint64_t pHi;
    uint64_t pLo = umulFull_64_64x64(&pHi, n2, v);
    uint64_t q0, q;
    uint64_t cc = addCarry64(&q0, 0, pLo, n1);
    addCarry64(&q, cc, pHi, n2);

    // q*d low 128 = (q*d0) + ((q*d1 mod 2^64) << 64)
    uint64_t qd0h;
    uint64_t qd0l = umulFull_64_64x64(&qd0h, q, d0);
    uint64_t qdDw0 = qd0l;
    uint64_t qdDw1 = qd0h + q * d1; // wrapping low 64

    // rem = (n1 : n0) - (q*d) - (d1 : d0)
    uint64_t rem0, rem1, b;
    b = subBorrow64(&rem0, 0, n0, qdDw0);
    subBorrow64(&rem1, b, n1, qdDw1);
    b = subBorrow64(&rem0, 0, rem0, d0);
    subBorrow64(&rem1, b, rem1, d1);
    q += 1;

    if (rem1 >= q0) { // estimate one too large
        q -= 1;
        uint64_t c = addCarry64(&rem0, 0, rem0, d0);
        addCarry64(&rem1, c, rem1, d1);
    }
    if ((rem1 > d1) || ((rem1 == d1) && (rem0 >= d0))) { // still one short (rare)
        q += 1;
        uint64_t b2 = subBorrow64(&rem0, 0, rem0, d0);
        subBorrow64(&rem1, b2, rem1, d1);
    }
    Quot64Rem128 result = {.quotDw0 = (int64_t)q, .remDw0 = (int64_t)rem0, .remDw1 = (int64_t)rem1};
    return result;
#endif
}

// --- Divide-free reciprocals (M&G Alg. 2: a table seed and Newton steps) ---


// Single-word reciprocal `v = floor((2^128 - 1) / d) - 2^64` of a normalized 1-word
// divisor `d` (top bit set), without a divide: Moller & Granlund 2011, Alg. 2 (a
// table seed and three Newton steps, then one adjustment). The same value as
// vReciprocal_64_64_mg, whose 128/64 divide is a software routine on arm64.
static inline uint64_t vReciprocal_64_64_mgNewton(uint64_t d) {
    uint64_t d0 = d & 1;
    uint64_t d40 = (d >> 24) + 1;
    uint64_t d63 = (d >> 1) + d0;
    uint64_t v0 = recip_v0((int)(d >> 55));
    uint64_t v1 = (v0 << 11) - ((v0 * v0 * d40) >> 40) - 1;
    uint64_t v2 = (v1 << 13) + ((v1 * ((UINT64_C(1) << 60) - v1 * d40)) >> 47);
    uint64_t e = ((v2 >> 1) & (0 - d0)) - v2 * d63; // modulo 2^64
    uint64_t h, l, z;
    umulFull_64_64x64(&h, v2, e);
    uint64_t v3 = (v2 << 31) + (h >> 1);
    l = umulFull_64_64x64(&h, v3, d);
    uint64_t c = addCarry64(&z, 0, l, d);
    return v3 - (h + d + c);
}

// vReciprocal_64_128_mg for the normalized 2-word divisor (d1:d0), started from the
// divide-free vReciprocal_64_64_mgNewton: the same value, no 128/64 divide.
static inline uint64_t vReciprocal_64_128_mgNewton(uint64_t d1, uint64_t d0) {
    uint64_t v = vReciprocal_64_64_mgNewton(d1);
    uint64_t p = d1 * v + d0;
    if (p < d0) {
        v = v - 1;
        if (p >= d1) {
            v = v - 1;
            p = p - d1;
        }
        p = p - d1;
    }
    uint64_t t1;
    uint64_t t0 = umulFull_64_64x64(&t1, d0, v);
    p = p + t1;
    if (p < t1) {
        v = v - 1;
        if ((p >= d1) && ((p > d1) || (t0 >= d0))) {
            v = v - 1;
        }
    }
    return v;
}

#endif
