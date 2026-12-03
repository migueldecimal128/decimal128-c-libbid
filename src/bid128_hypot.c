// SPDX-License-Identifier: MIT
// hypot: the square root of an exact whole-number sum of squares.
#include "bid_wide.h"

#include <math.h>

#include "D128Sqrt.h"

// A NaN made quiet, and invalid if it was signaling.
static BID_UINT128 quiet(BID_UINT128 x, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
    D128 r = d128_sqrt_ctx(shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

// At least one operand is not finite, canonical and nonzero. As libbid.
static PRIM_NOINLINE BID_UINT128 hypotSpecial(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    const uint64_t nan = UINT64_C(0x7c00000000000000), snan = UINT64_C(0x7e00000000000000), inf = UINT64_C(0x7800000000000000);
    bool xnan = (x.w[1] & nan) == nan, ynan = (y.w[1] & nan) == nan;
    bool xsnan = (x.w[1] & snan) == snan, ysnan = (y.w[1] & snan) == snan;
    bool xinf = ((x.w[1] & inf) == inf) && !xnan, yinf = ((y.w[1] & inf) == inf) && !ynan;
    BID_UINT128 r = {{0, inf}};
    if (xnan && (xsnan || !yinf)) {
        if (ysnan) *pfpsf |= 1;
        return quiet(x, pfpsf);
    }
    if (ynan && (ysnan || !xinf)) return quiet(y, pfpsf);
    if (xinf || yinf) return r;
    // A zero: the other operand's magnitude, or 0E-6176.
    BID_UINT128 zero = {{0, 0}};
    x.w[1] &= INT64_MAX;
    y.w[1] &= INT64_MAX;
    bool xzero = !bid_admit(x) || ((x.w[0] | (x.w[1] & BID_HI49)) == 0);
    bool yzero = !bid_admit(y) || ((y.w[0] | (y.w[1] & BID_HI49)) == 0);
    return xzero ? (yzero ? zero : y) : x;
}

static void timesPow10(uint64_t r[4], u128 c, int k) { // below 2^256
    uint64_t t[4], p[6], cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)};
    pow10_4(k, &t[0], &t[1], &t[2], &t[3]);
    words_mul(p, t, 4, cw, 2);
    for (int i = 0; i < 4; i++) r[i] = p[i];
}

// r = floor(sqrt(n)), of at most 188 bits, and whether it is exact.
static bool rootExact(uint64_t r[3], const uint64_t n[6]) {
    int top = 5;
    while (n[top] == 0) top--;
    int sh = (384 - 64 * top - bitLen_u64(n[top])) & ~1; // n 2^sh / 2^384 is in [1/4, 1)
    uint64_t m[6];
    for (int i = 5; i >= 0; i--) {
        int ws = sh >> 6, bs = sh & 63;
        uint64_t hi = (i >= ws) ? n[i - ws] : 0, lo = (i - 1 >= ws) ? n[i - ws - 1] : 0;
        m[i] = (bs == 0) ? hi : ((hi << bs) | (lo >> (64 - bs)));
    }
    F3 a = f3_load(m + 3);
    // q = 1 / (2 sqrt a), in (1/2, 1]: from 50 bits by two Newton steps
    double d = 0.5 / sqrt((double)a.w[2] * 0x1p-64);
    F3 q = {{0, 0, (d >= 0.99999999999999) ? ~UINT64_C(0) : (uint64_t)(d * 0x1p64)}}, quarter = {{0, 0, UINT64_C(1) << 62}};
    uint64_t none;
    for (int i = 0; i < 2; i++) {
        F3 u = f3_mul(f3_mul(q, q), a); // near 1/4
        bool low = u.w[2] < quarter.w[2];
        F3 t = low ? f3_sub(quarter, u) : f3_sub(u, quarter);
        t = f3_mul(t, q);
        t = f3_add(t, t, &none);
        q = low ? f3_add(q, t, &none) : f3_sub(q, t);
    }
    F3 s = f3_mul(a, q); // sqrt(a) / 2, low by a few last bits
    words_shr(r, 3, s.w, 3, sh / 2 - 1);
    uint64_t p[6];
    for (;;) { // r is right, or off by one
        words_mul(p, r, 3, r, 3);
        uint64_t b = 0, e[6], any = 0;
        for (int i = 0; i < 6; i++) {
            b = subBorrow64(b, n[i], p[i], &e[i]);
            any |= e[i];
        }
        if (b != 0) {
            b = subBorrow64(0, r[0], 1, &r[0]);
            b = subBorrow64(b, r[1], 0, &r[1]);
            r[2] -= b;
            continue;
        }
        if (any == 0) return true;
        uint64_t two[3] = {r[0] << 1, (r[1] << 1) | (r[0] >> 63), (r[2] << 1) | (r[1] >> 63)};
        if ((e[5] | e[4] | e[3]) == 0) {
            bool more = (e[2] != two[2]) ? (e[2] > two[2]) : ((e[1] != two[1]) ? (e[1] > two[1]) : (e[0] > two[0]));
            if (!more) return false;
        }
        b = addCarry64(0, r[0], 1, &r[0]);
        b = addCarry64(b, r[1], 0, &r[1]);
        r[2] += b;
    }
}

