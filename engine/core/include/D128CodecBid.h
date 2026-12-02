// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128CODECBID_H
#define DECIMAL128C_CORE_D128CODECBID_H

// BID (Binary Integer Decimal) encode/decode for decimal128, plus a decimal64-BID
// decode (d128_from_bid64).
//
// Unlike DPD, BID stores the coefficient as a plain
// binary integer in the trailing significand T, with the top 3 coefficient
// bits encoded in the G combination field. There is no declet encoding.
//
// 128-bit BID layout (IEEE 754-2019 Section 3.5.2):
//   bit 127:    sign
//   bits 126..110: 17-bit G combination field (encodes biased exponent + top
//                  3 bits of coefficient, or non-finite tag)
//   bits 109..0:  110-bit trailing significand T
//
// Combination field encoding:
//   G[0:1]  = 00,01,10        Case A: exponent MSBs in G[0:9], MSD bits in G[10:12]
//   G[0:3]  = 1100,1101,1110  Case B: exponent MSBs in G[2:11], MSD bits = 100<G12>
//   G[0:4]  = 11110           Infinity
//   G[0:4]  = 11111           NaN (G[5] = signaling flag)

#include "D128.h"
#include "U128.h"

// Encodes a `D128` value into its 128-bit BID representation.
//
// The high 64 bits hold the sign, 17-bit combination field G, and upper 46 bits
// of the 110-bit trailing significand T. The low 64 bits hold the lower 64 bits
// of T.
U128 bid128Encode(D128 d);

// Decodes a `D128` from its 128-bit BID encoding (IEEE 754-2019 Section 3.5.2).
//
// Combination field decoding:
// G[0:1] = 00,01,10        -- Case A: biased exponent E in G[0:9],
// coefficient MSD bits in G[10:12]
// G[0:3] = 1100,1101,1110  -- Case B: biased exponent E in G[2:11],
// coefficient prefix = 100<G12>
// G[0:4] = 11110           -- Infinity (lower bits discarded)
// G[0:4] = 11111           -- NaN; G[5] selects signaling vs quiet,
// T is the payload
//
// Non-canonical finite coefficients (those exceeding 10^34 - 1) are treated as
// zero per the IEEE specification. Non-canonical NaN payloads (>= 10^33) are
// zeroed by `D128.nan`.
D128 bid128Decode(int64_t bidHi, int64_t bidLo);

// Decode a D128 from a 128-bit BID-encoded value.
D128 d128_from_bid128(U128 bid);

// Encode this `D128` into a 128-bit BID-encoded value.
U128 d128_to_bid128(D128 x);

// Decode a D128 from a 64-bit BID-encoded decimal64 value.
D128 bid64Decode(int64_t bid64);

// Decode a D128 from a 64-bit BID-encoded decimal64 value.
D128 d128_from_bid64(int64_t bid64);

#endif
