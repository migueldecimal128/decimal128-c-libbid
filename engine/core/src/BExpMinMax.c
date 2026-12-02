// SPDX-License-Identifier: MIT
#include "BExpMinMax.h"

#include <stdint.h>

// Fixed-point log2(10) bounds at 2^32: LOG2_10_FLOOR/2^32 <= log2(10) <= CEIL/2^32.
static const int64_t LOG2_10_FLOOR = INT64_C(14267572564);
static const int64_t LOG2_10_CEIL = INT64_C(14267572565);

int calcBExpMin(int bitLen, int qExp) {
    int64_t bitLenNonZeroMask = (int64_t)(0 - bitLen) >> 63; // 0 if bitLen==0 else -1
    int64_t bitLenLess1 = (int64_t)bitLen - 1;

    // Arithmetic right shift floors for both signs; q >= 0 uses FLOOR, q < 0
    // uses CEIL (both stay <= the true value).
    int64_t scaledFloor = ((int64_t)qExp * LOG2_10_FLOOR) >> 32;
    int64_t scaledCeil = ((int64_t)qExp * LOG2_10_CEIL) >> 32;

    int64_t bExpMinWhenPos = (bitLenLess1 + scaledFloor) & bitLenNonZeroMask;
    int64_t bExpMinWhenNeg = (bitLenLess1 + scaledCeil) & bitLenNonZeroMask;

    int64_t signMask = (int64_t)qExp >> 63;
    int64_t bExpMin = (bExpMinWhenNeg & signMask) | (bExpMinWhenPos & ~signMask);
    return (int)bExpMin;
}

int calcBExpMax(int bitLen, int qExp) {
    int64_t bitLenNonZeroMask = (int64_t)(0 - bitLen) >> 63;

    // ceil(x) = -floor(-x): negate the constants before the shift, subtract after.
    int64_t scaledNegCeil = ((int64_t)qExp * (0 - LOG2_10_CEIL)) >> 32;
    int64_t scaledNegFloor = ((int64_t)qExp * (0 - LOG2_10_FLOOR)) >> 32;

    int64_t bExpMaxWhenPos = ((int64_t)bitLen - scaledNegCeil - 1) & bitLenNonZeroMask;
    int64_t bExpMaxWhenNeg = ((int64_t)bitLen - scaledNegFloor - 1) & bitLenNonZeroMask;

    int64_t signMask = (int64_t)qExp >> 63;
    int64_t bExpMax = (bExpMaxWhenNeg & signMask) | (bExpMaxWhenPos & ~signMask);
    return (int)bExpMax;
}
