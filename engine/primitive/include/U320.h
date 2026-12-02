// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U320_H
#define DECIMAL128C_PRIMITIVE_U320_H

#include <stdbool.h>
#include <stdint.h>

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Tier0.h"  // clz_int_64
#include "Verify.h" // verify, impossible

// U192 and U320, the D48 domain's integer types: U192 holds a D48 coefficient as a
// value (< 10^48 < 2^160, three limbs); U320 holds every D48 intermediate (< 10^96 <
// 2^320, five limbs). Both mirror U256: signed int64_t limb fields in ascending order
// (D23), with the arithmetic on unsigned 64-bit limbs.
//
// In C: everything in this header works on 64-bit limbs, so one body serves both
// 128-bit backends (Native128.h); the multiplies (U320Mul.h) and the divides are where
// native and synth bodies differ.

typedef struct {
    int64_t dw0;
    int64_t dw1;
    int64_t dw2;
} U192;

typedef struct {
    int64_t dw0;
    int64_t dw1;
    int64_t dw2;
    int64_t dw3;
    int64_t dw4;
} U320;

// MARK: - Construction (Swift: the U192 / U320 initializers, .u192, .isZero)

PRIM_ALWAYS_INLINE U192 u192_fromDw0(int64_t dw0) {
    U192 r = {.dw0 = dw0, .dw1 = 0, .dw2 = 0};
    return r;
}

PRIM_ALWAYS_INLINE U320 u320_fromDw0(int64_t dw0) {
    U320 r = {.dw0 = dw0, .dw1 = 0, .dw2 = 0, .dw3 = 0, .dw4 = 0};
    return r;
}

// Widen a U192 (zero-extended).
PRIM_ALWAYS_INLINE U320 u320_fromU192(U192 x) {
    U320 r = {.dw0 = x.dw0, .dw1 = x.dw1, .dw2 = x.dw2, .dw3 = 0, .dw4 = 0};
    return r;
}

// Narrow to a U192; the value must fit (dw3 == dw4 == 0).
PRIM_ALWAYS_INLINE U192 u320_toU192(U320 x) {
    verify("U320 does not fit 192 bits", (x.dw3 | x.dw4) == 0);
    U192 r = {.dw0 = x.dw0, .dw1 = x.dw1, .dw2 = x.dw2};
    return r;
}

PRIM_ALWAYS_INLINE bool isZero_bool_192(U192 x) { return (x.dw0 | x.dw1 | x.dw2) == 0; }

PRIM_ALWAYS_INLINE bool isZero_bool_320(U320 x) { return (x.dw0 | x.dw1 | x.dw2 | x.dw3 | x.dw4) == 0; }

// MARK: - Compare, bit length

// -1, 0 or 1 as x <, ==, > y (unsigned).
PRIM_ALWAYS_INLINE int cmp_int_320x320(U320 x, U320 y) {
    if (x.dw4 != y.dw4) { return ((uint64_t)x.dw4 < (uint64_t)y.dw4) ? -1 : 1; }
    if (x.dw3 != y.dw3) { return ((uint64_t)x.dw3 < (uint64_t)y.dw3) ? -1 : 1; }
    if (x.dw2 != y.dw2) { return ((uint64_t)x.dw2 < (uint64_t)y.dw2) ? -1 : 1; }
    if (x.dw1 != y.dw1) { return ((uint64_t)x.dw1 < (uint64_t)y.dw1) ? -1 : 1; }
    if (x.dw0 != y.dw0) { return ((uint64_t)x.dw0 < (uint64_t)y.dw0) ? -1 : 1; }
    return 0;
}

// x < y (unsigned). Swift: U320's `<`.
PRIM_ALWAYS_INLINE bool isLt_bool_320x320(U320 x, U320 y) { return cmp_int_320x320(x, y) < 0; }

// Number of significant bits; 0 for x == 0.
PRIM_ALWAYS_INLINE int bitLen_int_320(U320 x) {
    if (x.dw4 != 0) { return 320 - clz_int_64(x.dw4); }
    if (x.dw3 != 0) { return 256 - clz_int_64(x.dw3); }
    if (x.dw2 != 0) { return 192 - clz_int_64(x.dw2); }
    if (x.dw1 != 0) { return 128 - clz_int_64(x.dw1); }
    return 64 - clz_int_64(x.dw0);
}

// Limb length: 0 for x == 0, else 1 + the index of the top nonzero limb.
PRIM_ALWAYS_INLINE int limbLen_320(U320 x) {
    if (x.dw4 != 0) { return 5; }
    if (x.dw3 != 0) { return 4; }
    if (x.dw2 != 0) { return 3; }
    if (x.dw1 != 0) { return 2; }
    return (x.dw0 != 0) ? 1 : 0;
}

