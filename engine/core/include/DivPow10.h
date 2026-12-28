// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_DIVPOW10_H
#define DECIMAL128C_CORE_DIVPOW10_H

#include "Quot128Residue.h"
#include "Quot256Residue.h"
#include "U128.h"
#include "U256.h"

// The Core divPow10 dispatch: divide a 128- or 256-bit coefficient by 10^pow10,
// returning the quotient and a classified residue. pow10 == 1 uses the divide-by-10
// magic; otherwise a single reciprocal-multiply kernel serves the q128res reductions of
// 128-, 192- and 256-bit dividends (D45/D47/D52). The Barrett q256res chunk loop runs
// only when the quotient is wider than 128 bits (more than 34 digits).

// x / 10^pow10 with the residue of the discarded digits. Requires 1 <= pow10 <
// digitLen(x).
Quot128Residue div_128_pow10_q128res(U128 x, int pow10);

// x / 10^pow10 with the residue of the discarded digits. Tolerant entry point:
// pow10 in 0...13000, in any relation to digitLen(x).
Quot128Residue div_128_pow10_checked_q128res(U128 x, int pow10);

// currently only used by AddWide
Quot256Residue div_256_pow10_q256res(U256 x, int pow10);
Quot128Residue div_256_pow10_q128res(U256 x, int pow10);
Quot256Residue div_256_pow10_checked_q256res(U256 x, int pow10);

#endif
