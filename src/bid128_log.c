// SPDX-License-Identifier: MIT
// log and log2: x = c * 10^q and c = 2^e m, so ln x = q ln 10 + e ln 2 + ln m, in fixed
// point. For log2 that is divided by ln 2.
#include "bid_fixed.h"

#include "D128Log.h"

static PRIM_NOINLINE BID_UINT128 logGeneral(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_ln_ctx(shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

// s += f
PRIM_ALWAYS_INLINE void addFraction(uint64_t s[4], const uint64_t f[3]) {
    uint64_t b = 0;
    for (int i = 0; i < 3; i++) b = addCarry64(b, s[i], f[i], &s[i]);
    s[3] += b;
}

// s += k (whole + f / 2^256), to within a last bit
PRIM_ALWAYS_INLINE void addMultiple(uint64_t s[4], const uint64_t f[4], uint64_t whole, int k) {
    uint64_t a = (uint64_t)((k < 0) ? -k : k), p[5], b = 0;
    words_mul(p, &a, 1, f, 4);
    p[4] += whole * a;
    if (k >= 0) {
        for (int i = 0; i < 4; i++) b = addCarry64(b, s[i], p[i + 1], &s[i]);
    } else {
        for (int i = 0; i < 4; i++) b = subBorrow64(b, s[i], p[i + 1], &s[i]);
    }
}

// v = (1 + v) a / 2^bits - 1, exactly, with a / 2^bits just above 1 / (1 + v)
PRIM_ALWAYS_INLINE void shrink(uint64_t v[3], uint64_t a, int bits) {
    uint64_t w[4];
    words_mul(w, &a, 1, v, 3);
    w[3] += a;
    for (int i = 0; i < 3; i++) v[i] = (w[i] >> bits) | (w[i + 1] << (64 - bits));
}

// s = s / ln 2, half as large: 1 / ln 2 < 2, taken with 255 fraction bits
PRIM_ALWAYS_INLINE void divideByLn2(uint64_t s[4]) {
    uint64_t p[8];
    words_mul(p, s, 4, FIXED_INVLN2_511 + 4, 4);
    for (int i = 0; i < 4; i++) s[i] = p[i + 4];
}

// ln(1 + d * 10^q) or, when neg, ln(1 - d * 10^q), both below 2^-16: the series, with 192
// bits kept after the leading zeros. The error is below 2^-187 of the result. With two,
// log2 of it.
static PRIM_NOINLINE bool logNear1(bool two, u128 d, int q, bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    uint64_t p[7];
    int sh = words_decimal(p, d, q), top = 6;
    while (p[top] == 0) top--;
    int cut = 64 * top + bitLen_u64(p[top]) - 192;
    F3 z, f; // |x - 1| = z / 2^(192 + g), and the same as a fraction
    words_shr(z.w, 3, p, 7, cut);
    int g = sh - cut - 192;
    words_shr(f.w, 3, z.w, 3, g);
    F3 h = f3_load(FIXED_INV[13]);
    uint64_t carry = 0;
    for (int n = 12; n >= 2; n--) {
        F3 t = f3_mul(h, f);
        h = neg ? f3_add(f3_load(FIXED_INV[n]), t, &carry) : f3_sub(f3_load(FIXED_INV[n]), t);
    }
    F3 t = f3_mul(z, f3_mul(f, h));
    carry = 0;
    F3 y = neg ? f3_add(z, t, &carry) : f3_sub(z, t);
    uint64_t m[4] = {y.w[0], y.w[1], y.w[2], carry};
    int guess = q + digitLen_u128((uint64_t)d, (uint64_t)(d >> 64)) - 1;
    int shift = 192 + g;
    if (two) {
        divideByLn2(m);
        shift--;
    }
    if (d128bid_fixed_round(m, 4, shift, guess, neg, 70, rnd_mode, pfpsf, res)) return true;
    FixedFn fn = two ? FIXED_LOG2 : FIXED_LOG;
    if ((guess < -12) && d128bid_fixed_slow(fn, neg, d, q, rnd_mode, pfpsf, res)) return true;
    // Still undecided, which no input is known to be: log has the engine, log2 takes it as is.
    return two && d128bid_fixed_round(m, 4, shift, guess, neg, 0, rnd_mode, pfpsf, res);
}

// Whether x = 2^n. 2^n fits 34 digits from n = -48 to 112; no other log2 is exact.
static PRIM_NOINLINE bool powerOfTwo(u128 c, int q, int *n) {
    while (((uint64_t)c & 1) == 0 && (q < 0) && (c % 10 == 0)) {
        c /= 10;
        q++;
    }
    if ((q > 0) || (q < -48)) return false;
    *n = q;
    for (int i = q; i < 0; i++) {
        if (c % 5 != 0) return false;
        c /= 5;
    }
    if ((c & (c - 1)) != 0) return false;
    for (; c != 1; c >>= 1) ++*n;
    return true;
}

PRIM_ALWAYS_INLINE BID_UINT128 logAny(bool two, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0) || ((x.w[1] >> 63) != 0)) return logGeneral(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x);
    BID_UINT128 res;
    if ((q <= 0) && (q >= -34)) {
        u128 one = u128_of(p10hi(-q), p10lo(-q));
        bool below = c < one;
        u128 d = below ? one - c : c - one;
        if (d == 0) return logGeneral(x, rnd_mode, pfpsf);
        if (d < (one >> 16)) {
            if (logNear1(two, d, q, below, rnd_mode, pfpsf, &res)) return res;
            return logGeneral(x, rnd_mode, pfpsf); // never, for log2
        }
    }
    // m = 1 + v. Three steps bring v from below 1 to z, below 2^-8, exactly.
    int e = ((c1 != 0) ? 64 + bitLen_u64(c1) : bitLen_u64(c0)) - 1;
    u128 cf = (e == 0) ? 0 : c << (128 - e);
    uint64_t v[3] = {0, (uint64_t)cf, (uint64_t)(cf >> 64)}, s[4] = {0};
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e);
    unsigned i = (unsigned)(v[2] >> 61);
    addFraction(s, LOG_T1[i]);
    shrink(v, LOG_A1[i], 6);
    i = (unsigned)(v[2] >> 58);
    addFraction(s, LOG_T2[i]);
    shrink(v, LOG_A2[i], 9);
    i = (unsigned)(v[2] >> 55);
    addFraction(s, LOG_T3[i]);
    shrink(v, LOG_A3[i], 12);
    // ln(1 + z) = z - z^2 (1/2 - z/3 + ... - z^23/25). The high terms need 128 bits.
    F3 z = f3_load(v);
    u128 z2 = u128_of(z.w[2], z.w[1]), h = f3_top(FIXED_INV[25]);
    for (int n = 24; n >= 9; n--) h = f3_top(FIXED_INV[n]) - mulhi128(h, z2);
    F3 p = f3_of(h);
    for (int n = 8; n >= 2; n--) p = f3_sub(f3_load(FIXED_INV[n]), f3_mul(p, z));
    F3 l = f3_sub(z, f3_mul(f3_mul(z, z), p));
    addFraction(s, l.w);
    // Below 6 last bits of error, and 10 for log2. |ln x| >= 2^-17 here, so that is below
    // 2^-62 of a unit in the last place.
    bool neg = (int64_t)s[3] < 0;
    if (neg) words_negate(s, 4);
    if (two) {
        divideByLn2(s);
        s[3] = (s[3] << 1) | (s[2] >> 63); // and not half as large
        s[2] = (s[2] << 1) | (s[1] >> 63);
        s[1] = (s[1] << 1) | (s[0] >> 63);
        s[0] <<= 1;
    }
    int guess = (s[3] >= 1000) ? 3 : ((s[3] >= 100) ? 2 : ((s[3] >= 10) ? 1 : 0));
    for (uint64_t t = s[2]; (s[3] == 0) && (guess > -6); ) { // the first digit after the point
        u128 u = (u128)t * 10;
        guess--;
        if ((uint64_t)(u >> 64) != 0) break;
        t = (uint64_t)u;
    }
    if (d128bid_fixed_round(s, 4, 192, guess, neg, 58, rnd_mode, pfpsf, &res)) return res;
    if (!two) return logGeneral(x, rnd_mode, pfpsf);
    // An exact log2 is always undecided.
    int n;
    if (powerOfTwo(c, q, &n)) {
        res = bid_make((n < 0) ? -n : n, (int64_t)(((uint64_t)(n < 0) << 63) | (UINT64_C(6176) << 49)));
        return res;
    }
    d128bid_fixed_round(s, 4, 192, guess, neg, 0, rnd_mode, pfpsf, &res); // as for logNear1
    return res;
}

BID_UINT128 d128bid_log(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_log2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_log(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return logAny(false, x, rnd_mode, pfpsf);
}

// Zeros, infinities, NaNs, negative numbers and 1 are as for log.
BID_UINT128 d128bid_log2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return logAny(true, x, rnd_mode, pfpsf);
}
