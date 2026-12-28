// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U128STRIP_H
#define DECIMAL128C_PRIMITIVE_U128STRIP_H

// Trailing-zero decimal-digit stripping (D18, relocated by D20): strips up to
// maxToStrip trailing zero digits from a nonzero c. Bulk removal goes through the
// exact-remainder Barrett pow10 unit in chunks of BARRETT_POW10_MAX; a nonzero
// remainder ends the bulk phase and the dword tail helper finishes the job. The
// trailing-zero count is platform-local (D21).

#include <stdint.h>

#include "Stripped128StripCount.h"

// Strips up to `maxToStrip` trailing zero decimal digits from `c`
// (D18 shape). Bulk removal goes through the
// exact-remainder Barrett pow10 unit in chunks of BARRETT_POW10_MAX;
// a nonzero remainder ends the bulk phase and the dword tail helper
// finishes the job.
Stripped128StripCount strip_s128sc_128(int64_t cDw0, int64_t cDw1, int maxToStrip);

#endif
