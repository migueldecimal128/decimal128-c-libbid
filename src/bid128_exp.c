// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// exp, exp2, exp10 and expm1: x, or x ln 2, or the fraction of x times ln 10, is k ln 10 + r, so
// the result is 10^k e^r, with e^r in [1, 10) found in fixed point.
#include "bid_explog.h"

#include "bid_base2_float_kernel.h"

// Zeros, infinities and NaNs: 1, 0 or infinity, and a NaN.
static PRIM_NOINLINE BID_UINT128 expSpecial(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    if (!bid_isInf(x)) return bid_pack(0, 6176, 1);
    return ((x.w[BID_HIGH_128W] >> 63) != 0) ? bid_pack(0, 6176, 0) : bid_make(0, (int64_t)BID_INF_HI);
}

// The ends of the range, inputs extremely close to 0, and undecided results. Not for exact ones.
static PRIM_NOINLINE BID_UINT128 expSlow(FixedFn fn, bool neg, u128 c, int q, int sci, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (sci < -35) return d128bid_nudge(false, 1, 0, !neg, rnd_mode, pfpsf);
    if (sci > 4) return d128bid_wide_result(false, powerOfTen128(33), neg ? -9000 : 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    return d128bid_base2FloatExp(fn, neg, c, q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_exp(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_exp2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_exp(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[BID_LOW_128W], c1 = x.w[BID_HIGH_128W] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return expSpecial(x, pfpsf);
    u128 c = pack_128_64x64(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    if ((sci > 4) || (sci < -35)) return expSlow(FIXED_EXP, neg, c, q, sci, rnd_mode, pfpsf);
    uint64_t o[5];
    ofDecimal_fixed64_256(o, c, q);
    BID_UINT128 res;
    if (o[4] > 14200) return expSlow(FIXED_EXP, neg, c, q, sci, rnd_mode, pfpsf);
    if (expFixed(&res, o, neg, 0, false, false, 74, rnd_mode, pfpsf)) return res;
    if ((sci < -12) && d128bid_fixed_slow(&res, FIXED_EXP, neg, c, q, rnd_mode, pfpsf)) return res;
    return expSlow(FIXED_EXP, neg, c, q, sci, rnd_mode, pfpsf);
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
        uint64_t r;
        z = bid_divPow10(&r, z, 1);
        e++;
        z += (rnd_mode == 2) || (rnd_mode == 4) || ((rnd_mode == 0) && ((z & 1) != 0));
        *pfpsf |= BID_INEXACT;
    }
    return bid_make((int64_t)z, (int64_t)(((uint64_t)(e + 6176) << 49) | (uint64_t)(z >> 64)));
}

BID_UINT128 d128bid_exp2(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[BID_LOW_128W], c1 = x.w[BID_HIGH_128W] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return expSpecial(x, pfpsf);
    u128 c = pack_128_64x64(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    if (sci > 4) return expSlow(FIXED_EXP2, neg, c, q, sci, rnd_mode, pfpsf);
    if (sci < -35) { // within 10^-35 of 1, so nearer to it than to a half unit
        return neg ? fixed_result(10 * powerOfTen128(33) - 1, true, false, -34, rnd_mode, pfpsf)
                   : fixed_result(powerOfTen128(33), false, false, -33, rnd_mode, pfpsf);
    }
    if ((sci >= 0) && (sci <= 2) && (q >= -33)) {
        u128 unit = pack_128_64x64(p10hi((q < 0) ? -q : 0), p10lo((q < 0) ? -q : 0));
        u128 whole = c * p10lo((q < 0) ? 0 : q);
        if (q < 0) {
            uint64_t q0, q1, r0, r1; // c is below 10^34, so the quotient is below 2^120
            divRemPow10_recip128(&q0, &q1, &r0, &r1, (uint64_t)c, (uint64_t)(c >> 64), -q);
            whole = ((u128)q1 << 64) | q0;
        }
        if (((q >= 0) || (whole * unit == c)) && (whole <= (neg ? 50u : 112u))) {
            return exp2Whole(neg ? -(int)whole : (int)whole, rnd_mode, pfpsf);
        }
    }
    // |x| ln 2. It is low by less than 2^-240.
    uint64_t o[5], p[9];
    ofDecimal_fixed64_256(o, c, q);
    mul_u64Array(p, o, 5, FIXED_LN2, 4);
    for (int i = 0; i < 5; i++) o[i] = p[i + 4];
    BID_UINT128 res;
    if (o[4] > 14200) return expSlow(FIXED_EXP2, neg, c, q, sci, rnd_mode, pfpsf);
    if (expFixed(&res, o, neg, 0, false, false, 74, rnd_mode, pfpsf)) return res;
    if ((sci < -12) && d128bid_fixed_slow(&res, FIXED_EXP2, neg, c, q, rnd_mode, pfpsf)) return res;
    return expSlow(FIXED_EXP2, neg, c, q, sci, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_exp10(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_exp10(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[BID_LOW_128W], c1 = x.w[BID_HIGH_128W] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) return expSpecial(x, pfpsf);
    u128 c = pack_128_64x64(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    if (sci > 3) return expSlow(FIXED_EXP10, neg, c, q, 5, rnd_mode, pfpsf);
    if (sci < -35) { // within 10^-35 ln 10 of 1, so nearer to it than to a half unit
        return neg ? fixed_result(10 * powerOfTen128(33) - 1, true, false, -34, rnd_mode, pfpsf)
                   : fixed_result(powerOfTen128(33), false, false, -33, rnd_mode, pfpsf);
    }
    // A whole x is the only exact one, and there is no half way.
    if ((sci >= 0) && (q >= -33)) {
        bool whole = q >= 0;
        uint64_t w = 0;
        if (whole) {
            w = c0 * p10lo(q);
        } else if (((unsigned)c0 & ((1u << ((-q < 31) ? -q : 31)) - 1)) == 0) { // 2^-q divides c
            u128 unit = pack_128_64x64(p10hi(-q), p10lo(-q));
            uint64_t q1, r0, r1; // c is below 10^34, so the quotient is below 2^120
            divRemPow10_recip128(&w, &q1, &r0, &r1, (uint64_t)c, (uint64_t)(c >> 64), -q);
            whole = w * unit == c;
        }
        if (whole) {
            int n = neg ? -(int)w : (int)w;
            if ((n < -6176) || (n > 6144)) return expSlow(FIXED_EXP10, neg, c, q, 5, rnd_mode, pfpsf);
            // The preferred exponent is 0 (IEEE 754-2019 9.2.2); this is as near as 34 digits allow.
            int zeros = (n <= 0) ? 0 : (n < 33) ? n : 33;
            return bid_pack(0, n - zeros + 6176, bid_ten(zeros));
        }
    }
    uint64_t o[5], p[9];
    ofDecimal_fixed64_256(o, c, q);
    // x = n + the fraction, which is then at least 0
    int n = (int)o[4];
    if (neg) {
        n = -n - ((o[0] | o[1] | o[2] | o[3]) != 0);
        neg_u64Array(o, 4);
    }
    if ((n > 6144) || (n < -6144)) return expSlow(FIXED_EXP10, neg, c, q, sci, rnd_mode, pfpsf);
    // Times ln 10. The error is below 2^-240.
    mul_u64Array(p, o, 4, FIXED_LN10, 4);
    uint64_t carry = 0;
    u128 t;
    for (int i = 0; i < 4; i++) { // FIXED_LN10 is ln 10 - 2
        t = ((u128)o[i] << 1) + p[i + 4] + carry;
        p[i + 4] = (uint64_t)t;
        carry = (uint64_t)(t >> 64);
    }
    p[8] = carry;
    BID_UINT128 res;
    if (expFixed(&res, p + 4, false, n, false, false, 74, rnd_mode, pfpsf)) return res;
    if ((sci < -12) && d128bid_fixed_slow(&res, FIXED_EXP10, neg, c, q, rnd_mode, pfpsf)) return res;
    return expSlow(FIXED_EXP10, neg, c, q, sci, rnd_mode, pfpsf);
}

// e^x - 1 for |x| = c * 10^q below 2^-16: the series, with 192 bits kept after the leading
// zeros. The error is below 2^-187 of the result.
static PRIM_NOINLINE BID_UINT128 expm1Near0(bool neg, u128 c, int q, int sci, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t p[7], carry = 0;
    int sh = ofDecimal_u64Array(p, c, q), top = 6;
    while (p[top] == 0) top--;
    int cut = 64 * top + bitLen_u64(p[top]) - 192;
    Fixed192 z, f; // |x| = z / 2^(192 + g), and the same as a fraction
    shr_u64Array(z.w, 3, p, 7, cut);
    int g = sh - cut - 192;
    shr_u64Array(f.w, 3, z.w, 3, g);
    Fixed192 h = load_fixed192(FIXED_FACT[13]);
    for (int n = 12; n >= 2; n--) {
        Fixed192 t = mul_fixed192(h, f);
        h = neg ? sub_fixed192(load_fixed192(FIXED_FACT[n]), t) : add_fixed192(&carry, load_fixed192(FIXED_FACT[n]), t);
    }
    Fixed192 t = mul_fixed192(z, mul_fixed192(f, h));
    carry = 0;
    Fixed192 y = neg ? sub_fixed192(z, t) : add_fixed192(&carry, z, t);
    uint64_t m[4] = {y.w[0], y.w[1], y.w[2], carry};
    BID_UINT128 res;
    if (d128bid_fixed_round(&res, m, 4, 192 + g, sci, neg, 70, rnd_mode, pfpsf)) return res;
    if ((sci < -12) && d128bid_fixed_slow(&res, FIXED_EXPM1, neg, c, q, rnd_mode, pfpsf)) return res;
    // Still undecided, which no input is known to be: as it is.
    d128bid_fixed_round(&res, m, 4, 192 + g, sci, neg, 0, rnd_mode, pfpsf);
    return res;
}

BID_UINT128 d128bid_expm1(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_expm1(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[BID_LOW_128W], c1 = x.w[BID_HIGH_128W] & BID_HI49;
    if (!bid_admit(x) || ((c0 | c1) == 0)) {
        if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
        if (bid_isInf(x) && ((x.w[BID_HIGH_128W] >> 63) != 0)) return bid_pack((uint64_t)BID_SIGN, 6176, 1);
        return bid_isInf(x) ? bid_canonical(x) : bid_pack(x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN, 6176, 0);
    }
    u128 c = pack_128_64x64(c1, c0);
    int q = bid_qExp(x), sci = q + digitLen_u128(c0, c1) - 1;
    bool neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    if (sci < -35) return d128bid_nudge(neg, c, q, !neg, rnd_mode, pfpsf); // x + x^2 / 2
    if (sci > 4) {
        return neg ? d128bid_nudge(true, 1, 0, false, rnd_mode, pfpsf) : expSlow(FIXED_EXPM1, neg, c, q, sci, rnd_mode, pfpsf);
    }
    uint64_t o[5];
    ofDecimal_fixed64_256(o, c, q);
    if ((o[4] == 0) && ((o[3] >> 48) == 0)) return expm1Near0(neg, c, q, sci, rnd_mode, pfpsf);
    BID_UINT128 res;
    if (neg ? (o[4] >= 85) : (o[4] >= 77)) {
        if (neg) return d128bid_nudge(true, 1, 0, false, rnd_mode, pfpsf); // e^-85 < 10^-36
        if ((o[4] <= 14200) && expFixed(&res, o, false, 0, true, false, 74, rnd_mode, pfpsf)) return res;
        return expSlow(FIXED_EXPM1, neg, c, q, sci, rnd_mode, pfpsf);
    }
    Fixed192 y;
    int k;
    if (!expCore(&y, &k, o, neg)) return expSlow(FIXED_EXPM1, neg, c, q, sci, rnd_mode, pfpsf);
    // |e^x - 1|, 192 fraction bits. The error is below 2^-185 (e^x), and |x| is at least 2^-16, so
    // that is below 2^-55 of a unit in the last place.
    uint64_t m[6] = {0};
    int guess;
    if (k >= 0) {
        uint64_t ten[2] = {p10lo(k), p10hi(k)}, w[5];
        mul_u64Array(w, y.w, 3, ten, 2);
        for (int i = 0; i < 6; i++) m[i] = ((i < 5) ? w[i] << 4 : 0) | ((i > 0) ? w[i - 1] >> 60 : 0);
        u128 whole = pack_128_64x64(m[4], m[3]) - 1;
        m[3] = (uint64_t)whole;
        m[4] = (uint64_t)(whole >> 64);
        guess = (k > 0) ? k : (sci < 0) ? sci : 0;
    } else {
        int j = (15 - k) >> 4;
        uint64_t unit = p10lo(16 * j + k), scaled[4], w[8], b = 0;
        mul_u64Array(scaled, y.w, 3, &unit, 1);
        mul_u64Array(w, scaled, 4, FIXED_P10[j], 4);
        shr_u64Array(m, 3, w, 8, 188 + FIXED_P10_SHIFT[j] - 192);
        for (int i = 0; i < 3; i++) b = subBorrow64(&m[i], b, 0, m[i]);
        guess = (sci < 0) ? sci : -1;
    }
    if (!d128bid_fixed_round(&res, m, 6, 192, guess, neg, 55, rnd_mode, pfpsf)) {
        d128bid_fixed_round(&res, m, 6, 192, guess, neg, 0, rnd_mode, pfpsf); // as for expm1Near0
    }
    return res;
}
