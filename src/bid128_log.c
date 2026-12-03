// SPDX-License-Identifier: MIT
// log, log2, log10 and log1p: x = c * 10^q and c = 2^e m, so ln x = q ln 10 + e ln 2 + ln m, in fixed
// point. For log2 that is divided by ln 2, and for log10 by ln 10.
#include "bid_explog.h"

#include "D128Log.h"
#include "D128LogP1ExpM1.h"

#include "bid_wide.h"

static PRIM_NOINLINE BID_UINT128 logGeneral(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_ln_ctx(bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

typedef enum { BASE_E, BASE_2, BASE_10 } Base;

// s = s / ln 2, half as large: 1 / ln 2 < 2, taken with 255 fraction bits
PRIM_ALWAYS_INLINE void divideByLn2(uint64_t s[4]) {
    uint64_t p[8];
    words_mul(p, s, 4, FIXED_INVLN2_511 + 4, 4);
    for (int i = 0; i < 4; i++) s[i] = p[i + 4];
}

// s = s / ln 10
PRIM_ALWAYS_INLINE void divideByLn10(uint64_t s[4]) {
    uint64_t p[8];
    words_mul(p, s, 4, FIXED_INVLN10_512 + 4, 4);
    for (int i = 0; i < 4; i++) s[i] = p[i + 4];
}

// ln(1 + d * 10^q) or, when neg, ln(1 - d * 10^q), both below 2^-16: the series, with 192
// bits kept after the leading zeros. The error is below 2^-187 of the result. In
// another base, its log.
static PRIM_NOINLINE bool logNear1(Base base, u128 d, int q, bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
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
    if (base == BASE_2) {
        divideByLn2(m);
        shift--;
    } else if (base == BASE_10) {
        divideByLn10(m);
    }
    if (d128bid_fixed_round(m, 4, shift, guess, neg, 70, rnd_mode, pfpsf, res)) return true;
    FixedFn fn = (base == BASE_2) ? FIXED_LOG2 : (base == BASE_10) ? FIXED_LOG10 : FIXED_LOG;
    if ((guess < -12) && d128bid_fixed_slow(fn, neg, d, q, rnd_mode, pfpsf, res)) return true;
    // Still undecided, which no input is known to be: as it is.
    return d128bid_fixed_round(m, 4, shift, guess, neg, 0, rnd_mode, pfpsf, res);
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

// Whether x = 10^n; no other log10 is exact.
PRIM_ALWAYS_INLINE bool powerOfTen(u128 c, int q, int *n) {
    int digits = digitLen_u128((uint64_t)c, (uint64_t)(c >> 64));
    *n = q + digits - 1;
    return c == bid_ten(digits - 1);
}

// The power of ten of the first digit of s, which has 192 fraction bits; not below -6
PRIM_ALWAYS_INLINE int firstDigit(const uint64_t s[4]) {
    int d = (s[3] >= 1000) ? 3 : ((s[3] >= 100) ? 2 : ((s[3] >= 10) ? 1 : 0));
    for (uint64_t t = s[2]; (s[3] == 0) && (d > -6); ) { // after the point
        u128 u = (u128)t * 10;
        d--;
        if ((uint64_t)(u >> 64) != 0) break;
        t = (uint64_t)u;
    }
    return d;
}

PRIM_ALWAYS_INLINE BID_UINT128 wholeResult(int n) {
    return bid_make((n < 0) ? -n : n, (int64_t)(((uint64_t)(n < 0) << 63) | (UINT64_C(6176) << 49)));
}

PRIM_ALWAYS_INLINE BID_UINT128 logAny(Base base, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0) || ((x.w[1] >> 63) != 0)) return logGeneral(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x), n;
    BID_UINT128 res;
    if ((base == BASE_10) && powerOfTen(c, q, &n)) return wholeResult(n);
    if ((q <= 0) && (q >= -34)) {
        u128 one = u128_of(p10hi(-q), p10lo(-q));
        bool below = c < one;
        u128 d = below ? one - c : c - one;
        if (d == 0) return logGeneral(x, rnd_mode, pfpsf);
        if (d < (one >> 16)) {
            if (logNear1(base, d, q, below, rnd_mode, pfpsf, &res)) return res;
            return logGeneral(x, rnd_mode, pfpsf); // never
        }
    }
    // m = 1 + v
    int e = ((c1 != 0) ? 64 + bitLen_u64(c1) : bitLen_u64(c0)) - 1;
    u128 cf = (e == 0) ? 0 : c << (128 - e);
    uint64_t v[3] = {0, (uint64_t)cf, (uint64_t)(cf >> 64)}, s[4] = {0};
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e);
    lnCore(v, s);
    // Below 6 last bits of error, and 10 for log2. |ln x| >= 2^-17 here, so that is below
    // 2^-62 of a unit in the last place. For log10 both are smaller by ln 10, but for the last
    // bit lost by the division.
    bool neg = (int64_t)s[3] < 0;
    if (neg) words_negate(s, 4);
    if (base == BASE_10) divideByLn10(s);
    if (base == BASE_2) {
        divideByLn2(s);
        s[3] = (s[3] << 1) | (s[2] >> 63); // and not half as large
        s[2] = (s[2] << 1) | (s[1] >> 63);
        s[1] = (s[1] << 1) | (s[0] >> 63);
        s[0] <<= 1;
    }
    int guess = firstDigit(s);
    if (d128bid_fixed_round(s, 4, 192, guess, neg, 58, rnd_mode, pfpsf, &res)) return res;
    if (base == BASE_E) return logGeneral(x, rnd_mode, pfpsf);
    // An exact log2 is always undecided.
    if ((base == BASE_2) && powerOfTwo(c, q, &n)) return wholeResult(n);
    d128bid_fixed_round(s, 4, 192, guess, neg, 0, rnd_mode, pfpsf, &res); // as for logNear1
    return res;
}

