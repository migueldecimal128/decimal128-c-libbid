// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128CODECDPD_H
#define DECIMAL128C_CORE_D128CODECDPD_H

// DPD (Densely Packed Decimal) encode/decode for decimal128, plus a decimal64-DPD
// decode (d128_from_dpd64). The on-the-wire format is 1 sign bit + 17-bit combination
// field G + 110-bit trailing significand T encoded as 11 declets of 10 bits. The
// declet codec is Cowlishaw's branchless dpd2bcd/bcd2dpd.

#include "D128.h"
#include "U128.h"

// Decodes a 128-bit decimal value from DPD (Densely Packed Decimal) format.
//
// The 128-bit value is split into two 64-bit words, with `dpdHi` holding the
// most significant bits (including the sign, combination field, and upper
// significand) and `dpdLo` holding the lower 64 bits of the significand.
//
// The combination field is decoded as follows:
// - G0-G1 != 11: Case A, leading significand digit 0-7
// - G0-G3 != 1111: Case B, leading significand digit 8-9
// - G0-G4 == 11110: Infinity
// - G0-G4 == 11111: NaN (G5 indicates signaling)
//
// The trailing significand bits are decoded from 11 DPD declets into a
// binary integer, which is then combined with the leading digit to form
// the full coefficient.
D128 dpd128Decode(int64_t dpdHi, int64_t dpdLo);

// Encodes a `D128` value into DPD (Densely Packed Decimal) 128-bit format.
//
// The coefficient is split into three parts:
// - The most significant digit (0..9), encoded directly into the combination field
// - The next 15 digits, encoded as 5 DPD declets into the high significand bits
// - The least significant 18 digits, encoded as 6 DPD declets into the low significand bits
//
// Returned as a `U128`:
// - High 64 bits: sign bit, 17-bit combination field G, and upper 46 bits of T
// - Low 64 bits: lower 64 bits of T
U128 dpd128Encode(D128 d);

// 10-bit DPD declet <-> 0..999 codec (Cowlishaw's tables, branchless).
int64_t dpdDecodeDeclet(int64_t declet);
int64_t dpdEncodeDeclet(int64_t n);

// Decode a D128 from a 128-bit DPD-encoded value.
D128 d128_from_dpd128(U128 dpd);

// Encode this `D128` into a 128-bit DPD-encoded value.
U128 d128_to_dpd128(D128 x);

// Decode a D128 from a 64-bit DPD-encoded decimal64 value.
D128 dpd64Decode(int64_t dpd64);

// Decode a D128 from a 64-bit DPD-encoded decimal64 value.
D128 d128_from_dpd64(int64_t dpd64);

#endif
