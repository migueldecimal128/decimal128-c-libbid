// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128LOGD48_H
#define DECIMAL128C_CORE_D128LOGD48_H

#include <stdbool.h>

#include "D128.h"
#include "D48.h"

// ln / log10 over the 48-digit D48 domain: argument reduction x = k * 10^e,
// square-root reduction until |c' - 1| < 0.02, then the [11/12] Pade kernel
// (D48LogConstants).

// D128 -> D48, exact: a 34-digit coefficient fits the low two limbs.
static inline D48 d48_fromD128(D128 x, bool sign) {
    return d48_fromSignQExp_64x64x64(sign, d128_qExp(x), x.ubdLo64, d128_hi49(x), 0);
}

// P(z)/Q(z) by Horner's method with fused multiply-adds. Shared by the
// ln/log10 and exp/exp10 kernels.
D48 d48_padeEval(D48 zArg, const D48 *P, int pCount, const D48 *Q, int qCount);

// The 48-digit ln / log10 of a positive finite-nonzero value, before lowering to
// D128; pow consumes it directly so y * log10(x) keeps full precision. `xd` is
// the sign-stripped operand.
D48 d48_logMagnitude(D48 xd, bool isLog10);

#endif
