// SPDX-License-Identifier: MIT
#include "D128TotalOrder.h"

#include <stdint.h>

#include "D128ArithCompare.h" // cmpMagFnzFnz
#include "U128Arith.h"        // cmp_int_128x128
#include "Verify.h"

static int compareTotalMagNonNaN(D128 x, D128 y);
static int compareTotalMagFnzFnz(D128 x, D128 y);
static int compareTotalMagNaN(D128 x, D128 y, bool xNaN, bool yNaN);
static int cmpInt(int a, int b);
static int negateForSign(int cmp, int signMask);

bool d128_isTotallyOrdered(D128 x, D128 other) { return d128_compareTotal(x, other) <= 0; }

bool d128_isTotallyOrderedMag(D128 x, D128 other) { return d128_compareTotalMag(x, other) <= 0; }

int d128_compareTotal(D128 x, D128 y) {
    int xSignMask = d128_signMask(x); // 0 or -1
    int ySignMask = d128_signMask(y);
    if (xSignMask != ySignMask) {
        // x negative, y non-negative -> x first (-1)
        // x non-negative, y negative -> y first (+1)
        return (xSignMask << 1) + 1;
    }
    int cmpMag = d128_compareTotalMag(x, y);
    return negateForSign(cmpMag, xSignMask);
}

int d128_compareTotalMag(D128 x, D128 y) {
    bool xNaN = d128_isNAN(x);
    bool yNaN = d128_isNAN(y);
    if (!xNaN && !yNaN) {
        return compareTotalMagNonNaN(x, y);
    }
    return compareTotalMagNaN(x, y, xNaN, yNaN);
}

static int compareTotalMagNonNaN(D128 x, D128 y) {
    if (d128_isFNZ(x) && d128_isFNZ(y)) {
        return compareTotalMagFnzFnz(x, y);
    }
    if (d128_isINF(x)) {
        return (d128_isINF(y)) ? 0 : 1;
    }
    if (d128_isINF(y)) {
        return -1;
    }
    // FNZ has greater magnitude than ZER.
    if (d128_isFNZ(x)) { return 1; }
    if (d128_isFNZ(y)) { return -1; }
    verify("", d128_isZER(x) && d128_isZER(y));
    return cmpInt(d128_qExp(x), d128_qExp(y));
}

static int compareTotalMagFnzFnz(D128 x, D128 y) {
    int cmpMag = cmpMagFnzFnz(x, y);
    int cmpExp = cmpInt(d128_qExp(x), d128_qExp(y));
    // Equal magnitudes (same cohort) tie-break on exponent. Mask = -1 iff
    // cmpMag == 0, else 0.
    int64_t mask = ~((int64_t)cmpMag | -(int64_t)cmpMag) >> 63;
    return (int)((int64_t)cmpMag | ((int64_t)cmpExp & mask));
}

static int compareTotalMagNaN(D128 x, D128 y, bool xNaN, bool yNaN) {
    verify("", xNaN || yNaN);
    if (!xNaN) { return -1; } // non-NaN < NaN in magnitude
    if (!yNaN) { return 1; }
    // Both NaN. sNaN sorts after qNaN in the positive half (larger magnitude).
    bool xSNAN = d128_isSNAN(x);
    bool ySNAN = d128_isSNAN(y);
    if (xSNAN != ySNAN) {
        return (xSNAN) ? -1 : 1;
    }
    // Same NaN kind: order by payload.
    U128 xPayload = d128_nanPayload(x);
    U128 yPayload = d128_nanPayload(y);
    return cmp_int_128x128(xPayload.dw0, xPayload.dw1, yPayload.dw0, yPayload.dw1);
}

static int cmpInt(int a, int b) {
    if (a < b) { return -1; }
    if (a > b) { return 1; }
    return 0;
}

// (cmp ^ signMask) - signMask: cmp when signMask == 0, -cmp when signMask == -1.
static int negateForSign(int cmp, int signMask) { return (cmp ^ signMask) - signMask; }