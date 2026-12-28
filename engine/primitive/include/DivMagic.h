// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_DIVMAGIC_H
#define DECIMAL128C_PRIMITIVE_DIVMAGIC_H

// The magic divide-by-10 (D19): a fixed-reciprocal high-word multiply (the barrettStep
// pattern with a hardcoded constant), returning the quotient and the residue of the
// single discarded digit.

#include <stdint.h>

#include "Quot128Residue.h"

// Divides by 10 via a fixed-reciprocal multiply (the `barrettStep`
// pattern with a hardcoded constant), returning quotient and the
// residue of the single discarded digit.
Quot128Residue div1e1_q128res_128_magic(int64_t xDw0, int64_t xDw1);

#endif
