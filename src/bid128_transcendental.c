// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// pow: x^y = e^(y ln x), in fixed point, or by squaring for whole powers up to 1000. Correctly
// rounded, where libbid's is not always. For zeros, infinities and NaNs, as libbid, but with
// the exponents of IEEE 754-2019 9.2.2.
#include "bid_explog.h"

#include <math.h>

#include "bid_base2_float_kernel.h"

BID_UINT128 d128bid_mul(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_div(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

static bool isOne(BID_UINT128 x) { // |x| is 1, for a canonical x
    int q = bid_qExp(x);
    return bid_isFinite(x) && (q <= 0) && (q >= -33) && (bid_coeff(x) == bid_ten(-q));
}

// 0: not whole. 1: whole and even. 2: odd. For a canonical y that is not 0.
static int wholeness(u128 yc, int yq, uint64_t *low, bool *fits) {
    if (yq < 0) {
        // 2^-yq has to divide yc, and 10^-yq
        if ((yq < -33) || (((uint64_t)yc & ((UINT64_C(1) << -yq) - 1)) != 0)) return 0;
        u128 ten = bid_ten(-yq), t = yc / ten;
        if (t * ten != yc) return 0;
        yc = t;
    }
    *fits = (yq <= 0) && ((yc >> 64) == 0);
    *low = (uint64_t)yc;
    return ((yq <= 0) && ((yc & 1) != 0)) ? 2 : 1;
}

// floor(y * q), limited to -100000 to 100000. q is x's exponent.
static int preferredExponent(int q, bool yneg, u128 yc, int yq) {
    bool neg = (q < 0) != yneg;
    u128 t = yc * (unsigned)((q < 0) ? -q : q); // below 2^126
    if (yq < 0) {
        u128 ten = (yq < -38) ? 0 : bid_ten(-yq), whole = (ten == 0) ? 0 : t / ten;
        t = whole + (neg && ((ten == 0) ? (t != 0) : (whole * ten != t)));
    }
    for (; (yq > 0) && (t != 0) && (t < 100000); yq--) t *= 10;
    int p = (t > 100000) ? 100000 : (int)t;
    return neg ? -p : p;
}

// coeff 10^e, its exponent lowered to the preferred one, or as near to it as 34 digits allow.
static BID_UINT128 lowerTo(int preferred, bool neg, u128 coeff, int e, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if ((preferred < e) && (e > -6176)) {
        int pad = e - preferred, room = 34 - bid_digits(coeff);
        pad = (pad > room) ? room : pad;
        pad = (pad > e + 6176) ? e + 6176 : pad;
        if (pad > 0) {
            coeff *= bid_ten(pad);
            e -= pad;
        }
    }
    return d128bid_wide_result(neg, coeff, e, RESIDUE_EXACT, rnd_mode, pfpsf);
}

// Either is a zero, an infinity or a NaN.
static PRIM_NOINLINE BID_UINT128 powSpecial(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    const BID_UINT128 one = bid_pack(0, 6176, 1);
    x = bid_canonical(x);
    y = bid_canonical(y);
    bool xneg = (x.w[BID_HIGH_128W] >> 63) != 0, yneg = (y.w[BID_HIGH_128W] >> 63) != 0;
    if (bid_isZero(y) && !bid_isSNaN(x)) return one;
    if (isOne(x) && !xneg && bid_isNaN(y)) { // a signaling NaN raises invalid, as libbid
        *pfpsf |= bid_isSNaN(y) ? BID_INVALID : 0;
        return one;
    }
    if (bid_isNaN(x) || bid_isNaN(y)) return bid_quiet2(x, y, pfpsf);
    // The preferred exponent, floor(y * Q(x)), where Q is infinite for an infinity. The unknown 0 times
    // infinity is taken as 0.
    int preferred;
    if (bid_isInf(x)) {
        preferred = yneg ? -100000 : 100000;
    } else if (bid_isInf(y)) {
        preferred = (bid_qExp(x) == 0) ? 0 : ((bid_qExp(x) < 0) != yneg) ? -100000 : 100000;
    } else {
        preferred = preferredExponent(bid_qExp(x), yneg, bid_coeff(y), bid_qExp(y));
    }
    int zeroExp = ((preferred < -6176) ? -6176 : (preferred > 6111) ? 6111 : preferred) + 6176;
    if (bid_isInf(y)) {
        if (isOne(x)) return lowerTo(preferred, false, 1, 0, 0, pfpsf);
        bool small = bid_isFinite(x) && (bid_isZero(x) || (bid_qExp(x) + bid_digits(bid_coeff(x)) <= 0));
        return (small != yneg) ? bid_pack(0, zeroExp, 0) : bid_make(0, (int64_t)BID_INF_HI);
    }
    uint64_t low;
    bool fits, odd = wholeness(bid_coeff(y), bid_qExp(y), &low, &fits) == 2;
    uint64_t sign = (xneg && odd) ? (uint64_t)BID_SIGN : 0;
    if (bid_isZero(x) && yneg) *pfpsf |= 0x04; // divide by zero
    return (bid_isZero(x) == yneg) ? bid_make(0, (int64_t)(sign | BID_INF_HI)) : bid_pack(sign, zeroExp, 0);
}

static bool mulBelowTen35(u128 *a, u128 b) { // a *= b; false if that is too large
    const u128 limit = bid_ten(35);
    if ((b != 0) && (*a > (limit - 1) / b)) return false;
    *a *= b;
    return true;
}

// v = its square root or fifth root; false if that is not whole
static bool root2(u128 *v) {
    uint64_t s = (uint64_t)sqrt((double)*v);
    while ((u128)s * s > *v) s--;
    while (((u128)s + 1) * (s + 1) <= *v) s++;
    if ((u128)s * s != *v) return false;
    *v = s;
    return true;
}

static bool root5(u128 *v) {
    uint64_t s = (uint64_t)(pow((double)*v, 0.2) + 0.5); // below 7 * 10^6
    if ((u128)(s * s) * (s * s) * s != *v) return false;
    *v = s;
    return true;
}

static int twos(u128 *v) {
    int n = 0;
    while (((uint64_t)*v & 1) == 0) {
        *v >>= 1;
        n++;
    }
    return n;
}

static int fives(u128 *v) {
    int n = 0;
    while (*v % 5 == 0) {
        *v /= 5;
        n++;
    }
    return n;
}

// (c 10^q)^y = coeff * 10^e exactly, with at most 35 digits (35 can be half way); false if it is not so.
// y = m / n in lowest terms, n = 2^a2 5^a5. c 10^q = 2^A 5^B w, w prime to 10. Then n has to
// divide A and B, and w to be r^n, and the result is 2^(A m/n) 5^(B m/n) r^m. Not for 1 unless
// y is below 2^40. Where the exponent is beyond the range it can be false.
static bool powExact(u128 c, int q, bool yneg, u128 m, int yq, u128 *coeff, int *e) {
    while ((yq < 0) && (((uint64_t)m & 1) == 0) && (m % 10 == 0)) {
        m /= 10;
        yq++;
    }
    for (; yq > 0; yq--) {
        if ((m >> 40) != 0) return false;
        m *= 10;
    }
    int a2 = -yq, a5 = -yq;
    while ((a2 > 0) && (((uint64_t)m & 1) == 0)) {
        m >>= 1;
        a2--;
    }
    while ((a5 > 0) && (m % 5 == 0)) {
        m /= 5;
        a5--;
    }
    // |A| and |B| are below 2^14
    if ((a2 > 14) || (a5 > 6) || ((m >> 40) != 0)) return false;
    int64_t n = (int64_t)1 << a2;
    for (int i = 0; i < a5; i++) n *= 5;
    int64_t A = twos(&c) + q, B = fives(&c) + q;
    if ((A % n != 0) || (B % n != 0)) return false;
    u128 r = 1;
    if (c != 1) { // r is at least 3, so n and m are below 74
        if (yneg || (n > 73) || (m > 73)) return false;
        for (int i = 0; i < a5; i++) {
            if (!root5(&c)) return false;
        }
        for (int i = 0; i < a2; i++) {
            if (!root2(&c)) return false;
        }
        for (int i = (int)m; i > 0; i--) {
            if (!mulBelowTen35(&r, c)) return false;
        }
    }
    int64_t k = (yneg) ? -(int64_t)m : (int64_t)m, two = A / n * k, five = B / n * k;
    int64_t more = two - five, low = (more > 0) ? five : two;
    if ((more > 116) || (more < -50) || (low < -20000) || (low > 20000)) return false;
    u128 f = 1;
    if (more >= 0) {
        f <<= more;
    } else {
        for (int64_t i = more; i < 0; i++) f *= 5;
    }
    if (!mulBelowTen35(&r, f)) return false;
    *coeff = r;
    *e = (int)low;
    return true;
}

// An exact result, with the exponent as close as it can be to floor(y * q).
static BID_UINT128 exactResult(bool resultNeg, u128 coeff, int e, int q, bool yneg, u128 yc, int yq, _IDEC_round rnd_mode,
                               _IDEC_flags *pfpsf) {
    return lowerTo(preferredExponent(q, yneg, yc, yq), resultNeg, coeff, e, rnd_mode, pfpsf);
}

// v * 10 if v is below a tenth, and then 1 less in *e
PRIM_ALWAYS_INLINE FixedThreeWords atLeastTenth(FixedThreeWords v, int *e) {
    if (v.w[2] >= UINT64_C(0x1999999999999999)) return v;
    (*e)--;
    u128 t = (u128)v.w[0] * 10;
    v.w[0] = (uint64_t)t;
    t = (u128)v.w[1] * 10 + (uint64_t)(t >> 64);
    v.w[1] = (uint64_t)t;
    v.w[2] = v.w[2] * 10 + (uint64_t)(t >> 64);
    return v;
}

// (c 10^q)^n by squaring, for n from 1 to 1000. False when undecided, or near the ends of the range.
static PRIM_NOINLINE bool powWhole(u128 c, int q, int digits, uint64_t n, bool resultNeg, _IDEC_round rnd_mode,
                                   _IDEC_flags *pfpsf, BID_UINT128 *res) {
    // x = v 10^(q + digits), with v from 0.1 to 1
    c *= bid_ten(34 - digits);
    uint64_t cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)}, p[5], w[5];
    wordsMultiply(p, FIXED_TENTH34, 3, cw, 2);
    FixedThreeWords x, v;
    for (int i = 0; i < 3; i++) x.w[i] = (p[i + 1] >> 48) | (p[i + 2] << 16);
    v = x;
    int e = 0; // the power so far, of v, is v 10^e
    for (int i = bitLen_u64(n) - 2; i >= 0; i--) {
        e *= 2;
        v = atLeastTenth(fixedSquare(v), &e);
        if (((n >> i) & 1) != 0) v = atLeastTenth(fixedMultiply(v, x), &e);
    }
    // The relative error, in 2^-192: that of x is below 12, as it is at least a tenth. A square or
    // product drops less than 1 from a value that is at least a hundredth, so less than 101. Squaring
    // also doubles the error so far, and multiplying by x adds that of x. For the nth power it is
    // below 12 n + 2 101 n, which is 214 n. That is below 2^-174 for n up to 1000, and below 2^-61
    // of a unit in the last place.
    uint64_t ten[2] = {p10lo(34), p10hi(34)};
    wordsMultiply(w, v.w, 3, ten, 2);
    u128 z = wordsToUnsigned128(w[4], w[3]), fr = wordsToUnsigned128(w[2], w[1]), gap = (u128)1 << (128 - 60), half = (u128)1 << 127;
    if ((fr + gap < 2 * gap) || (fr - half + gap < 2 * gap)) return false;
    int e10 = e + (int)n * (q + digits) - 34;
    // The last exponent in range is left out, for rounding up to the next.
    if ((z < fixedTen(33)) || (e10 < -6176) || (e10 > 6110)) return false;
    *res = fixed_result(z, fr >= half, resultNeg, e10, rnd_mode, pfpsf);
    return true;
}

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_pow(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) return powSpecial(x, y, pfpsf);
    u128 c = bid_coeff(x), yc = bid_coeff(y);
    if ((c == 0) || (yc == 0)) return powSpecial(x, y, pfpsf);
    int q = bid_qExp(x), yq = bid_qExp(y);
    bool xneg = (x.w[BID_HIGH_128W] >> 63) != 0, yneg = (y.w[BID_HIGH_128W] >> 63) != 0, small = false;
    uint64_t n = 0; // y, if it is whole and small
    int whole = wholeness(yc, yq, &n, &small);
    if (xneg && (whole == 0)) return bid_invalid(pfpsf);
    bool resultNeg = xneg && (whole == 2);
    int digits = bid_digits(c), e;
    bool maybe = false; // whether to see first if it is exact
    u128 coeff;
    if (small) {
        if (n == 1) return yneg ? d128bid_div(bid_pack(0, 6176, 1), x, rnd_mode, pfpsf) : x;
        if (!yneg && (n == 2)) return d128bid_mul(x, x, rnd_mode, pfpsf);
        int bits = ((c >> 64) != 0) ? 64 + bitLen_u64((uint64_t)(c >> 64)) : bitLen_u64((uint64_t)c);
        bits -= (c & (c - 1)) == 0;
        maybe = !yneg && (n <= 112) && ((uint64_t)bits * n <= 112);
    }
    if (c == bid_ten(digits - 1)) { // a power of ten
        if (q + digits == 1) return exactResult(resultNeg, 1, 0, q, yneg, yc, yq, rnd_mode, pfpsf);
        maybe = whole != 0;
    }
    if (maybe && powExact(c, q, yneg, yc, yq, &coeff, &e)) {
        return exactResult(resultNeg, coeff, e, q, yneg, yc, yq, rnd_mode, pfpsf);
    }
    if (small && !yneg && (n <= 1000)) {
        BID_UINT128 res;
        if (powWhole(c, q, digits, n, resultNeg, rnd_mode, pfpsf, &res)) return res;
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
        if (lneg) wordsNegate(m, 4);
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
        return d128bid_wide_result(resultNeg, fixedTen(33), (neg) ? -9000 : 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    if (size < 1e-36) return d128bid_nudge(resultNeg, 1, 0, !neg, rnd_mode, pfpsf);
    // u with 256 fraction bits. The error of ln x is below 2^-189, or 2^-172 of it as ln x is at
    // least 2^-17, and u is below 2^14, so e^u is off by less than 2^-45 of a unit in the last place.
    uint64_t p[7], w[11], o[5], ycw[2] = {(uint64_t)yc, (uint64_t)(yc >> 64)};
    p[0] = 0; // 64 more fraction bits
    wordsMultiply(p + 1, m, 4, ycw, 2);
    shift += 64;
    if (yq >= 0) {
        uint64_t t[4];
        pow10_4(yq, &t[0], &t[1], &t[2], &t[3]);
        wordsMultiply(w, p, 7, t, 4);
    } else {
        int j = (15 - yq) >> 4;
        uint64_t tens = p10lo(16 * j + yq), s[7];
        wordsMultiply(w, p, 7, &tens, 1);
        // The lowest word is 0, and the highest too: m yc < 2^240 2^113, and 10^15 more fits.
        for (int i = 0; i < 7; i++) s[i] = w[i + 1];
        shift -= 64;
        wordsMultiply(w, s, 7, FIXED_P10[j], 4);
        shift += FIXED_P10_SHIFT[j];
    }
    wordsShiftRight(o, 5, w, 11, shift - 256);
    BID_UINT128 res;
    if (expFixed(o, neg, 0, false, resultNeg, 42, rnd_mode, pfpsf, &res)) return res;
    if (powExact(c, q, yneg, yc, yq, &coeff, &e)) {
        return exactResult(resultNeg, coeff, e, q, yneg, yc, yq, rnd_mode, pfpsf);
    }
    return d128bid_base2FloatPow(resultNeg, c, q, yneg, yc, yq, rnd_mode, pfpsf);
}
