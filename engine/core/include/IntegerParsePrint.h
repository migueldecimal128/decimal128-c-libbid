// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_INTEGERPARSEPRINT_H
#define DECIMAL128C_CORE_INTEGERPARSEPRINT_H

#include <stdint.h>

#include "U128.h"

// Integer-to-ASCII rendering for the print routines: 64- and 128-bit magnitudes via
// reciprocal-multiply digit extraction, 8 digits at a time, then the tail. Print-only,
// despite the name. The magic constants divide by powers of 10; dwords are signed
// int64_t, and sign-bit-set constants are written from the unsigned value they
// represent.
//
// In C: the scratch is a uint8_t[64] (no heap, CrossPlatformArchitecture.md Section
// 4.7.2). Each renderer writes the low digitPrintCount decimal digits of value into
// ascii, right-aligned, ending just before (off + digitPrintCount).

void uIntToASCII(int digitPrintCount, int u, uint8_t *ascii, int off);
// Render the low `digitPrintCount` decimal digits of `value` into `ascii`
// starting at `off`. Returns `digitPrintCount`.
void u64ToASCII(int digitPrintCount, int64_t value, uint8_t *ascii, int off);
// Render the low `digitPrintCount` decimal digits of `value` into `ascii`
// starting at `off`. Returns `digitPrintCount`.
void u128ToASCII(int digitPrintCount, U128 value, uint8_t *ascii, int off);
void renderTailDigitsBeforeIndex(int renderDigitCount, int64_t value, uint8_t *ascii, int offMaxx);

#endif
