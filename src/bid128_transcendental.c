// SPDX-License-Identifier: MIT
// pow: x^y = e^(y ln x), in fixed point. Correctly rounded, where libbid's is not always. Zeros, infinities and NaNs give
// what libbid gives.
#include "bid_explog.h"

#include "D128ArithCompare.h"
#include "D128NonComputational.h"
#include "D128Pow.h"
#include "D128ToIntegral.h"

#include <math.h>

#include "bid_wide.h"

static D128 powSpecial(D128 x, D128 y, Context *ctx) {
    if (d128_isZER(x) && d128_isFNZ(y) && !d128_signFlag(y)) {
        // A zero with exponent 0, negative if x is and y is an odd integer.
        D128 whole = d128_roundToIntegralTowardZero(y);
        bool isOdd = d128_isEqual(whole, y) && d128_qExp(whole) == 0 && (d128_u128(whole).dw0 & 1) != 0;
        return d128_zero(d128_signFlag(x) && isOdd, 0);
    }
    if (d128_isSNAN(y) && d128_isEqual(x, d128_fromInt64(1))) {
        flags_set(ctx->flags, EXC754_INVALID_OPERATION);
        return d128_fromInt64(1);
    }
    return d128_pow_ctx(x, y, ctx);
}

// The engine's pow: special values and exact results.
static PRIM_NOINLINE BID_UINT128 powGeneral(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = powSpecial(bid_toEngine(x), bid_toEngine(y), &ctx);
    *pfpsf |= shim_flags(flags);
    return bid_ofEngine(r);
}

