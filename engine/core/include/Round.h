// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_ROUND_H
#define DECIMAL128C_CORE_ROUND_H

// The five IEEE 754 rounding directions plus two GDAS extensions (round-up and
// round-05up), and the rounding decisions as branchless packed-table lookups:
// needsRoundUp (round/sticky -> up?), the magnitude-space direction remap
// (forMagnitude), and the overflow/underflow collapse predicates. The direction codes
// are load-bearing: they index the packed bit-tables (CrossPlatformArchitecture.md
// Section 6.4), so do not reorder.
//
// Round-05up never reaches the tables: each operation's entry sends it to a cold
// route that rounds toward zero and then fixes the last digit (Round05Up.h), so the
// predicates below accept codes 0..5 only.
//
// In C: the value is a plain int (CrossPlatformArchitecture.md Section 6.3).

#include <stdbool.h>

#include "Residue.h"

typedef int Round;

enum {
    ROUND_TIES_TO_EVEN = 0,
    ROUND_TIES_TO_AWAY = 1,
    ROUND_TOWARD_ZERO = 2,
    ROUND_TOWARD_POSITIVE = 3,
    ROUND_TOWARD_NEGATIVE = 4,
    // GDAS round-up: away from zero whenever any discarded digit is nonzero.
    ROUND_AWAY_FROM_ZERO = 5,
    // GDAS round-05up: away from zero only when the kept last digit is 0 or 5.
    ROUND_05_UP = 6
};

// The rounding direction to apply to the magnitude of a value with this sign:
// towardPositive/towardNegative swap on a negative sign; the rest are unchanged.
// For callers that compute on |x| and reattach the sign afterwards.
Round forMagnitude(Round roundingCode, bool sign);

// Whether a truncated magnitude rounds up under this direction, given the
// result sign, the parity of the retained low digit, and the discarded
// residue.
bool needsRoundUp(Round rounding, bool sign, bool isOdd, Residue residue);

// Whether overflow under this rounding direction produces infinity (vs. the
// largest representable finite magnitude).
bool roundingOverflowsToInfinity(Round rounding, bool sign);

// Whether underflow under this rounding direction collapses to zero
// (vs. the smallest representable subnormal magnitude).
//
// | Rounding direction | Result    |
// |--------------------|-----------|
// | `tiesToEven`       | `true`    |
// | `tiesToAway`       | `true`    |
// | `towardZero`       | `true`    |
// | `towardPositive`   | `sign`    |
// | `towardNegative`   | `!sign`   |
// | `awayFromZero`     | `false`   |
//
// ## Encoding
//
// Branchless via a packed lookup. Each rounding mode is assigned a 4-bit
// nybble; within a nybble:
//
//     bit 0 = answer when sign = false
//     bit 1 = answer when sign = true
//     bits 2, 3 = unused (zero)
//
// Per-mode nybble values:
//
// | Mode (code)          | sign=false | sign=true | nybble |
// |----------------------|------------|-----------|--------|
// | `tiesToEven`     (0) | 1          | 1         | `0x3`  |
// | `tiesToAway`     (1) | 1          | 1         | `0x3`  |
// | `towardZero`     (2) | 1          | 1         | `0x3`  |
// | `towardPositive` (3) | 0          | 1         | `0x2`  |
// | `towardNegative` (4) | 1          | 0         | `0x1`  |
// | `awayFromZero`   (5) | 0          | 0         | `0x0`  |
//
// Nybbles are packed with code 0 in the lowest nybble:
//
//     code:     5     4     3     2     1     0
//     nybble:  0x0   0x1   0x2   0x3   0x3   0x3
//     table = 0x012333
//
// Lookup is `(table >> (code * 4 + signBit)) & 1`.
bool roundingUnderflowsToZero(Round rounding, bool sign);

#endif
