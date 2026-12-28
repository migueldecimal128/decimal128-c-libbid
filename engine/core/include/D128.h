// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128_H
#define DECIMAL128C_CORE_D128_H

// This file holds the D128 value type, its field accessors, the classification
// predicates, and the finite and non-finite factories.
//
// The layout is BID's (IEEE 754-2019 Section 3.5.2, binary encoding), two 64-bit limbs, and
// the value is always canonical:
//   bidHi64 bit  63:     sign
//   bidHi64 bits 62..49: the biased exponent, qExp + 6176, of a finite value
//   bidHi64 bits 48..0:  coefficient bits 112..64
//   bidLo64 bits 63..0:  coefficient bits 63..0
// Finite values have a coefficient < 10^34, so bits 62 and 61 are never both set.
//   INF:  bits 62..58 are 11110, and the rest are 0
//   QNAN: bits 62..57 are 111110, SNAN: 111111. The payload is bits 109..0.
// An infinity's coefficient bits are 0, so a zero test has to test for finite too.
//
// In C: the field list (names, types, lo-first order per D23/D24) is the uniform
// cross-platform surface. Native 128-bit types never appear here; the coefficient is
// reached through the primitive U128 dword surface (PrimitiveLayer.md Section 5.2).

#include <stdbool.h>
#include <stdint.h>

#include "CalcBitLenDigitLen.h"
#include "PrimitiveTables.h"
#include "Tier0.h"
#include "U128.h"
#include "U128Arith.h"
#include "Verify.h"

typedef struct {
    int64_t bidLo64;
    int64_t bidHi64;
} D128;

// MARK: - Constructors

// Memberwise (the Swift `init(bidLo64:bidHi64:)`).
static inline D128 d128_make(int64_t bidLo64, int64_t bidHi64) {
    D128 d = {.bidLo64 = bidLo64, .bidHi64 = bidHi64};
    return d;
}

// From an explicit sign, qExp, and canonical coefficient.
static inline D128 d128_fromSignQExpCoeff(bool sign, int32_t qExp, U128 coeff) {
    verify("", qExp >= -6176 && qExp <= 6111);
    verify("", isLt_pow10_34_bool_128(coeff.dw0, coeff.dw1));
    int64_t qExpAndSignBit = (int64_t)(((uint64_t)((sign) ? 1 : 0) << 63) | ((uint64_t)(qExp + 6176) << 49));
    D128 d;
    d.bidLo64 = coeff.dw0;
    d.bidHi64 = qExpAndSignBit | coeff.dw1;
    return d;
}

// MARK: - Field accessors

static inline int64_t d128_hi49(D128 x) { return x.bidHi64 & ((INT64_C(1) << 49) - 1); }

static inline int d128_signBit(D128 x) { return (int)ushr_64_64(x.bidHi64, 63); }

static inline bool d128_signFlag(D128 x) { return d128_signBit(x) != 0; }

static inline int d128_signMask(D128 x) {
    return (int)(x.bidHi64 >> 63);
}

// The encoded exponent (quantum) of a finite x.
static inline int32_t d128_qExp(D128 x) { return (int32_t)(ushr_64_64(x.bidHi64, 49) & 0x3fff) - 6176; }

// The coefficient as a U128.
static inline U128 d128_u128(D128 x) {
    return fromLoHi_128_64x64(x.bidLo64, d128_hi49(x));
}

// MARK: - Lengths and scientific exponent

static inline int d128_bitLen(D128 x) { return bitLen_int_128(x.bidLo64, d128_hi49(x)); }

static inline int d128_digitLen(D128 x) { return digitLen_int_128(x.bidLo64, d128_hi49(x)); }

int d128_sciExp(D128 x);

// MARK: - Predicates

static inline bool d128_isSignMinus(D128 x) { return d128_signFlag(x); }

// Whether `x` is infinite or NaN.
static inline bool d128_isNotFinite(D128 x) { return (ushr_64_64(x.bidHi64, 59) & 15) == 15; }

static inline bool d128_isFinite(D128 x) { return (ushr_64_64(x.bidHi64, 59) & 15) != 15; }

