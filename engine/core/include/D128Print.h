// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128PRINT_H
#define DECIMAL128C_CORE_D128PRINT_H

// decimal128 to-string formatting. `d128_format` is the boundary entry. Its style codes
// are the canonical package-boundary values, consistent with the Int-only Core
// boundary: FORMAT_AUTO, the GDAS to-scientific form (plain when the exponent is <= 0
// and the adjusted exponent is >= -6, scientific otherwise); FORMAT_EXPONENTIAL;
// FORMAT_ENGINEERING; and FORMAT_COEFFICIENT_QEXP, the raw coefficient and qExp.

#include "D128.h"

// Format-style selector codes for d128_format (the canonical boundary names).
#define FORMAT_AUTO 0             // GDAS to-scientific (auto plain/scientific)
#define FORMAT_EXPONENTIAL 1      // always exponential
#define FORMAT_ENGINEERING 2      // GDAS engineering (exponent multiple of 3)
#define FORMAT_COEFFICIENT_QEXP 3 // raw "coefficient E qExp" cohort form

// Renders `x` as text in `formatStyle`, one of the `FORMAT_*` styles. Writes into
// `out` (NUL-terminated; `out` must hold >= 64 bytes) and returns the string
// length.
int d128_format(D128 x, int formatStyle, char *out);

#endif
