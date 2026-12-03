// SPDX-License-Identifier: MIT
// exp and exp2: x, or x ln 2, is k ln 10 + r, so the result is 10^k e^r, with e^r in [1, 10)
// found in fixed point.
#include "bid_fixed.h"

#include "D128Exp.h"
#include "D128Pow.h"

static PRIM_NOINLINE BID_UINT128 expGeneral(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_exp_ctx(shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

// |c * 10^q|, below 10^5 and at least 10^-35, as 256 fraction bits and an integer word
PRIM_ALWAYS_INLINE void toFixed(uint64_t o[5], u128 c, int q) {
    if (q >= 0) {
        o[0] = o[1] = o[2] = o[3] = 0;
        o[4] = (uint64_t)c * p10lo(q);
    } else {
        uint64_t p[7];
        int sh = words_decimal(p, c, q);
        words_shr(o, 5, p, 7, sh - 256);
    }
}

// e^x for |x| = o, at most 14200. False when undecided, or near the ends of the range.
PRIM_ALWAYS_INLINE bool expFixed(uint64_t o[5], bool neg, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    uint64_t *f = o;
    int64_t whole = (int64_t)o[4];
    if (neg) { // x, rounded down
        whole = -whole - ((f[0] | f[1] | f[2] | f[3]) != 0);
        words_negate(f, 4);
    }
    // k, then r in [0, ln 10). The estimate of k is off by at most 1.
    double t = ((double)whole + (double)f[3] * 0x1p-64) * 0.43429448190325182765;
    int64_t k = (int64_t)t;
    k -= ((double)k > t);
    uint64_t ak = (uint64_t)((k < 0) ? -k : k), kl[5], r[4], b = 0;
    words_mul(kl, &ak, 1, FIXED_LN10, 4);
    int64_t ki = (int64_t)(2 * ak + kl[4]);
    if (k >= 0) {
        for (int i = 0; i < 4; i++) b = subBorrow64(b, f[i], kl[i], &r[i]);
        whole -= ki + (int64_t)b;
    } else {
        for (int i = 0; i < 4; i++) b = addCarry64(b, f[i], kl[i], &r[i]);
        whole += ki + (int64_t)b;
    }
    if (whole < 0) {
        k--;
        b = 0;
        for (int i = 0; i < 4; i++) b = addCarry64(b, r[i], FIXED_LN10[i], &r[i]);
        whole += 2 + (int64_t)b;
    } else if ((whole > 2) || ((whole == 2) && (r[3] > FIXED_LN10[3]))) {
        k++;
        b = 0;
        for (int i = 0; i < 4; i++) b = subBorrow64(b, r[i], FIXED_LN10[i], &r[i]);
        whole -= 2 + (int64_t)b;
    }
    // r = i1/4 + i2/32 + i3/256 + s, the s < 2^-8 being low by at most 1.1 last bits
    unsigned i1 = ((unsigned)whole << 2) | (unsigned)(r[3] >> 62);
    unsigned i2 = (unsigned)(r[3] >> 59) & 7, i3 = (unsigned)(r[3] >> 56) & 7;
    if (i1 > 9) return false;
    F3 s = {{r[1], r[2], r[3] & ((UINT64_C(1) << 56) - 1)}};
    // e = e^s - 1 = s + s^2 (1/2! + s/3! + ... + s^18/20!). The high terms need 128 bits.
    u128 s2 = u128_of(s.w[2], s.w[1]), h = f3_top(FIXED_FACT[20]);
    for (int n = 19; n >= 9; n--) h = f3_top(FIXED_FACT[n]) + mulhi128(h, s2);
    F3 p = f3_of(h);
    uint64_t none;
    for (int n = 8; n >= 2; n--) p = f3_add(f3_load(FIXED_FACT[n]), f3_mul(p, s), &none);
    F3 e = f3_add(s, f3_mul(f3_mul(s, s), p), &none);
    // Last bits of error, all told: e below 2.7, m below 4.5 (2^-192); a below 1.9, and y
    // below 6 (2^-188). Times 10^33, that is below 2^-75 of a unit in the last place.
    F3 m = f3_load(EXP_T3[i3]);
    m = f3_add(f3_add(m, e, &none), f3_mul(m, e), &none);
    F3 a = f3_load(EXP_T1[i1]);
    a = f3_add(a, f3_mul(a, f3_load(EXP_T2[i2])), &none);
    F3 y = f3_add(a, f3_mul(a, m), &none);
    uint64_t ten[2] = {p10lo(33), p10hi(33)}, w[5];
    words_mul(w, y.w, 3, ten, 2);
    u128 z = u128_of((w[3] >> 60) | (w[4] << 4), (w[2] >> 60) | (w[3] << 4));
    u128 fr = u128_of((w[2] << 4) | (w[1] >> 60), (w[1] << 4) | (w[0] >> 60));
    u128 window = (u128)1 << 54, half = (u128)1 << 127;
    if ((fr + window < 2 * window) || (fr - half + window < 2 * window)) return false;
    // The last exponent in range is left out, for rounding up to the next.
    int e10 = (int)k - 33;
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
    if (expFixed(o, neg, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXP, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    return expGeneral(x, rnd_mode, pfpsf);
}

// 2^x from the engine's pow: results at the ends of the range, and undecided ones.
static PRIM_NOINLINE BID_UINT128 exp2General(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_pow_ctx(d128_fromInt64(2), shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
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
    if (expFixed(o, neg, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXP2, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    return exp2General(x, rnd_mode, pfpsf);
}
