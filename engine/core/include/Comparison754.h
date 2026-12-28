// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_COMPARISON754_H
#define DECIMAL128C_CORE_COMPARISON754_H

// Comparison754 is the Core's compare currency (used by the compare cores and the IEEE
// 754 predicate family). Its values ARE the tri-state boundary codes (LT = 0, EQ = 1,
// GT = 2, UNORDERED = 3), so the cores cross the wrapper/core boundary with the raw
// value -- no mapping table, no conversion. The CMP754_* constants are the single point
// that names those codes for callers of the `d128_cmp754Quiet*` Int API, so the two
// can never drift.
//
// In C: the value is a plain int (CrossPlatformArchitecture.md Section 6.3); the enum
// names the codes.

#include "Verify.h"

typedef int Comparison754;

enum {
    CMP754_LT = 0,
    CMP754_EQ = 1,
    CMP754_GT = 2,
    CMP754_UNORDERED = 3
};

// Maps a signum (-1/0/1) to LT/EQ/GT by shifting it into the raw-value domain
// (signum + 1). Never yields UNORDERED -- that is set explicitly on the NaN
// path.
static inline Comparison754 comparison754_fromSignum(int signum) {
    verify("", signum >= -1 && signum <= 1);
    return signum + 1;
}

#endif
