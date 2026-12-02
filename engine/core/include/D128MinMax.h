// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128MINMAX_H
#define DECIMAL128C_CORE_D128MINMAX_H

#include "Context.h"
#include "D128.h"

// IEEE 754-2019 Section 5.3.1 minimum / maximum operations. Eight variants from three
// orthogonal axes:
//   - min vs max
//   - numeric vs not (numeric: NaN treated as missing operand)
//   - magnitude vs not (compare |x| vs |y|; numeric value used to break ties)
// On magnitude ties, the numeric-value comparison determines the result (e.g.
// minimumMagnitude(-3, +3) returns -3). On numeric-value ties between distinct cohorts
// or signed zeros, totalOrder breaks the tie. These quiet forms raise no flags, even on
// a signaling NaN; the _ctx forms in D128CtxMinMax add flag observability.

D128 d128_minimum(D128 x, D128 y);
D128 d128_maximum(D128 x, D128 y);
D128 d128_minimumNumber(D128 x, D128 y);
D128 d128_maximumNumber(D128 x, D128 y);
D128 d128_minimumMagnitude(D128 x, D128 y);
D128 d128_maximumMagnitude(D128 x, D128 y);
D128 d128_minimumMagnitudeNumber(D128 x, D128 y);
D128 d128_maximumMagnitudeNumber(D128 x, D128 y);

#endif