// When 192 bits do not decide, or the result is near the ends of the range.
static PRIM_NOINLINE BID_UINT128 powSlow(BID_UINT128 x, BID_UINT128 y, bool whole, bool resultNeg, _IDEC_round rnd_mode,
                                         _IDEC_flags *pfpsf) {
    u128 c = bid_coeff(x), yc = bid_coeff(y);
    int q = bid_qExp(x), yq = bid_qExp(y);
    bool yneg = (y.w[1] >> 63) != 0;
    BID_UINT128 res;
    if (!whole) {
        Flags f = flags_make();
        Context ctx = context_make(shim_round(rnd_mode), &f);
        D128 exact;
        if (d128_powExact_ctx(bid_toEngine(x), bid_toEngine(y), &ctx, &exact)) {
            *pfpsf |= shim_flags(f);
            return bid_ofEngine(exact);
        }
    }
    if (d128bid_wide_pow(false, resultNeg, c, q, yneg, yc, yq, rnd_mode, pfpsf, &res)) return res;
    // Exact, or half way. The engine is right for all but half way with a y that is not whole.
    _IDEC_flags flags = 0;
    res = powGeneral(x, y, rnd_mode, &flags);
    if (!whole && (flags == BID_INEXACT)) {
        d128bid_wide_pow(true, false, c, q, yneg, yc, yq, 3, &flags, &res);
        bool away = (rnd_mode == 2) || (rnd_mode == 4) || ((shim_round(rnd_mode) == ROUND_TIES_TO_EVEN) && ((res.w[0] & 1) != 0));
        if (away) d128bid_wide_pow(true, false, c, q, yneg, yc, yq, 2, &flags, &res);
    }
    *pfpsf |= flags;
    return res;
}

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) return powGeneral(x, y, rnd_mode, pfpsf);
    u128 c = bid_coeff(x), yc = bid_coeff(y);
    if ((c == 0) || (yc == 0)) return powGeneral(x, y, rnd_mode, pfpsf);
    int q = bid_qExp(x), yq = bid_qExp(y);
    bool xneg = (x.w[1] >> 63) != 0, yneg = (y.w[1] >> 63) != 0;
    // Whether y is a whole number, an odd one, and its size if that is below 2^64.
    bool whole = yq >= 0, odd = false, small = false;
    uint64_t n = 0;
    if (whole) {
        odd = (yq == 0) && ((yc & 1) != 0);
        small = (yq == 0) && ((yc >> 64) == 0);
        n = (uint64_t)yc;
    } else if ((yq >= -33) && (((uint64_t)yc & ((UINT64_C(1) << -yq) - 1)) == 0)) { // 2^-yq divides yc
        u128 ten = bid_ten(-yq), t = yc / ten;
        whole = t * ten == yc;
        odd = whole && ((t & 1) != 0);
        small = whole && ((t >> 64) == 0);
        n = (uint64_t)t;
    }
    if (xneg && !whole) return powGeneral(x, y, rnd_mode, pfpsf);
    bool resultNeg = xneg && odd;
    int digits = bid_digits(c);
    if (c == bid_ten(digits - 1)) { // a power of ten, or 1
        if (whole || (q + digits == 1)) return powGeneral(x, y, rnd_mode, pfpsf);
    }
    if (small) {
        if ((n == 1) || (!yneg && (n == 2))) return powGeneral(x, y, rnd_mode, pfpsf);
        int bits = ((c >> 64) != 0) ? 64 + bitLen_u64((uint64_t)(c >> 64)) : bitLen_u64((uint64_t)c);
        bits -= (c & (c - 1)) == 0;
        if (!yneg && (n <= 112) && ((uint64_t)bits * n <= 112)) return powGeneral(x, y, rnd_mode, pfpsf); // exact
    }
    // |u| = |y ln x|. ln x is from 10^-34 to 14300 in size.
    int ysci = yq + bid_digits(yc) - 1;
    uint64_t m[4] = {0};
    int shift = 192;
    bool lneg;
    u128 unit = ((q <= 0) && (q >= -34)) ? bid_ten(-q) : 0, d = (c > unit) ? c - unit : unit - c;
    if (d < (unit >> 16)) {
        lneg = c < unit;
        shift = lnNear1(d, q, lneg, m);
    } else {
        int e = (((c >> 64) != 0) ? 64 + bitLen_u64((uint64_t)(c >> 64)) : bitLen_u64((uint64_t)c)) - 1;
        u128 cf = (e == 0) ? 0 : c << (128 - e);
        uint64_t v[3] = {0, (uint64_t)cf, (uint64_t)(cf >> 64)};
        addMultiple(m, FIXED_LN10, 2, q);
        addMultiple(m, FIXED_LN2, 0, e);
        lnCore(v, m);
        lneg = (int64_t)m[3] < 0;
        if (lneg) words_negate(m, 4);
    }
    bool neg = lneg != yneg;
    double size = 0;
    if ((ysci > -50) && (ysci < 50)) {
        double l = ldexp((double)m[3] * 0x1p64 + (double)m[2], 128 - shift);
        size = l * (double)yc * pow(10, yq);
    } else if (ysci >= 50) {
        size = 1e9;
    }
    if (size > 14300) { // beyond the range
        return d128bid_wide_result(resultNeg, ten33(), (neg) ? -9000 : 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    if (size < 1e-36) return d128bid_nudge(resultNeg, 1, 0, !neg, rnd_mode, pfpsf);
    // u with 256 fraction bits. The error of ln x is below 2^-189, or 2^-172 of it as ln x is at
    // least 2^-17, and u is below 2^14, so e^u is off by less than 2^-45 of a unit in the last place.
    uint64_t p[7], w[11], o[5], ycw[2] = {(uint64_t)yc, (uint64_t)(yc >> 64)};
    p[0] = 0; // 64 more fraction bits
    words_mul(p + 1, m, 4, ycw, 2);
    shift += 64;
    if (yq >= 0) {
        uint64_t t[4];
        pow10_4(yq, &t[0], &t[1], &t[2], &t[3]);
        words_mul(w, p, 7, t, 4);
    } else {
        int j = (15 - yq) >> 4;
        uint64_t tens = p10lo(16 * j + yq), s[7];
        words_mul(w, p, 7, &tens, 1);
        // The lowest word is 0, and the highest too: m yc < 2^240 2^113, and 10^15 more fits.
        for (int i = 0; i < 7; i++) s[i] = w[i + 1];
        shift -= 64;
        words_mul(w, s, 7, FIXED_P10[j], 4);
        shift += FIXED_P10_SHIFT[j];
    }
    words_shr(o, 5, w, 11, shift - 256);
    BID_UINT128 res;
    if (expFixed(o, neg, 0, false, resultNeg, 42, rnd_mode, pfpsf, &res)) return res;
    return powSlow(x, y, whole, resultNeg, rnd_mode, pfpsf);
}
