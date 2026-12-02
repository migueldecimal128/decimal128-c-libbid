// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D48ADDSUB_H
#define DECIMAL128C_CORE_D48ADDSUB_H

#include <stdbool.h>

#include "D48.h"

// D48 add/subtract (ties-to-even, no flags). Mirrors D38AddSub: aligns
// operands by exponent, folding the smaller operand's shifted-out digits into a
// residue, then routes through d48_finalize_320. Intermediates are U320.
D48 d48_add(D48 x, D48 y);
D48 d48_subtract(D48 x, D48 y);

// |m| - |s| with sign zSign, for qExp(m) != qExp(s) and |m| > |s|.
D48 d48_subMagUnalignedFnzFnz(bool zSign, D48 m, D48 s);

#endif
