// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "MulPow10.h"

#include "PrimitiveTables.h"
#include "U128Arith.h"
#include "U256.h"
#include "U256Mul.h"
#include "Verify.h"

// Returns the low 128 bits of x * 10^pow10 (wrapping).
U128 mulPow10_128_128(int64_t xDw0, int64_t xDw1, int pow10) {
    return mul_128_128x128(xDw0, xDw1, pow10_128_dw0(pow10), pow10_128_dw1(pow10));
}

// Returns x * 10^pow10 as a U256, trapping where the result must fit.
U256 mulPow10_256_128(int64_t xDw0, int64_t xDw1, int pow10) {
    if (pow10 <= 38) {
        return mul_256_128x128(xDw0, xDw1, pow10_128_dw0(pow10), pow10_128_dw1(pow10));
    } else if (pow10 <= 77) {
        int b = pow10 - 39;
        return mul_256_256x128(pow10_256_dw0(b), pow10_256_dw1(b), pow10_256_dw2(b),
                               pow10_256_dw3(b), xDw0, xDw1);
    } else {
        impossible("mulPow10: pow10 exceeds maximum of 77");
    }
}

// Returns x * 10^pow10, trapping where the result must fit.
U256 mulPow10_256_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int pow10) {
    bool hiZero = (xDw2 | xDw3) == 0;
    if (pow10 <= 0) {
        demand("", pow10 >= 0);
        U256 r = {.dw0 = xDw0, .dw1 = xDw1, .dw2 = xDw2, .dw3 = xDw3};
        return r;
    }
    if (pow10 <= 19) {
        int64_t p64 = pow10_128_dw0(pow10); // 10^19 < 2^64: high dword is zero
        if (hiZero) {
            return mul_256_128x64(xDw0, xDw1, p64);
        }
        return mul_256_256x64(xDw0, xDw1, xDw2, xDw3, p64);
    }
    if (pow10 <= 38) {
        int64_t lo = pow10_128_dw0(pow10), hi = pow10_128_dw1(pow10);
        if (hiZero) {
            return mul_256_128x128(xDw0, xDw1, lo, hi);
        }
        return mul_256_256x128(xDw0, xDw1, xDw2, xDw3, lo, hi);
    }
    if (pow10 <= 77) {
        int b = pow10 - 39;
        if (hiZero) {
            if (xDw1 == 0) {
                return mul_256_256x64(pow10_256_dw0(b), pow10_256_dw1(b), pow10_256_dw2(b),
                                      pow10_256_dw3(b), xDw0);
            }
            return mul_256_256x128(pow10_256_dw0(b), pow10_256_dw1(b), pow10_256_dw2(b),
                                   pow10_256_dw3(b), xDw0, xDw1);
        }
        return mul_256_256x256(xDw0, xDw1, xDw2, xDw3, pow10_256_dw0(b), pow10_256_dw1(b),
                               pow10_256_dw2(b), pow10_256_dw3(b));
    }
    impossible("mulPow10: pow10 exceeds maximum of 77");
}