BID_UINT128 d128bid_log(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_log2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_log(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return logAny(BASE_E, x, rnd_mode, pfpsf);
}

// Zeros, infinities, NaNs, negative numbers and 1 are as for log.
BID_UINT128 d128bid_log2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return logAny(BASE_2, x, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_log10(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// As for log2.
BID_UINT128 d128bid_log10(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return logAny(BASE_10, x, rnd_mode, pfpsf);
}

// Special values, the engine's. log1p(0) is as libbid, which computes x * -x + x: -0 when rounding down.
static PRIM_NOINLINE BID_UINT128 log1pGeneral(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isZero(x)) {
        int q = bid_biased(x.w[1]) - 6176;
        q = (q < 0) ? 2 * q : q;
        q = (q < -6176) ? -6176 : q;
        bool neg = ((x.w[1] >> 63) != 0) || (shim_round(rnd_mode) == ROUND_TOWARD_NEGATIVE);
        return bid_pack((uint64_t)neg << 63, q + 6176, 0);
    }
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_lnp1_ctx(bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

BID_UINT128 d128bid_log1p(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// As log, for 1 + x = w * 10^q, exactly.
BID_UINT128 d128bid_log1p(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return log1pGeneral(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[1] >> 63) != 0;
    if (sci < -35) return d128bid_nudge(neg, c, q, neg, rnd_mode, pfpsf); // x - x^2 / 2
    BID_UINT128 res;
    uint64_t w[7] = {c0, c1};
    if (q < -38) { // so |x| is below 10^-5
        if (logNear1(BASE_E, c, q, neg, rnd_mode, pfpsf, &res)) return res;
        return log1pGeneral(x, rnd_mode, pfpsf); // never
    }
    if (q < 0) {
        u128 one = bid_ten(-q);
        if (c < (one >> 16)) {
            if (logNear1(BASE_E, c, q, neg, rnd_mode, pfpsf, &res)) return res;
            return log1pGeneral(x, rnd_mode, pfpsf); // never
        }
        if (neg && (c >= one)) return log1pGeneral(x, rnd_mode, pfpsf);
        one = neg ? one - c : one + c;
        w[0] = (uint64_t)one;
        w[1] = (uint64_t)(one >> 64);
    } else if (neg) {
        return log1pGeneral(x, rnd_mode, pfpsf);
    } else if (sci < 57) { // and beyond that, 1 is too small to matter
        uint64_t t[4], b = 1;
        pow10_4(q, &t[0], &t[1], &t[2], &t[3]);
        uint64_t cw[2] = {c0, c1};
        words_mul(w, cw, 2, t, 4);
        for (int i = 0; i < 3; i++) b = addCarry64(b, w[i], 0, &w[i]);
        q = 0;
    }
    // w = 2^e (1 + v), w below 2^192
    int top = 2;
    while (w[top] == 0) top--;
    int e = 64 * top + bitLen_u64(w[top]) - 1;
    uint64_t v[3], wide[6] = {0, 0, 0, w[0], w[1], w[2]}, s[4] = {0};
    words_shr(v, 3, wide, 6, e);
    addMultiple(s, FIXED_LN10, 2, q);
    addMultiple(s, FIXED_LN2, 0, e);
    lnCore(v, s);
    // The error is as for log.
    bool minus = (int64_t)s[3] < 0;
    if (minus) words_negate(s, 4);
    int guess = firstDigit(s);
    if (!d128bid_fixed_round(s, 4, 192, guess, minus, 58, rnd_mode, pfpsf, &res)) {
        d128bid_fixed_round(s, 4, 192, guess, minus, 0, rnd_mode, pfpsf, &res);
    }
    return res;
}
