// SPDX-License-Identifier: MIT
// exp, exp2 and exp10: x, or x ln 2, or the fraction of x times ln 10, is k ln 10 + r, so
// the result is 10^k e^r, with e^r in [1, 10) found in fixed point.
#include "bid_explog.h"

#include "D128Exp.h"
#include "D128Pow.h"

static PRIM_NOINLINE BID_UINT128 expGeneral(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_exp_ctx(bid_toEngine(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

// The same times 10^n, rounded. False when undecided, or near the ends of the range.
PRIM_ALWAYS_INLINE bool expFixed(uint64_t o[5], bool neg, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    F3 y;
    int k;
    if (!expCore(o, neg, &y, &k)) return false;
    uint64_t ten[2] = {p10lo(33), p10hi(33)}, w[5];
    words_mul(w, y.w, 3, ten, 2);
    u128 z = u128_of((w[3] >> 60) | (w[4] << 4), (w[2] >> 60) | (w[3] << 4));
    u128 fr = u128_of((w[2] << 4) | (w[1] >> 60), (w[1] << 4) | (w[0] >> 60));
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
    if (expFixed(o, neg, 0, rnd_mode, pfpsf, &res)) return res;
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
    if (expFixed(o, neg, 0, rnd_mode, pfpsf, &res)) return res;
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
    if (expFixed(p + 4, false, n, rnd_mode, pfpsf, &res)) return res;
    if ((sci < -12) && d128bid_fixed_slow(FIXED_EXP10, neg, c, q, rnd_mode, pfpsf, &res)) return res;
    return exp10General(x, rnd_mode, pfpsf);
}