// Whether `x` is zero: a finite value whose coefficient is zero.
static inline bool d128_isZero(D128 x) {
    return (((int64_t)((uint64_t)x.bidHi64 << 15) | x.bidLo64) == 0) && d128_isFinite(x);
}

static inline bool d128_isNotZero(D128 x) {
    return !d128_isZero(x);
}

static inline bool d128_isFiniteNonzero(D128 x) { return d128_isFinite(x) && !d128_isZero(x); }

static inline bool d128_isInfinite(D128 x) { return (ushr_64_64(x.bidHi64, 58) & 31) == 30; }

static inline bool d128_isNaN(D128 x) { return (ushr_64_64(x.bidHi64, 58) & 31) == 31; }

static inline bool d128_isNotNaN(D128 x) { return (ushr_64_64(x.bidHi64, 58) & 31) != 31; }

static inline bool d128_isQuietNaN(D128 x) { return (ushr_64_64(x.bidHi64, 57) & 63) == 62; }

static inline bool d128_isSignaling(D128 x) { return (ushr_64_64(x.bidHi64, 57) & 63) == 63; }

static inline bool d128_isNotSignaling(D128 x) { return (ushr_64_64(x.bidHi64, 57) & 63) != 63; }

bool d128_isSubnormal(D128 x);
bool d128_isNormal(D128 x);
// Whether x is a canonical encoding (IEEE 754-2019 Section 3.5.2).
bool d128_isCanonical(D128 x);

static inline bool d128_bothFinite(D128 x, D128 y) { return d128_isFinite(x) && d128_isFinite(y); }

// IEEE 754-2019 Section 5.7.2 class codes (matching Intel bid128_class 0-9).
enum {
    CLASS_SIGNALING_NAN = 0,
    CLASS_QUIET_NAN = 1,
    CLASS_NEGATIVE_INFINITY = 2,
    CLASS_NEGATIVE_NORMAL = 3,
    CLASS_NEGATIVE_SUBNORMAL = 4,
    CLASS_NEGATIVE_ZERO = 5,
    CLASS_POSITIVE_ZERO = 6,
    CLASS_POSITIVE_SUBNORMAL = 7,
    CLASS_POSITIVE_NORMAL = 8,
    CLASS_POSITIVE_INFINITY = 9
};

int d128_ieeeClass(D128 x);

// MARK: - Non-finite factories and constants

D128 d128_infinity(bool sign);
D128 d128_nan_64x64(bool sign, bool signaling, int64_t payloadDw0, int64_t payloadDw1);
U128 d128_nanPayload(D128 x);

static inline D128 d128_quieted(D128 x) {
    verify("", d128_isNaN(x));
    D128 d = {.bidLo64 = x.bidLo64, .bidHi64 = x.bidHi64 & ~(INT64_C(1) << 57)};
    return d;
}

// The canonical non-finite constants. Defined in D128.c and machine-checked
// against the runtime factories in the tests (the regime forbids assuming a
// hand-written bit pattern, §7).
extern const D128 D128_QNAN0;
extern const D128 D128_SNAN0;
extern const D128 D128_POS_INFINITY;
extern const D128 D128_NEG_INFINITY;

// MARK: - Finite factories

D128 d128_zero(bool sign, int32_t qExp);
D128 decimalFNZ_128(bool sign, int32_t qExp, U128 coeff);
D128 decimalFNZ_64x64(bool sign, int32_t qExp, int64_t dw0, int64_t dw1);

// MARK: - Equality and integer conversions

static inline bool d128_bitwiseEQ(D128 x, D128 y) {
    return (x.bidLo64 == y.bidLo64) && (x.bidHi64 == y.bidHi64);
}

static inline D128 d128_fromInt64(int64_t n) {
    uint64_t neg = (uint64_t)(n >> 63);
    D128 d = {.bidLo64 = (int64_t)(((uint64_t)n ^ neg) - neg), .bidHi64 = (int64_t)((neg << 63) | UINT64_C(0x3040000000000000))};
    return d;
}

static inline D128 d128_fromUInt64(uint64_t u) {
    D128 d = {.bidLo64 = (int64_t)u, .bidHi64 = INT64_C(0x3040000000000000)};
    return d;
}

#endif
