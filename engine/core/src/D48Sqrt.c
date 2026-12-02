// SPDX-License-Identifier: MIT
#include "D48Sqrt.h"

#include "D48Finalize.h" // d48_finalize_320
#include "U320Sqrt.h"    // sqrtFloorScaled48
#include "Verify.h"

D48 d48_sqrt(D48 x) {
    if (d48_isZero(x)) {
        // sqrt(+-0) = +0 with halved exponent; the internal domain has no -0.
        return d48_fromSignQExp_64x64x64(false, d48_qExp(x) >> 1, 0, 0, 0);
    }
    verify("", !d48_signFlag(x));
    SqrtFloor48 f = sqrtFloorScaled48(d48_u160(x), d48_qExp(x), d48_digitLen(x));
    return d48_finalize_320(false, f.resultQExp, f.s, f.residue);
}
