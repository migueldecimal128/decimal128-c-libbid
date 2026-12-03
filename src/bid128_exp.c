// SPDX-License-Identifier: MIT
// exp, exp2, exp10 and expm1: x, or x ln 2, or the fraction of x times ln 10, is k ln 10 + r, so
// the result is 10^k e^r, with e^r in [1, 10) found in fixed point.
#include "bid_explog.h"

#include "D128Exp.h"
#include "D128LogP1ExpM1.h"
#include "D128Pow.h"

#include "bid_wide.h"

static PRIM_NOINLINE BID_UINT128 expGeneral(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_exp_ctx(bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

// The same times 10^n or, when less1, minus 1, rounded; with less1 the result is above 10^33.
// False when undecided, or near the ends of the range.
PRIM_ALWAYS_INLINE bool expFixed(uint64_t o[5], bool neg, int n, bool less1, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    F3 y;
    int k;
    if (!expCore(o, neg, &y, &k)) return false;
    uint64_t ten[2] = {p10lo(33), p10hi(33)}, w[5];
    words_mul(w, y.w, 3, ten, 2);
    u128 z = u128_of((w[3] >> 60) | (w[4] << 4), (w[2] >> 60) | (w[3] << 4));
    u128 fr = u128_of((w[2] << 4) | (w[1] >> 60), (w[1] << 4) | (w[0] >> 60));
    if (less1) {
        u128 one = 0; // in the last of 128 fraction bits
        if (k == 33) {
            z--;
        } else if (k - 33 <= 38) {
            one = ~(u128)0 / bid_ten(k - 33);
        }
        z -= fr < one;
        fr -= one;
    }
    u128 window = (u128)1 << 54, half = (u128)1 << 127;
    if ((fr + window < 2 * window) || (fr - half + window < 2 * window)) return false;
    // The last exponent in range is left out, for rounding up to the next.
    int e10 = k + n - 33;
    if ((z < ten33()) || (z >= 10 * ten33()) || (e10 < -6176) || (e10 > 6110)) return false;
    *res = fixed_result(z, fr >= half, false, e10, rnd_mode, pfpsf);
    return true;
}

BID_UINT128 d128bid_exp(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_exp2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_exp(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return expGeneral(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    if ((sci > 4) || (sci < -35)) return expGeneral(x, rnd_mode, pfpsf);
    bool neg = (x.w[1] >> 63) != 0;
    uint64_t o[5];
    toFixed(o, c, q);
    BID_UINT128 res;
    if (o[4] > 14200) return expGeneral(x, rnd_mode, pfpsf);
    if (expFixed(o, neg, 0, false, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXP, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    return expGeneral(x, rnd_mode, pfpsf);
}

// 2^x from the engine's pow: results at the ends of the range, and undecided ones.
static PRIM_NOINLINE BID_UINT128 exp2General(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_pow_ctx(d128_fromInt64(2), bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

// 2^n is exact from -48 to 112, and half way between two results at -49 and -50. For no
// other x, whole or not, is it either.
static PRIM_NOINLINE BID_UINT128 exp2Whole(int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    u128 z = 1;
    if (n >= 0) {
        z <<= n;
    } else {
        for (int i = n; i < 0; i++) z *= 5;
    }
    int e = (n < 0) ? n : 0;
    if (n < -48) { // 35 digits, the last one a 5
        z /= 10;
        e++;
        z += (rnd_mode == 2) || (rnd_mode == 4) || ((rnd_mode == 0) && ((z & 1) != 0));
        *pfpsf |= BID_INEXACT;
    }
    return bid_make((int64_t)z, (int64_t)(((uint64_t)(e + 6176) << 49) | (uint64_t)(z >> 64)));
}

BID_UINT128 d128bid_exp2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    // Zeros, infinities and NaNs are as for exp.
    if (!bid_admit(x) || ((c0 | c1) == 0)) return expGeneral(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[1] >> 63) != 0;
    if (sci > 4) return exp2General(x, rnd_mode, pfpsf);
    if (sci < -35) { // within 10^-35 of 1, so nearer to it than to a half unit
        return neg ? fixed_result(10 * ten33() - 1, true, false, -34, rnd_mode, pfpsf)
                   : fixed_result(ten33(), false, false, -33, rnd_mode, pfpsf);
    }
    if ((sci >= 0) && (sci <= 2) && (q >= -33)) {
        u128 unit = u128_of(p10hi((q < 0) ? -q : 0), p10lo((q < 0) ? -q : 0));
        u128 whole = (q < 0) ? c / unit : c * p10lo(q);
        if (((q >= 0) || (whole * unit == c)) && (whole <= (neg ? 50u : 112u))) {
            return exp2Whole(neg ? -(int)whole : (int)whole, rnd_mode, pfpsf);
        }
    }
    // |x| ln 2. It is low by less than 2^-240.
    uint64_t o[5], p[9];
    toFixed(o, c, q);
    words_mul(p, o, 5, FIXED_LN2, 4);
    for (int i = 0; i < 5; i++) o[i] = p[i + 4];
    BID_UINT128 res;
    if (o[4] > 14200) return exp2General(x, rnd_mode, pfpsf);
    if (expFixed(o, neg, 0, false, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXP2, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    return exp2General(x, rnd_mode, pfpsf);
}

// The engine's exp10: results at the ends of the range, special values, and undecided ones.
static PRIM_NOINLINE BID_UINT128 exp10General(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isInf(x) && ((x.w[1] >> 63) != 0)) return bid_make(0, 0); // as libbid
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_exp10_ctx(bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

BID_UINT128 d128bid_exp10(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_exp10(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return exp10General(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[1] >> 63) != 0;
    if (sci > 3) return exp10General(x, rnd_mode, pfpsf);
    if (sci < -35) { // within 10^-35 ln 10 of 1, so nearer to it than to a half unit
        return neg ? fixed_result(10 * ten33() - 1, true, false, -34, rnd_mode, pfpsf)
                   : fixed_result(ten33(), false, false, -33, rnd_mode, pfpsf);
    }
    // A whole x is the only exact one, and there is no half way.
    if ((sci >= 0) && (q >= -33)) {
        bool whole = q >= 0;
        uint64_t w = 0;
        if (whole) {
            w = c0 * p10lo(q);
        } else if (((unsigned)c0 & ((1u << ((-q < 31) ? -q : 31)) - 1)) == 0) { // 2^-q divides c
            u128 unit = u128_of(p10hi(-q), p10lo(-q));
            w = (uint64_t)(c / unit);
            whole = w * unit == c;
        }
        if (whole) {
            int n = neg ? -(int)w : (int)w;
            if ((n < -6176) || (n > 6111)) return exp10General(x, rnd_mode, pfpsf);
            return bid_make(1, (int64_t)((uint64_t)(n + 6176) << 49));
        }
    }
    uint64_t o[5], p[9];
    toFixed(o, c, q);
    // x = n + the fraction, which is then at least 0
    int n = (int)o[4];
    if (neg) {
        n = -n - ((o[0] | o[1] | o[2] | o[3]) != 0);
        words_negate(o, 4);
    }
    if ((n > 6144) || (n < -6144)) return exp10General(x, rnd_mode, pfpsf);
    // Times ln 10. The error is below 2^-240.
    words_mul(p, o, 4, FIXED_LN10, 4);
    uint64_t carry = 0;
    u128 t;
    for (int i = 0; i < 4; i++) { // FIXED_LN10 is ln 10 - 2
        t = ((u128)o[i] << 1) + p[i + 4] + carry;
        p[i + 4] = (uint64_t)t;
        carry = (uint64_t)(t >> 64);
    }
    p[8] = carry;
    BID_UINT128 res;
    if (expFixed(p + 4, false, n, false, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXP10, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    return exp10General(x, rnd_mode, pfpsf);
}

// The engine's expm1: overflow and special values.
static PRIM_NOINLINE BID_UINT128 expm1General(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_expm1_ctx(bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

// e^x - 1 for |x| = c * 10^q below 2^-16: the series, with 192 bits kept after the leading
// zeros. The error is below 2^-187 of the result.
static PRIM_NOINLINE BID_UINT128 expm1Near0(bool neg, u128 c, int q, int sci, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t p[7], carry = 0;
    int sh = words_decimal(p, c, q), top = 6;
    while (p[top] == 0) top--;
    int cut = 64 * top + bitLen_u64(p[top]) - 192;
    F3 z, f; // |x| = z / 2^(192 + g), and the same as a fraction
    words_shr(z.w, 3, p, 7, cut);
    int g = sh - cut - 192;
    words_shr(f.w, 3, z.w, 3, g);
    F3 h = f3_load(FIXED_FACT[13]);
    for (int n = 12; n >= 2; n--) {
        F3 t = f3_mul(h, f);
        h = neg ? f3_sub(f3_load(FIXED_FACT[n]), t) : f3_add(f3_load(FIXED_FACT[n]), t, &carry);
    }
    F3 t = f3_mul(z, f3_mul(f, h));
    carry = 0;
    F3 y = neg ? f3_sub(z, t) : f3_add(z, t, &carry);
    uint64_t m[4] = {y.w[0], y.w[1], y.w[2], carry};
    BID_UINT128 res;
    if (d128bid_fixed_round(m, 4, 192 + g, sci, neg, 70, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXPM1, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    // Still undecided, which no input is known to be: as it is.
    d128bid_fixed_round(m, 4, 192 + g, sci, neg, 0, rnd_mode, pfpsf, &res);
    return res;
}

BID_UINT128 d128bid_expm1(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_expm1(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[0], c1 = x.w[1] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return expm1General(x, rnd_mode, pfpsf);
    u128 c = u128_of(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[1] >> 63) != 0;
    if (sci < -35) return d128bid_nudge(neg, c, q, !neg, rnd_mode, pfpsf); // x + x^2 / 2
    if (sci > 4) {
        return neg ? d128bid_nudge(true, 1, 0, false, rnd_mode, pfpsf) : expm1General(x, rnd_mode, pfpsf);
    }
    uint64_t o[5];
    toFixed(o, c, q);
    if ((o[4] == 0) && ((o[3] >> 48) == 0)) return expm1Near0(neg, c, q, sci, rnd_mode, pfpsf);
    BID_UINT128 res;
    if (neg ? (o[4] >= 85) : (o[4] >= 77)) {
        if (neg) return d128bid_nudge(true, 1, 0, false, rnd_mode, pfpsf); // e^-85 < 10^-36
        if ((o[4] <= 14200) && expFixed(o, false, 0, true, rnd_mode, pfpsf, &res)) return res;
        return expm1General(x, rnd_mode, pfpsf);
    }
    F3 y;
    int k;
    if (!expCore(o, neg, &y, &k)) return expm1General(x, rnd_mode, pfpsf);
    // |e^x - 1|, 192 fraction bits. The error is below 2^-185 (e^x), and |x| is at least 2^-16, so
    // that is below 2^-55 of a unit in the last place.
    uint64_t m[6] = {0};
    int guess;
    if (k >= 0) {
        uint64_t ten[2] = {p10lo(k), p10hi(k)}, w[5];
        words_mul(w, y.w, 3, ten, 2);
        for (int i = 0; i < 6; i++) m[i] = ((i < 5) ? w[i] << 4 : 0) | ((i > 0) ? w[i - 1] >> 60 : 0);
        u128 whole = u128_of(m[4], m[3]) - 1;
        m[3] = (uint64_t)whole;
        m[4] = (uint64_t)(whole >> 64);
        guess = (k > 0) ? k : (sci < 0) ? sci : 0;
    } else {
        int j = (15 - k) >> 4;
        uint64_t unit = p10lo(16 * j + k), scaled[4], w[8], b = 0;
        words_mul(scaled, y.w, 3, &unit, 1);
        words_mul(w, scaled, 4, FIXED_P10[j], 4);
        words_shr(m, 3, w, 8, 188 + FIXED_P10_SHIFT[j] - 192);
        for (int i = 0; i < 3; i++) b = subBorrow64(b, 0, m[i], &m[i]);
        guess = (sci < 0) ? sci : -1;
    }
    if (!d128bid_fixed_round(m, 6, 192, guess, neg, 55, rnd_mode, pfpsf, &res)) {
        d128bid_fixed_round(m, 6, 192, guess, neg, 0, rnd_mode, pfpsf, &res); // as for expm1Near0
    }
    return res;
}
