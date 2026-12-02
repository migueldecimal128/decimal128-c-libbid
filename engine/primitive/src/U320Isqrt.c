// SPDX-License-Identifier: MIT
#include "U320Isqrt.h"

#include <math.h>
#include <stdint.h>

#include "Native128.h" // udiv128
#include "U320DivMG.h" // divRem_320_160_mg
#include "Verify.h"

// Floor square root of a U320 for the D48 sqrt: Newton from above, s <- (s + r/s) / 2
// with the 320/160 MG divide, until s stops decreasing (about three divides for D48's
// 95-96-digit radicands). The floor root is unique, so the result is the same in every
// port whatever the start.
//
// In C: the start (>= the root) comes from a double sqrt of the top 62-63 bits;
// radicands of at most 128 bits take the same iteration on 64-bit words.

static uint64_t isqrt_128(uint64_t lo, uint64_t hi);

U192 isqrt_320(U320 r) {
    int bits = bitLen_int_320(r);
    if (bits <= 128) {
        return u192_fromDw0((int64_t)isqrt_128((uint64_t)r.dw0, (uint64_t)r.dw1));
    }
    // Top 62-63 bits with an even shift, so sqrt(r) ~ sqrt(t)·2^(shift/2).
    int shift = (bits - 62) & ~1;
    uint64_t t = (uint64_t)shr_320_320(r, shift).dw0;
    double f = sqrt((double)t); // < 2^32, relative error < 2^-52
    // sqrt(r) < sqrt(t + 1)·2^(shift/2); scale f by 2^20 and pad so the start is
    // never below the root (Newton from above needs that).
    int half = shift >> 1;                    // >= 33
    uint64_t start = (uint64_t)(f * 1048576.0); // < 2^52
    U320 x = shl_320_320(u320_fromDw0((int64_t)(start + 4)), half - 20);
    // Near 2^320 the padded start can reach 2^160; the root is below it, so the
    // largest 160-bit value is still a start from above (and a valid divisor).
    if (bitLen_int_320(x) > 160) {
        U320 cap = {.dw0 = -1, .dw1 = -1, .dw2 = (int64_t)(UINT64_MAX >> 32), .dw3 = 0, .dw4 = 0};
        x = cap;
    }
    while (true) {
        U320 q = quot320Rem160_quot(divRem_320_160_mg(r, u320_toU192(x)));
        U320 y = shr_320_320(add_320_320x320(x, q), 1);
        if (!isLt_bool_320x320(y, x)) { break; }
        x = y;
    }
    return u320_toU192(x);
}

// floor(sqrt(r)) for a 128-bit radicand, Newton from above.
static uint64_t isqrt_128(uint64_t lo, uint64_t hi) {
    // On 64-bit words so the udiv128 leaf serves both backends. udiv128 needs hi < x
    // (a 64-bit quotient). When hi >= x, r/x >= 2^64 > x, so the step would not
    // decrease x and x is the root (this happens only at x = 2^64 - 1, the root of
    // r >= (2^64 - 1)^2). x + r/x can reach 2^65, so the halving keeps the carry.
    if ((hi == 0) && (lo < 2)) { return lo; }
    // Start above the root: the double estimate (relative error ~2^-52, from two
    // roundings) padded by 2^-40 of itself plus 2, capped at 2^64 - 1 (the
    // largest possible root).
    double f = sqrt((double)hi * 18446744073709551616.0 + (double)lo);
    double padded = f * (1.0 + 1.0 / 1099511627776.0) + 2.0; // pad by 2^-40
    uint64_t x = (padded >= 18446744073709551616.0) ? UINT64_MAX : (uint64_t)padded; // 2^64
    while (true) {
        if (hi >= x) { break; }
        uint64_t rem;
        uint64_t q = udiv128(hi, lo, x, &rem);
        uint64_t s = x + q;
        uint64_t c = s < x;
        uint64_t y = (s >> 1) | (c << 63);
        if (y >= x) { break; }
        x = y;
    }
    return x;
}
