// SPDX-License-Identifier: MIT
#include "D128StripTrailingZeros.h"

#include <stddef.h> // NULL

#include "U128Strip.h" // strip_s128sc_128, Stripped128StripCount

static int imin(int a, int b) { return (a < b) ? a : b; }

D128 d128_stripTrailingZeros(D128 x, int maxToStrip) {
    return stripTrailingZerosImpl(x, maxToStrip, NULL);
}

D128 d128_stripTrailingZeros_ctx(D128 x, int maxToStrip, Context *ctx) {
    return stripTrailingZerosImpl(x, maxToStrip, ctx);
}

D128 stripTrailingZerosImpl(D128 x, int maxToStrip, Context *ctxnull) {
    (void)ctxnull;
    if (d128_isNAN(x)) {
        return ctxNanOperand1_ctxnull(NULL, x); // propagate, sNaN quieted, no flag
    }
    if (d128_isINF(x)) {
        return x;
    }
    if (d128_isZER(x)) {
        return d128_zero(d128_signFlag(x), 0);
    }
    if (maxToStrip <= 0) {
        return x;
    }
    // FNZ: cap by the upward room in qExp, then strip.
    int xQ = d128_qExp(x);
    int effectiveMax = imin(maxToStrip, 6111 - xQ);
    if (effectiveMax <= 0) {
        return x;
    }
    Stripped128StripCount ss = strip_s128sc_128(x.ubdLo64, d128_hi49(x), effectiveMax);
    if (ss.stripCount == 0) {
        return x;
    }
    return decimalFNZ_64x64(d128_signFlag(x), xQ + ss.stripCount, ss.strippedDw0, ss.strippedDw1);
}
