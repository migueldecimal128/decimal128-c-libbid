// SPDX-License-Identifier: MIT
#include "U256Double.h"

#include <string.h> // memcpy (bit reinterpret)

#include "CalcBitLenDigitLen.h"   // bitLen_int_256
#include "U128Arith.h" // fromLoHi_128_64x64, shl_128_128
#include "U256.h"

// x * 2^n built by constructing the power of two directly -- no libm
// dependency. n must keep n + 1023 inside the double exponent field
// (0 < n + 1023 < 2047), which holds for every bit index of a U256.
static inline double scalb2(double x, int n) {
    uint64_t bits = (uint64_t)(n + 1023) << 52;
    double p;
    memcpy(&p, &bits, sizeof p);
    return x * p;
}

double u256ToFloorDouble(U256 x) {
    int bitLen = bitLen_int_256(x.dw0, x.dw1, x.dw2, x.dw3);
    if (bitLen == 0) {
        return 0.0;
    }
    int hiBitLen = (bitLen < 53) ? bitLen : 53;
    int hiBitIndex = bitLen - hiBitLen;
    // After dropping the low hiBitIndex bits, <=53 bits remain -- all in dw0.
    U256 topBits = shr_256_256(x.dw0, x.dw1, x.dw2, x.dw3, hiBitIndex);
    double hiBits = (double)(uint64_t)topBits.dw0;
    return scalb2(hiBits, hiBitIndex);
}

U128 u128FromDouble(double d) {
    uint64_t bits;
    memcpy(&bits, &d, sizeof bits);
    int exp = (int)((bits >> 52) & 0x7FF) - 1023;
    if (exp < 0) {
        return fromLoHi_128_64x64(0, 0);
    }
    uint64_t significand = (bits & ((UINT64_C(1) << 52) - 1)) | (UINT64_C(1) << 52);
    if (exp <= 52) {
        return fromLoHi_128_64x64((int64_t)(significand >> (52 - exp)), 0);
    }
    return shl_128_128((int64_t)significand, 0, exp - 52);
}
