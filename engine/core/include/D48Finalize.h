// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48FINALIZE_H
#define DECIMAL128C_CORE_D48FINALIZE_H

// Round a (sign, qExp, coefficient, residue) into a 48-digit D48 (round-half-even):
// one entry, d48_finalize_320, over U320.

#include <stdbool.h>

#include "D48.h"
#include "Residue.h"
#include "U320.h"

// Rounds (sign, qExp, coefficient, residue) into a 48-digit D48
// (ties-to-even): one entry over U320, where D38 has d38_finalize_128 and
// _256.
D48 d48_finalize_320(bool sign, int qExp, U320 coeff, Residue residue);

#endif
