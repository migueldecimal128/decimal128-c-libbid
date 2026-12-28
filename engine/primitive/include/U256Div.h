// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U256DIV_H
#define DECIMAL128C_PRIMITIVE_U256DIV_H

#include "Quot128Rem128.h"
#include "Quot128Residue.h"
#include "Quot256Rem128.h"
#include "U128.h"
#include "U256.h"

// 256-bit division dispatch: fast paths for narrow divisors and narrow dividends,
// otherwise Moller-Granlund reciprocal division (U256DivMG). The divider behind the
// D128 divide (u256DivResidue_128) and the sqrt wide-quotient consumer.

// Returns `(x / y, x % y)`.
Quot256Rem128 u256DivRem128(U256 x, U128 y);

// As u256DivRem128, asserting the quotient fits in 128 bits.
Quot128Rem128 u256DivRem_128(U256 x, U128 y);

// x / y with the residue of the discarded remainder (128-bit divisor; the
// quotient fits in 128 bits). The divider behind D128 divide.
Quot128Residue u256DivResidue_128(U256 x, U128 y);

#endif
