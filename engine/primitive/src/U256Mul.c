// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "U256Mul.h"

#include <stdbool.h>
#include <stdint.h>

#include "Native128.h" // DECIMAL128_NATIVE_UINT128 + umulFull / addCarry64
#include "U128.h"
#include "Verify.h"

static void addProduct(uint64_t acc[3], uint64_t a, uint64_t b);
static void shift64(uint64_t acc[3]);

U256 mul_256_128x64(int64_t xDw0, int64_t xDw1, int64_t y) {
    // Consumed only by mulPow10_256_256.
    uint64_t a0 = (uint64_t)xDw0, a1 = (uint64_t)xDw1, b = (uint64_t)y;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 c = (unsigned __int128)a0 * b;
    uint64_t r0 = (uint64_t)c;
    c = (c >> 64) + (unsigned __int128)a1 * b;
    uint64_t r1 = (uint64_t)c;
    uint64_t r2 = (uint64_t)(c >> 64);
    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, 0};
    return r;
#else
    uint64_t h0, h1;
    uint64_t r0 = umulFull_64_64x64(a0, b, &h0);
    uint64_t l1 = umulFull_64_64x64(a1, b, &h1);
    uint64_t r1;
    uint64_t cc = addCarry64(0, l1, h0, &r1);
    uint64_t r2 = h1 + cc;
    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, 0};
    return r;
#endif
}

// Returns the full-width 128*128->256 product.
U256 mul_256_128x128(int64_t xDw0, int64_t xDw1, int64_t yDw0, int64_t yDw1) {
    // By carry columns: each column sum holds at most three 64-bit values plus a
    // tiny carry, so it fits in unsigned __int128.
    uint64_t a0 = (uint64_t)xDw0, a1 = (uint64_t)xDw1;
    uint64_t b0 = (uint64_t)yDw0, b1 = (uint64_t)yDw1;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 p00 = (unsigned __int128)a0 * b0;
    unsigned __int128 p01 = (unsigned __int128)a0 * b1;
    unsigned __int128 p10 = (unsigned __int128)a1 * b0;
    unsigned __int128 p11 = (unsigned __int128)a1 * b1;

    uint64_t r0 = (uint64_t)p00;
    unsigned __int128 c1 = (p00 >> 64) + (uint64_t)p01 + (uint64_t)p10;
    uint64_t r1 = (uint64_t)c1;
    unsigned __int128 c2 = (c1 >> 64) + (p01 >> 64) + (p10 >> 64) + (uint64_t)p11;
    uint64_t r2 = (uint64_t)c2;
    unsigned __int128 c3 = (c2 >> 64) + (p11 >> 64);
    uint64_t r3 = (uint64_t)c3;

    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, (int64_t)r3};
    return r;
#else
    uint64_t p00h, p01h, p10h, p11h;
    uint64_t p00l = umulFull_64_64x64(a0, b0, &p00h);
    uint64_t p01l = umulFull_64_64x64(a0, b1, &p01h);
    uint64_t p10l = umulFull_64_64x64(a1, b0, &p10h);
    uint64_t p11l = umulFull_64_64x64(a1, b1, &p11h);

    uint64_t r0 = p00l;
    // c1 = p00h + p01l + p10l (carry-out 0..2)
    uint64_t c1lo;
    uint64_t k1a = addCarry64(0, p00h, p01l, &c1lo);
    uint64_t k1b = addCarry64(0, c1lo, p10l, &c1lo);
    uint64_t c1carry = k1a + k1b;
    uint64_t r1 = c1lo;
    // c2 = c1carry + p01h + p10h + p11l (carry-out 0..3)
    uint64_t c2lo = c1carry;
    uint64_t k2a = addCarry64(0, c2lo, p01h, &c2lo);
    uint64_t k2b = addCarry64(0, c2lo, p10h, &c2lo);
    uint64_t k2c = addCarry64(0, c2lo, p11l, &c2lo);
    uint64_t c2carry = k2a + k2b + k2c;
    uint64_t r2 = c2lo;
    // c3 = c2carry + p11h (top limb of a 256-bit product: no further carry)
    uint64_t r3 = c2carry + p11h;

    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, (int64_t)r3};
    return r;
#endif
}

U256 mul_256_256x64(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int64_t y) {
    uint64_t a0 = (uint64_t)xDw0, a1 = (uint64_t)xDw1, a2 = (uint64_t)xDw2, a3 = (uint64_t)xDw3;
    uint64_t b = (uint64_t)y;
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 c = (unsigned __int128)a0 * b;
    uint64_t r0 = (uint64_t)c;
    c = (c >> 64) + (unsigned __int128)a1 * b;
    uint64_t r1 = (uint64_t)c;
    c = (c >> 64) + (unsigned __int128)a2 * b;
    uint64_t r2 = (uint64_t)c;
    c = (c >> 64) + (unsigned __int128)a3 * b;
    uint64_t r3 = (uint64_t)c;
    if ((uint64_t)(c >> 64) != 0) {
        impossible("mul_256_256x64 overflow");
    }
    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, (int64_t)r3};
    return r;
