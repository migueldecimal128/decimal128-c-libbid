// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_RESIDUE_H
#define DECIMAL128C_PRIMITIVE_RESIDUE_H

// A residue classifies the remainder discarded by a truncating operation, relative to
// half an ulp of the kept result (D17):
//   RESIDUE_EXACT   (0) -- remainder == 0
//   RESIDUE_LT_HALF (1) -- 0 < 2*remainder < divisor
//   RESIDUE_HALF    (2) -- 2*remainder == divisor
//   RESIDUE_GT_HALF (3) -- 2*remainder > divisor
// Encoding: bit 1 is the round bit (>= half), bit 0 is the sticky bit -- residue =
// (round << 1) | sticky. A residue is a plain 2-bit Int defined at the primitive layer
// (no wrapper type). The primitive layer holds the constants and the classifiers over
// 64- and 128-bit remainders; the Core helpers merge residues, map them through
// subtraction, and classify 256-bit remainders and decades. Direction semantics -- what
// a residue means under a rounding mode -- live in Round.
//
// In C: an enum names the constants (weakly typed, CrossPlatformArchitecture.md Section
// 6.3), and the value is carried as int.

#include <stdint.h>

#include "U256.h"
#include "Verify.h"

typedef int Residue;

enum {
    RESIDUE_EXACT = 0,
    RESIDUE_LT_HALF = 1,
    RESIDUE_HALF = 2,
    RESIDUE_GT_HALF = 3
};

// Debug spelling of a residue value.
static inline const char *residueName(Residue residue) {
    if (residue == 0) {
        return "EXACT";
    } else if (residue == 1) {
        return "LT_HALF";
    } else if (residue == 2) {
        return "HALF";
    } else if (residue == 3) {
        return "GT_HALF";
    } else {
        return "<<< INVALID RESIDUE >>>";
    }
}

// Residue of a single discarded decimal digit: 0 -> EXACT, 1-4 -> LT_HALF, 5
// -> HALF, 6-9 -> GT_HALF.
static inline Residue residueFromDecimalDigit(int digit) {
    verify("", digit < 10);
    const int DIGIT_MAP = 0xFF954;
    return (DIGIT_MAP >> (digit << 1)) & 3;
}

// Residue classification helpers (the Swift Core/Residue.swift surface). These
// are pure primitive-typed arithmetic over remainders, divisors, and the pow10
// tables -- the Swift file's own comment notes the residue "is defined at the
// primitive layer". They live here (rather than a second core "Residue.h",
// which C's flat header namespace cannot host alongside this one); callers are
// name-identical to the Swift Core calls. Bodies in Residue.c.

// Merges two residues from a single quantity (left = the higher-order
// truncation).
Residue residueMerge(Residue leftResidue, Residue rightResidue);

// The residue of the additive inverse (subtraction) of a value.
Residue residueSubtractionInverse(Residue residue);

// Residue of the remainder of a truncating division. The divPow10 kernels
// classify in place and return Quot*Residue directly (the D17 shape). The
// _pow10 forms look up the 10^pow10 divisor; the _divisor forms take an
// arbitrary divisor (also used by Core's general-division residue).
Residue residueFromRemainderPow10_64(int64_t remainder, int pow10);
Residue residueFromRemainderDivisor_64(int64_t remainder, int64_t divisor);

// Residue of a 128-bit remainder against 10^pow10.
Residue residueFromRemainderPow10_128(int64_t remDw0, int64_t remDw1, int pow10);
Residue residueFromRemainderDivisor_128(int64_t remDw0, int64_t remDw1,
                                        int64_t divDw0, int64_t divDw1);

// Residue of a 256-bit remainder against a 256-bit divisor.
Residue residueFromRemainderDivisor_256(U256 remainder, U256 divisor);

// Residue of truncating an entire decade (all digitLen digits) from a value.
Residue residueFromDecadeWithDigitLen_128(int64_t dw0, int64_t dw1, int digitLen);
Residue residueFromDecadeWithDigitLen_256(U256 u256, int digitLen);

#endif