BID_UINT128 d128bid_hypot(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_hypot(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    u128 a = u128_of(x.w[1] & BID_HI49, x.w[0]), b = u128_of(y.w[1] & BID_HI49, y.w[0]);
    if (!bid_admit(x) || !bid_admit(y) || (a == 0) || (b == 0)) return hypotSpecial(x, y, pfpsf);
    int qa = bid_qExp(x), qb = bid_qExp(y);
    int sa = qa + digitLen_u128((uint64_t)a, (uint64_t)(a >> 64)), sb = qb + digitLen_u128((uint64_t)b, (uint64_t)(b >> 64));
    if (sa < sb) {
        u128 t = a;
        a = b;
        b = t;
        int i = qa;
        qa = qb;
        qb = i;
        i = sa;
        sa = sb;
        sb = i;
    }
    if (sa - sb >= 20) { // a, and a relative 10^-38 at most
        int k = 34 - (sa - qa);
        u128 z = a;
        uint64_t t[4];
        timesPow10(t, a, k);
        z = u128_of(t[1], t[0]);
        return d128bid_wide_result(false, z, qa - k, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    // Both as whole numbers of 10^e, below 10^54, with at least 36 digits in the larger.
    int low = (qa < qb) ? qa : qb, e = low;
    if (sa - e < 36) e = sa - 36;
    uint64_t u[4], v[4], p[6], s[6], r[3], c = 0;
    timesPow10(u, a, qa - e);
    timesPow10(v, b, qb - e);
    words_mul(p, u, 3, u, 3);
    words_mul(s, v, 3, v, 3);
    for (int i = 0; i < 6; i++) c = addCarry64(c, p[i], s[i], &s[i]);
    bool exact = rootExact(r, s);
    int drop = sa - e - 36; // the root has sa - e or sa - e + 1 digits; keep 36 or 37
    if (exact && (drop == 0)) {
        // Back to the exponent 10^low, or as near as 34 digits allow
        u128 z = u128_of(r[1], r[0]);
        while ((e < low) && (z % 10 == 0)) {
            z /= 10;
            e++;
        }
        return d128bid_wide_result(false, z, e, RESIDUE_EXACT, rnd_mode, pfpsf);
    }
    uint64_t sticky = !exact;
    for (; drop > 0; drop -= 18) {
        uint64_t t = p10lo((drop < 18) ? drop : 18);
        u128 rem = 0;
        for (int i = 2; i >= 0; i--) {
            rem = (rem << 64) | r[i];
            r[i] = (uint64_t)(rem / t);
            rem %= t;
        }
        sticky |= (uint64_t)rem;
        e += (drop < 18) ? drop : 18;
    }
    return d128bid_wide_result(false, u128_of(r[1], r[0]), e, sticky ? RESIDUE_LT_HALF : RESIDUE_EXACT, rnd_mode, pfpsf);
}
