// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128TOTALORDER_H
#define DECIMAL128C_CORE_D128TOTALORDER_H

#include <stdbool.h>

#include "D128.h"

// IEEE 754 Section 5.10 totalOrder, and totalOrderMag on |x| and |y|. Ordering (least
// to greatest):
//   -qNaN < -sNaN < -Inf < -finite < -0 < +0 < +finite < +Inf < +sNaN < +qNaN
// Within a finite cohort: for positives, smaller exponent comes first (1.0 < 1.00);
// for negatives, larger exponent comes first (-1.00 < -1.0). NaNs are ordered by
// payload (sign-adjusted).

// Returns `true` iff `x` totalOrders before-or-equal-to `other`.
bool d128_isTotallyOrdered(D128 x, D128 other);
// Returns `true` iff `|x|` totalOrders before-or-equal-to `|other|`.
bool d128_isTotallyOrderedMag(D128 x, D128 other);

// Internal: returns negative / 0 / positive, like memcmp.
int d128_compareTotal(D128 x, D128 y);
int d128_compareTotalMag(D128 x, D128 y);

#endif
