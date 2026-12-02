// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL320_H
#define DECIMAL128C_PRIMITIVE_DIVPOW10RECIPMUL320_H

#include "Quot320.h"
#include "U320.h"

// The 320-bit-dividend recipmul divPow10 kernel for the D48 domain: x / 10^k
// with the residue of the discarded digits. Contract: 1 <= k <= 96, x < 10^96
// (every D48 intermediate).
Quot320Residue divPow10_q320res_320_recipmul(U320 x, int k);

// Fixed-k entry points for d48_finalize_320's common drops: a 95-96-digit
// product loses 47 or 48 digits, a 49-digit quotient 1. With k a constant, the
// table reads, the shift amounts and the limb selection fold at compile time.
Quot320Residue divPow10_q320res_320_recipmul_48(U320 x);
Quot320Residue divPow10_q320res_320_recipmul_47(U320 x);
Quot320Residue divPow10_q320res_320_recipmul_1(U320 x);

// x / 10^k with the residue of the discarded digits, 0 <= k <= 96, x < 10^96.
Quot320Residue divPow10_q320res(U320 x, int k);

// As divPow10_q320res, but any k >= 0: beyond 96 the quotient is 0 and x
// (< 10^96 <= 10^(k-1)) is under half a unit unless it is zero.
Quot320Residue divPow10_checked_q320res(U320 x, int k);

#endif
