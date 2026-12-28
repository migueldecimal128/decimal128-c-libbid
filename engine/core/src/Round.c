// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "Round.h"

#include <stdint.h>

#include "Verify.h"

// Packed bias table for needsRoundUp, eight bits per rounding code, indexed by
// (code << 3) + residue, with the isOdd bit OR'd into bit 2 of each group:
//
//   code 0 (TIES_TO_EVEN)     0x08
//   code 1 (TIES_TO_AWAY)     0x0C
//   code 2 (TOWARD_ZERO)      0x00
//   code 3 (TOWARD_POSITIVE)  0x0E
//   code 4 (TOWARD_NEGATIVE)  0x00
//   code 5 (AWAY_FROM_ZERO)   0x0E
//
// ROUND_05_UP (code 6) has no entry: it never reaches the rounding engine. Each
// operation's entry sends it to a cold route that rounds toward zero and then
// fixes the last digit (Round05Up.h).
static const int64_t ULP_BIAS_MAP = INT64_C(0x0E000E000C08);

static int64_t ulpBias(Round rounding, bool isOdd, Residue residue);

bool needsRoundUp(Round rounding, bool sign, bool isOdd, Residue residue) {
    verify("", rounding != ROUND_05_UP);
    return ulpBias(forMagnitude(rounding, sign), isOdd, residue) != 0;
}

// Bias for the magnitude-mapped rounding direction: 1 if the truncated value
// rounds up, 0 otherwise.
static int64_t ulpBias(Round roundingCode, bool isOdd, Residue residue) {
    // biasMapEvenOdd is a non-negative packed bit-table and bitIndex < 64, so a plain
    // shift gives the bit extraction without a trap.
    verify("", (residue & ~3) == 0);
    int64_t biasMapEvenOdd = ULP_BIAS_MAP | ((int64_t)((isOdd) ? 1 : 0) << 2);
    int bitIndex = (roundingCode << 3) + residue;
    int64_t roundingMapShifted = biasMapEvenOdd >> bitIndex;
    int64_t bias = roundingMapShifted & 1;
    return bias;
}

// Returns the rounding-direction code to apply when operating on the
// magnitude of a signed value with this rounding direction.
//
// For sign-magnitude representations, arithmetic is performed on the
// unsigned magnitude with the sign reattached at the end. This requires
// mapping the original (signed-space) rounding direction to an equivalent
// direction in magnitude space:
//
// | Direction          | Positive sign | Negative sign     |
// |--------------------|---------------|-------------------|
// | `tiesToEven`       | unchanged     | unchanged         |
// | `tiesToAway`       | unchanged     | unchanged         |
// | `towardZero`       | unchanged     | unchanged         |
// | `towardPositive`   | unchanged     | `towardNegative`  |
// | `towardNegative`   | unchanged     | `towardPositive`  |
// | `awayFromZero`     | unchanged     | unchanged         |
//
// Rounding toward +inf on a negative value moves toward zero in magnitude
// space -- equivalent to rounding toward -inf on the magnitude. The two
// directional rules swap; the sign-symmetric rules are unchanged.
//
// Operates on raw codes (in and out): the result immediately indexes the
// ulp-bias table in `ulpBias`, so composing in `Int` space avoids an
// enum round-trip in the hot path.
//
// ## Encoding
//
// Branchless via a packed lookup. The map holds 4-bit nybbles indexed by
// `(sign ? 8 : 0) | code`:
//
//   Positive sign (indices 0..5):  identity map (low 32 bits)
//   Negative sign (indices 8..13): swap of 3 and 4 (high 32 bits)
//
// - Parameter sign: `true` if the operand is negative, `false` if positive.
Round forMagnitude(Round roundingCode, bool sign) {
    const int64_t magnitudeMap = INT64_C(0x0053421000543210);
    int index = ((sign) ? 8 : 0) | roundingCode;
    int shift = index << 2; // index * 4
    return (Round)((magnitudeMap >> shift) & 0xF);
}

// Whether overflow under this rounding direction produces infinity
// (vs. the largest representable finite value).
//
// | Rounding direction | Result    |
// |--------------------|-----------|
// | `tiesToEven`       | `true`    |
// | `tiesToAway`       | `true`    |
// | `towardZero`       | `false`   |
// | `towardPositive`   | `!sign`   |
// | `towardNegative`   | `sign`    |
// | `awayFromZero`     | `true`    |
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
// | `towardZero`     (2) | 0          | 0         | `0x0`  |
// | `towardPositive` (3) | 1          | 0         | `0x1`  |
// | `towardNegative` (4) | 0          | 1         | `0x2`  |
// | `awayFromZero`   (5) | 1          | 1         | `0x3`  |
//
// Nybbles are packed with code 0 in the lowest nybble:
//
//     code:     5     4     3     2     1     0
//     nybble:  0x3   0x2   0x1   0x0   0x3   0x3
//     table = 0x321033
//
// Lookup is `(table >> (code * 4 + signBit)) & 1`.
bool roundingOverflowsToInfinity(Round rounding, bool sign) {
    verify("", rounding != ROUND_05_UP);
    const int table = 0x321033;
    int signBit = (sign) ? 1 : 0;
    int shift = (rounding << 2) + signBit;
    return ((table >> shift) & 1) != 0;
}

bool roundingUnderflowsToZero(Round rounding, bool sign) {
    verify("", rounding != ROUND_05_UP);
    const int table = 0x12333;
    int signBit = (sign) ? 1 : 0;
    int shift = (rounding << 2) + signBit;
    return ((table >> shift) & 1) != 0;
}