#else
    uint64_t h, lo, cc;
    uint64_t r0 = umulFull_64_64x64(a0, b, &h);
    uint64_t carry = h;
    uint64_t r1, r2, r3;
    lo = umulFull_64_64x64(a1, b, &h);
    cc = addCarry64(0, lo, carry, &r1);
    carry = h + cc;
    lo = umulFull_64_64x64(a2, b, &h);
    cc = addCarry64(0, lo, carry, &r2);
    carry = h + cc;
    lo = umulFull_64_64x64(a3, b, &h);
    cc = addCarry64(0, lo, carry, &r3);
    carry = h + cc;
    if (carry != 0) {
        impossible("mul_256_256x64 overflow");
    }
    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, (int64_t)r3};
    return r;
#endif
}

// Returns `x * y`, trapping if the result exceeds 2^256.
U256 mul_256_256x128(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1) {
    // lo = (x0,x1)*y, hi = (x2,x3)*y; result = lo + (hi << 128). The bits of hi above
    // 128 (and any carry past 256) are overflow.
    U256 lo = mul_256_128x128(xDw0, xDw1, yDw0, yDw1);
    U256 hi = mul_256_128x128(xDw2, xDw3, yDw0, yDw1);
    if (((uint64_t)hi.dw2 | (uint64_t)hi.dw3) != 0) {
        impossible("mul_256_256x128 overflow");
    }
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 sum;
    bool c = __builtin_add_overflow(u128_pack(lo.dw2, lo.dw3), u128_pack(hi.dw0, hi.dw1), &sum);
    if (c) {
        impossible("mul_256_256x128 overflow");
    }
    U256 r = {lo.dw0, lo.dw1, (int64_t)(uint64_t)sum, (int64_t)(uint64_t)(sum >> 64)};
    return r;
#else
    uint64_t s0, s1, c;
    c = addCarry64(0, (uint64_t)lo.dw2, (uint64_t)hi.dw0, &s0);
    c = addCarry64(c, (uint64_t)lo.dw3, (uint64_t)hi.dw1, &s1);
    if (c) {
        impossible("mul_256_256x128 overflow");
    }
    U256 r = {lo.dw0, lo.dw1, (int64_t)s0, (int64_t)s1};
    return r;
#endif
}

// Returns `x * y`, trapping if the result exceeds 2^256.
U256 mul_256_256x256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                     int64_t yDw0, int64_t yDw1, int64_t yDw2, int64_t yDw3) {
    // Column accumulator; the overflow trap is conservative -- its consumer
    // mulPow10_256_256 stays inside the supported envelope.
    uint64_t a0 = (uint64_t)xDw0, a1 = (uint64_t)xDw1, a2 = (uint64_t)xDw2, a3 = (uint64_t)xDw3;
    uint64_t b0 = (uint64_t)yDw0, b1 = (uint64_t)yDw1, b2 = (uint64_t)yDw2, b3 = (uint64_t)yDw3;
    uint64_t acc[3] = {0, 0, 0};

#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 p = (unsigned __int128)a0 * b0;
    acc[0] = (uint64_t)p;
    acc[1] = (uint64_t)(p >> 64);
#else
    uint64_t p0h;
    acc[0] = umulFull_64_64x64(a0, b0, &p0h);
    acc[1] = p0h;
#endif
    uint64_t r0 = acc[0];
    shift64(acc);

    addProduct(acc, a1, b0);
    addProduct(acc, a0, b1);
    uint64_t r1 = acc[0];
    shift64(acc);

    addProduct(acc, a2, b0);
    addProduct(acc, a1, b1);
    addProduct(acc, a0, b2);
    uint64_t r2 = acc[0];
    shift64(acc);

    addProduct(acc, a3, b0);
    addProduct(acc, a2, b1);
    addProduct(acc, a1, b2);
    addProduct(acc, a0, b3);
    uint64_t r3 = acc[0];
    shift64(acc);

    addProduct(acc, a3, b1);
    addProduct(acc, a2, b2);
    addProduct(acc, a1, b3);
    addProduct(acc, a3, b2);
    addProduct(acc, a2, b3);
    addProduct(acc, a3, b3);

    if (acc[2] != 0 || acc[0] != 0 || acc[1] != 0) {
        impossible("mul_256_256x256 overflow");
    }
    U256 r = {(int64_t)r0, (int64_t)r1, (int64_t)r2, (int64_t)r3};
    return r;
}

// acc += a*b in a 128-bit running column; didOverflow records a carry out of
// the column.
static void addProduct(uint64_t acc[3], uint64_t a, uint64_t b) {
#if DECIMAL128_NATIVE_UINT128
    unsigned __int128 p = (unsigned __int128)a * b;
    unsigned __int128 lo = (unsigned __int128)acc[0] + (uint64_t)p;
    unsigned __int128 hi = (unsigned __int128)acc[1] + (uint64_t)(p >> 64) + (uint64_t)(lo >> 64);
    acc[0] = (uint64_t)lo;
    acc[1] = (uint64_t)hi;
    acc[2] |= (uint64_t)(hi >> 64);
#else
    uint64_t ph;
    uint64_t pl = umulFull_64_64x64(a, b, &ph);
    uint64_t cLo = addCarry64(0, acc[0], pl, &acc[0]);
    uint64_t cHi1 = addCarry64(0, acc[1], ph, &acc[1]);
    uint64_t cHi2 = addCarry64(0, acc[1], cLo, &acc[1]);
    acc[2] |= (cHi1 | cHi2);
#endif
}

static void shift64(uint64_t acc[3]) {
    acc[0] = acc[1];
    acc[1] = 0;
}