// MARK: - Shifts
//
// Straight-line: pick the limbs by whole-limb shift q (a switch, no loop or
// stack array), then shift by s = n & 63 with the double-shift trick
// (v >> s | (w << 1) << (63 - s)), which needs no s == 0 special case.

// The five limbs of x moved down by q whole limbs (zero-filled).
PRIM_ALWAYS_INLINE void limbsDown_320(U320 x, int q, uint64_t a[5]) {
    uint64_t x0 = (uint64_t)x.dw0, x1 = (uint64_t)x.dw1, x2 = (uint64_t)x.dw2;
    uint64_t x3 = (uint64_t)x.dw3, x4 = (uint64_t)x.dw4;
    if (q == 0) {
        a[0] = x0;
        a[1] = x1;
        a[2] = x2;
        a[3] = x3;
        a[4] = x4;
    } else if (q == 1) {
        a[0] = x1;
        a[1] = x2;
        a[2] = x3;
        a[3] = x4;
        a[4] = 0;
    } else if (q == 2) {
        a[0] = x2;
        a[1] = x3;
        a[2] = x4;
        a[3] = 0;
        a[4] = 0;
    } else if (q == 3) {
        a[0] = x3;
        a[1] = x4;
        a[2] = 0;
        a[3] = 0;
        a[4] = 0;
    } else {
        a[0] = x4;
        a[1] = 0;
        a[2] = 0;
        a[3] = 0;
        a[4] = 0;
    }
}

// The five limbs of x moved up by q whole limbs (zero-filled).
PRIM_ALWAYS_INLINE void limbsUp_320(U320 x, int q, uint64_t a[5]) {
    uint64_t x0 = (uint64_t)x.dw0, x1 = (uint64_t)x.dw1, x2 = (uint64_t)x.dw2;
    uint64_t x3 = (uint64_t)x.dw3, x4 = (uint64_t)x.dw4;
    if (q == 0) {
        a[0] = x0;
        a[1] = x1;
        a[2] = x2;
        a[3] = x3;
        a[4] = x4;
    } else if (q == 1) {
        a[0] = 0;
        a[1] = x0;
        a[2] = x1;
        a[3] = x2;
        a[4] = x3;
    } else if (q == 2) {
        a[0] = 0;
        a[1] = 0;
        a[2] = x0;
        a[3] = x1;
        a[4] = x2;
    } else if (q == 3) {
        a[0] = 0;
        a[1] = 0;
        a[2] = 0;
        a[3] = x0;
        a[4] = x1;
    } else {
        a[0] = 0;
        a[1] = 0;
        a[2] = 0;
        a[3] = 0;
        a[4] = x0;
    }
}

// x << n, 0 <= n < 320; bits shifted past 2^320 must be zero.
PRIM_ALWAYS_INLINE U320 shl_320_320(U320 x, int n) {
    verify("", (n >= 0) && (n < 320));
    verify("shl_320_320 overflow", (n == 0) || (bitLen_int_320(x) + n <= 320));
    uint64_t a[5];
    limbsUp_320(x, n >> 6, a);
    unsigned s = (unsigned)(n & 63);
    unsigned t = 63 - s;
    U320 r = {.dw4 = (int64_t)((a[4] << s) | ((a[3] >> 1) >> t)),
              .dw3 = (int64_t)((a[3] << s) | ((a[2] >> 1) >> t)),
              .dw2 = (int64_t)((a[2] << s) | ((a[1] >> 1) >> t)),
              .dw1 = (int64_t)((a[1] << s) | ((a[0] >> 1) >> t)),
              .dw0 = (int64_t)(a[0] << s)};
    return r;
}

// x >> n, 0 <= n < 320.
PRIM_ALWAYS_INLINE U320 shr_320_320(U320 x, int n) {
    verify("", (n >= 0) && (n < 320));
    uint64_t a[5];
    limbsDown_320(x, n >> 6, a);
    unsigned s = (unsigned)(n & 63);
    unsigned t = 63 - s;
    U320 r = {.dw4 = (int64_t)(a[4] >> s),
              .dw3 = (int64_t)((a[3] >> s) | ((a[4] << 1) << t)),
              .dw2 = (int64_t)((a[2] >> s) | ((a[3] << 1) << t)),
              .dw1 = (int64_t)((a[1] >> s) | ((a[2] << 1) << t)),
              .dw0 = (int64_t)((a[0] >> s) | ((a[1] << 1) << t))};
    return r;
}

