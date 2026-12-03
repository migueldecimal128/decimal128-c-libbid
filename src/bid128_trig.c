// SPDX-License-Identifier: MIT
// Trig functions: special and tiny values. The rest is in bid_wide_impl.h.
#include "bid_wide.h"

BID_UINT128 d128bid_sin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_cos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_tan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_asin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_acos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_atan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_atan2(BID_UINT128 y, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_cosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_tanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_asinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_acosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_atanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// c * 10^q, and less or more by a relative 10^-38 at most. c is nonzero.
static BID_UINT128 nudged(bool neg, u128 c, int q, bool more, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int k = 36 - bid_digits(c);
    u128 z = c;
    for (int i = 0; i < k; i++) z *= 10;
    return d128bid_wide_result(neg, more ? z : z - 1, q - k, more ? RESIDUE_LT_HALF : RESIDUE_GT_HALF, rnd_mode, pfpsf);
}

// A zero with an exponent 40 lower, as libbid.
static BID_UINT128 zeroLower(uint64_t sign, int q) { return bid_pack(sign, (q - 40 < -6176) ? 0 : q - 40 + 6176, 0); }

static BID_UINT128 invalid(_IDEC_flags *pfpsf) {
    *pfpsf |= BID_INVALID;
    return bid_make(0, (int64_t)BID_NAN_HI);
}

static BID_UINT128 trig(WideTrig fn, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    if (bid_isInf(x)) return invalid(pfpsf);
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    uint64_t sign = x.w[1] & (uint64_t)BID_SIGN;
    int q = bid_qExp(x);
    if (c == 0) {
        if (fn == WIDE_SIN) return x;
        if (fn == WIDE_COS) return bid_pack(0, 6176, 1);
        return zeroLower(sign, q);
    }
    // |x| below 10^-20: x - x^3/6, x + x^3/3, or 1 - x^2/2
    if (q + bid_digits(c) <= -20) {
        if (fn == WIDE_COS) return nudged(false, 1, 0, false, rnd_mode, pfpsf);
        return nudged(sign != 0, c, q, fn == WIDE_TAN, rnd_mode, pfpsf);
    }
    return d128bid_wide_trig(fn, sign != 0, c, q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_sin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(WIDE_SIN, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_cos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(WIDE_COS, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_tan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return trig(WIDE_TAN, x, rnd_mode, pfpsf); }

// asin or acos
static BID_UINT128 arc(bool sine, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    if (bid_isInf(x)) return invalid(pfpsf);
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    uint64_t sign = x.w[1] & (uint64_t)BID_SIGN;
    int q = bid_qExp(x);
    if (c == 0) return sine ? zeroLower(sign, q) : d128bid_wide_angle(WIDE_ATAN2, false, false, 1, 0, 0, 0, rnd_mode, pfpsf);
    int n = bid_digits(c);
    if (q + n >= 1) { // |x| >= 1
        if ((q + n > 1) || (c != bid_ten(n - 1))) return invalid(pfpsf);
        if (!sine && (sign == 0)) return bid_pack(0, 0, 0); // the smallest exponent, as libbid
    }
    if (!sine) return d128bid_wide_angle(WIDE_ACOS, false, sign != 0, 0, 0, c, q, rnd_mode, pfpsf);
    if (q + n <= -20) return nudged(sign != 0, c, q, true, rnd_mode, pfpsf); // x + x^3/6
    return d128bid_wide_angle(WIDE_ASIN, sign != 0, false, c, q, 0, 0, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_asin(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return arc(true, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_acos(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return arc(false, x, rnd_mode, pfpsf); }

BID_UINT128 d128bid_atan(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    bool neg = (x.w[1] >> 63) != 0;
    if (bid_isInf(x)) return d128bid_wide_angle(WIDE_ATAN2, neg, false, 1, 0, 0, 0, rnd_mode, pfpsf);
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    if (c == 0) return x;
    int q = bid_qExp(x);
    if (q + bid_digits(c) <= -20) return nudged(neg, c, q, false, rnd_mode, pfpsf); // x - x^3/3
    return d128bid_wide_angle(WIDE_ATAN2, neg, false, c, q, 1, 0, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_atan2(BID_UINT128 y, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(y)) {
        if (bid_isSNaN(x)) *pfpsf |= BID_INVALID;
        return bid_quiet(y, pfpsf);
    }
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    bool neg = (y.w[1] >> 63) != 0, left = (x.w[1] >> 63) != 0, yinf = bid_isInf(y), xinf = bid_isInf(x);
    y = bid_canonical(y);
    x = bid_canonical(x);
    u128 yc = bid_coeff(y), xc = bid_coeff(x);
    int yq = bid_qExp(y), xq = bid_qExp(x);
    if (yinf || xinf) { // infinities count as 1, and anything else as 0
        yc = yinf;
        xc = xinf;
        yq = xq = 0;
    }
    if (yc == 0) {
        if (!left) return bid_pack((uint64_t)neg << 63, 0, 0); // the smallest exponent, as libbid
        return d128bid_wide_angle(WIDE_ATAN2, neg, true, 0, 0, 1, 0, rnd_mode, pfpsf);
    }
    if (!left && (xc != 0) && (yq + bid_digits(yc) - xq - bid_digits(xc) < -40)) {
        // y / x, less a relative 10^-80 at most. To 36 digits, or more.
        u128 z = yc / xc, r = yc % xc;
        int e = yq - xq;
        for (; z < 100 * ten33(); e--) {
            z = z * 10 + r * 10 / xc;
            r = r * 10 % xc;
        }
        if (r == 0) z--;
        return d128bid_wide_result(neg, z, e, (r == 0) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    return d128bid_wide_angle(WIDE_ATAN2, neg, left, yc, yq, xc, xq, rnd_mode, pfpsf);
}

static BID_UINT128 hyper(WideHyper fn, BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
    bool neg = (x.w[1] >> 63) != 0, inf = bid_isInf(x);
    uint64_t sign = x.w[1] & (uint64_t)BID_SIGN;
    x = bid_canonical(x);
    u128 c = bid_coeff(x);
    int q = bid_qExp(x);
    if (inf) {
        if ((fn == WIDE_ATANH) || ((fn == WIDE_ACOSH) && neg)) return invalid(pfpsf);
        if (fn == WIDE_TANH) return bid_pack(sign, 6176, 1);
        if (fn == WIDE_COSH) sign = 0;
        return bid_make(0, (int64_t)(sign | BID_INF_HI));
    }
    if (c == 0) {
        if (fn == WIDE_COSH) return bid_pack(0, 6176, 1);
        if (fn == WIDE_ACOSH) return invalid(pfpsf);
        if (fn == WIDE_TANH) return x;
        return (fn == WIDE_SINH) ? zeroLower(sign, q) : bid_pack(sign, 0, 0); // as libbid
    }
    int n = bid_digits(c);
    if ((fn == WIDE_ACOSH) || (fn == WIDE_ATANH)) {
        bool one = (q + n == 1) && (c == bid_ten(n - 1)), below = q + n < 1;
        if (one && (fn == WIDE_ATANH)) {
            *pfpsf |= 4; // divide by zero
            return bid_make(0, (int64_t)(sign | BID_INF_HI));
        }
        if (one && !neg) return bid_pack(0, 6176, 0);
        if ((fn == WIDE_ATANH) ? !below : (below || neg)) return invalid(pfpsf);
    }
    if (q + n <= -20) { // 1 + x^2/2, or x and a term in x^3
        if (fn == WIDE_COSH) return nudged(false, 1, 0, true, rnd_mode, pfpsf);
        return nudged(neg, c, q, (fn == WIDE_SINH) || (fn == WIDE_ATANH), rnd_mode, pfpsf);
    }
    if ((fn == WIDE_TANH) && (q + n > 2)) return nudged(neg, 1, 0, false, rnd_mode, pfpsf); // 1 - 2 e^-2x
    if (fn == WIDE_COSH) neg = false;
    if (((fn == WIDE_SINH) || (fn == WIDE_COSH)) && (q + n > 5)) { // overflow
        return d128bid_wide_result(neg, ten33(), 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    return d128bid_wide_hyper(fn, neg, c, q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_sinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(WIDE_SINH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_cosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(WIDE_COSH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_tanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(WIDE_TANH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_asinh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(WIDE_ASINH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_acosh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(WIDE_ACOSH, x, rnd_mode, pfpsf); }
BID_UINT128 d128bid_atanh(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) { return hyper(WIDE_ATANH, x, rnd_mode, pfpsf); }