// The low-n-bits mask for limb i (bits 64i .. 64i+63): all ones, partial or
// none, branch-free.
PRIM_ALWAYS_INLINE uint64_t lowMaskLimb(int n, int i) {
    int m = n - 64 * i; // bits of this limb below n
    if (m >= 64) { return UINT64_MAX; }
    if (m <= 0) { return 0; }
    return (((uint64_t)1) << m) - 1;
}

// True iff any of the low n bits (0 <= n <= 320) of x are set.
PRIM_ALWAYS_INLINE bool lowBitsNonZero_320(U320 x, int n) {
    verify("", (n >= 0) && (n <= 320));
    return (((uint64_t)x.dw0 & lowMaskLimb(n, 0)) | ((uint64_t)x.dw1 & lowMaskLimb(n, 1)) |
            ((uint64_t)x.dw2 & lowMaskLimb(n, 2)) | ((uint64_t)x.dw3 & lowMaskLimb(n, 3)) |
            ((uint64_t)x.dw4 & lowMaskLimb(n, 4))) != 0;
}

// MARK: - Add / sub

// x + y, trapping on 320-bit overflow.
PRIM_ALWAYS_INLINE U320 add_320_320x320(U320 x, U320 y) {
    uint64_t r0 = (uint64_t)x.dw0 + (uint64_t)y.dw0;
    uint64_t c = r0 < (uint64_t)x.dw0;
    uint64_t s1 = (uint64_t)x.dw1 + (uint64_t)y.dw1;
    uint64_t c1 = s1 < (uint64_t)x.dw1;
    uint64_t r1 = s1 + c;
    c = c1 | (r1 < s1);
    uint64_t s2 = (uint64_t)x.dw2 + (uint64_t)y.dw2;
    uint64_t c2 = s2 < (uint64_t)x.dw2;
    uint64_t r2 = s2 + c;
    c = c2 | (r2 < s2);
    uint64_t s3 = (uint64_t)x.dw3 + (uint64_t)y.dw3;
    uint64_t c3 = s3 < (uint64_t)x.dw3;
    uint64_t r3 = s3 + c;
    c = c3 | (r3 < s3);
    uint64_t s4 = (uint64_t)x.dw4 + (uint64_t)y.dw4;
    uint64_t c4 = s4 < (uint64_t)x.dw4;
    uint64_t r4 = s4 + c;
    c = c4 | (r4 < s4);
    if (c != 0) { impossible("add_320_320x320 overflow"); }
    U320 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3, .dw4 = (int64_t)r4};
    return r;
}

// x + y for a one-limb y, trapping on 320-bit overflow.
PRIM_ALWAYS_INLINE U320 add_320_320x64(U320 x, int64_t y) { return add_320_320x320(x, u320_fromDw0(y)); }

// x - y, trapping on underflow (x < y).
PRIM_ALWAYS_INLINE U320 sub_320_320x320(U320 x, U320 y) {
    uint64_t r0 = (uint64_t)x.dw0 - (uint64_t)y.dw0;
    uint64_t b = (uint64_t)x.dw0 < (uint64_t)y.dw0;
    uint64_t s1 = (uint64_t)x.dw1 - (uint64_t)y.dw1;
    uint64_t b1 = (uint64_t)x.dw1 < (uint64_t)y.dw1;
    uint64_t r1 = s1 - b;
    b = b1 | (s1 < b);
    uint64_t s2 = (uint64_t)x.dw2 - (uint64_t)y.dw2;
    uint64_t b2 = (uint64_t)x.dw2 < (uint64_t)y.dw2;
    uint64_t r2 = s2 - b;
    b = b2 | (s2 < b);
    uint64_t s3 = (uint64_t)x.dw3 - (uint64_t)y.dw3;
    uint64_t b3 = (uint64_t)x.dw3 < (uint64_t)y.dw3;
    uint64_t r3 = s3 - b;
    b = b3 | (s3 < b);
    uint64_t s4 = (uint64_t)x.dw4 - (uint64_t)y.dw4;
    uint64_t b4 = (uint64_t)x.dw4 < (uint64_t)y.dw4;
    uint64_t r4 = s4 - b;
    b = b4 | (s4 < b);
    if (b != 0) { impossible("sub_320_320x320 underflow"); }
    U320 r = {.dw0 = (int64_t)r0, .dw1 = (int64_t)r1, .dw2 = (int64_t)r2, .dw3 = (int64_t)r3, .dw4 = (int64_t)r4};
    return r;
}

#endif
