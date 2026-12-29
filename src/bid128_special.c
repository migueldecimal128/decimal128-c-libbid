// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// lgamma, tgamma, erf and erfc: special, exact and nearly exact results.
#include "bid_special_fast.h"

#define INF_HI UINT64_C(0x7800000000000000)
#define NAN_HI UINT64_C(0x7c00000000000000)
#define SIGN_HI (UINT64_C(1) << 63)

PRIM_ALWAYS_INLINE BID_UINT128 words(uint64_t hi, uint64_t lo) {
    BID_UINT128 r = BID128_INIT_LOW_HIGH(lo, hi);
    return r;
}
static BID_UINT128 whole(bool neg, unsigned v) { return words(((uint64_t)neg << 63) | (UINT64_C(6176) << 49), v); }

PRIM_ALWAYS_INLINE int digits(u128 c) { return digitLen_u128((uint64_t)c, (uint64_t)(c >> 64)); }
PRIM_ALWAYS_INLINE u128 ten(int k) { return pack_128_64x64(p10hi(k), p10lo(k)); }

typedef struct {
    u128 c, fracC, whole; // |x| = c 10^q; its distance to the nearest integer, whole, fracC 10^q
    int q, sci;
    bool neg, isInt, odd, up; // odd: floor |x| is; up: the nearest integer is above |x|
} Arg;

static Arg split(BID_UINT128 x) {
    Arg a;
    a.c = pack_128_64x64(x.w[BID_HIGH_128W] & BID_HI49, x.w[BID_LOW_128W]);
    a.q = bid_qExp(x);
    a.sci = a.q + digits(a.c) - 1;
    a.neg = (x.w[BID_HIGH_128W] >> 63) != 0;
    a.fracC = 0;
    a.isInt = true;
    a.odd = a.up = false;
    a.whole = 0;
    if (a.q >= 0) {
        if (a.sci < 19) a.whole = a.c * p10lo(a.q);
    } else {
        if (a.sci < -1) {
            a.fracC = a.c;
            a.isInt = false;
        } else {
            u128 one = ten((-a.q > 34) ? 34 : -a.q); // q is at least -34 here
            uint64_t q0, q1, r0, r1; // c is below 10^34, so the quotient is below 2^120
            divRemPow10_recip128(&q0, &q1, &r0, &r1, (uint64_t)a.c, (uint64_t)(a.c >> 64), (-a.q > 34) ? 34 : -a.q);
            u128 f = ((u128)r1 << 64) | r0;
            a.whole = ((u128)q1 << 64) | q0;
            a.odd = ((uint64_t)a.whole & 1) != 0;
            a.isInt = f == 0;
            a.up = f > one - f;
            a.fracC = a.up ? one - f : f;
            a.whole += a.up;
        }
    }
    return a;
}

// |x| >= n, for 1 <= |x| < 1000
PRIM_ALWAYS_INLINE bool atLeast(const Arg *a, unsigned n) {
    return (a->q >= 0) ? (a->c * p10lo(a->q) >= n) : (a->c >= n * ten(-a->q));
}

// |Gamma(x)| = 1/|x| - 0.577... for tiny x > 0, and + for x < 0. Decided by that only when
// 1/|x| is, or is half way between, 34-digit numbers: c, without zeros, is a power of 2 or 5.
static bool tinyGamma(const Arg *a, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    u128 c = a->c, m = 1;
    int e = -a->q;
    for (uint64_t r;;) { // the zeros off c
        u128 t = bid_divPow10(c, 1, &r);
        if (r != 0) break;
        c = t;
        e--;
    }
    while ((c & 1) == 0) {
        c >>= 1;
        e--;
        if (m >= ten(34)) return false;
        m *= 5;
    }
    for (u128 t; bid_divExact5(c, &t);) {
        c = t;
        e--;
        m *= 2;
    }
    if ((c != 1) || (m >= 10 * ten(34))) return false;
    // 1/|x| = m 10^e. To 35 digits, the last one for the half.
    while (m < ten(34)) {
        m *= 10;
        e--;
    }
    uint64_t lastDigit;
    u128 z = bid_divPow10(m, 1, &lastDigit);
    unsigned last = (unsigned)lastDigit;
    if ((last != 0) && (last != 5)) return false;
    e++;
    Residue r;
    if (last == 5) {
        r = a->neg ? RESIDUE_GT_HALF : RESIDUE_LT_HALF;
    } else if (a->neg) {
        r = RESIDUE_LT_HALF;
    } else {
        r = RESIDUE_GT_HALF;
        z--;
        if (z < powerOfTen128(33)) {
            z = 10 * powerOfTen128(33) - 1;
            e--;
        }
    }
    *res = d128bid_wide_result(a->neg, z, e, r, rnd_mode, pfpsf);
    return true;
}

BID_UINT128 d128bid_tgamma(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_lgamma(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_erf(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_erfc(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

PRIM_ALWAYS_INLINE bool isNan(BID_UINT128 x) { return (x.w[BID_HIGH_128W] & NAN_HI) == NAN_HI; }
PRIM_ALWAYS_INLINE bool isInf(BID_UINT128 x) { return (x.w[BID_HIGH_128W] & NAN_HI) == INF_HI; }
PRIM_ALWAYS_INLINE bool isZero(BID_UINT128 x) { return !bid_admit(x) || ((x.w[BID_LOW_128W] | (x.w[BID_HIGH_128W] & BID_HI49)) == 0); }

BID_UINT128 d128bid_tgamma(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_HI;
    if (isNan(x)) return bid_quiet(x, pfpsf);
    if (isInf(x)) {
        if (sign == 0) return words(INF_HI, 0);
        *pfpsf |= 1;
        return words(NAN_HI, 0);
    }
    if (isZero(x)) {
        *pfpsf |= 4;
        return words(sign | INF_HI, 0);
    }
    Arg a = split(x);
    BID_UINT128 res;
    if (a.isInt && a.neg) {
        *pfpsf |= 1;
        return words(NAN_HI, 0);
    }
    if (a.sci > 3) return d128bid_wide_result(a.neg && !a.odd, powerOfTen128(33), a.neg ? -9000 : 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    if (a.isInt) {
        unsigned n = (a.q < 0) ? (unsigned)bid_divPow10Wide(a.c, (-a.q > 38) ? 38 : -a.q, &(bool){false})
                               : (unsigned)a.c * (unsigned)p10lo(a.q);
        if (n <= 37) { // (n - 1)! is exact
            u128 m = 1;
            int e = 0;
            for (unsigned i = 2; i < n; i++) {
                m *= i;
                for (uint64_t r;;) {
                    u128 t = bid_divPow10(m, 1, &r);
                    if (r != 0) break;
                    m = t;
                    e++;
                }
            }
            for (; (e > 0) && (m < powerOfTen128(33)); e--) m *= 10;
            return bid_make((int64_t)m, (int64_t)(((uint64_t)(e + 6176) << 49) | (uint64_t)(m >> 64)));
        }
    }
    if ((a.sci < -40) && tinyGamma(&a, rnd_mode, pfpsf, &res)) return res;
    if (fastGamma(false, a.neg, a.c, a.q, a.sci, a.fracC, a.whole, a.up, a.odd, rnd_mode, pfpsf, &res)) return res;
    return d128bid_base2FloatGamma(false, a.neg, a.c, a.q, a.fracC, a.q, a.odd, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_lgamma(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (isNan(x)) return bid_quiet(x, pfpsf);
    if (isInf(x)) return words(INF_HI, 0);
    if (isZero(x)) {
        *pfpsf |= 4;
        return words(INF_HI, 0);
    }
    BID_UINT128 res;
    Arg a = split(x);
    if (a.isInt) {
        if (a.neg) {
            *pfpsf |= 4;
            return words(INF_HI, 0);
        }
        if ((a.sci == 0) && atLeast(&a, 1) && !atLeast(&a, 3)) return whole(false, 0);
    }
    if (a.sci > 6141) return d128bid_wide_result(false, powerOfTen128(33), 9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    if (fastGamma(true, a.neg, a.c, a.q, a.sci, a.fracC, a.whole, a.up, a.odd, rnd_mode, pfpsf, &res)) return res;
    return d128bid_base2FloatGamma(true, a.neg, a.c, a.q, a.fracC, a.q, a.odd, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_erf(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_HI;
    if (isNan(x)) return bid_quiet(x, pfpsf);
    if (isInf(x)) return whole(sign != 0, 1);
    if (isZero(x)) { // an exponent 33 lower, as libbid; its exponent is elsewhere in the large form
        int e = (bid_special(x.w[BID_HIGH_128W]) != 0) ? (int)((x.w[BID_HIGH_128W] >> 47) & 0x3fff) : (int)((x.w[BID_HIGH_128W] >> 49) & 0x3fff);
        return words(sign | ((uint64_t)((e > 33) ? e - 33 : 0) << 49), 0);
    }
    BID_UINT128 res;
    Arg a = split(x);
    // 1 - erf(9) is below 10^-36
    if ((a.sci > 0) || ((a.sci == 0) && atLeast(&a, 9))) {
        return d128bid_wide_result(a.neg, 10 * powerOfTen128(33) - 1, -34, RESIDUE_GT_HALF, rnd_mode, pfpsf);
    }
    if (fastErf(false, a.neg, a.c, a.q, a.sci, rnd_mode, pfpsf, &res)) return res;
    return d128bid_base2FloatErf(false, a.neg, a.c, a.q, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_erfc(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t sign = x.w[BID_HIGH_128W] & SIGN_HI;
    if (isNan(x)) return bid_quiet(x, pfpsf);
    if (isInf(x)) return whole(false, (sign != 0) ? 2 : 0);
    if (isZero(x)) return whole(false, 1);
    BID_UINT128 res;
    Arg a = split(x);
    if (a.sci < -36) { // 1 - 1.13 x
        return a.neg ? d128bid_wide_result(false, powerOfTen128(33), -33, RESIDUE_LT_HALF, rnd_mode, pfpsf)
                     : d128bid_wide_result(false, 10 * powerOfTen128(33) - 1, -34, RESIDUE_GT_HALF, rnd_mode, pfpsf);
    }
    if (a.neg && ((a.sci > 0) || ((a.sci == 0) && atLeast(&a, 9)))) {
        return d128bid_wide_result(false, 2 * powerOfTen128(33) - 1, -33, RESIDUE_GT_HALF, rnd_mode, pfpsf);
    }
    if ((a.sci > 2) || ((a.sci == 2) && !a.neg && atLeast(&a, 120))) { // below 10^-6250
        return d128bid_wide_result(false, powerOfTen128(33), -9000, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    if (fastErf(true, a.neg, a.c, a.q, a.sci, rnd_mode, pfpsf, &res)) return res;
    return d128bid_base2FloatErf(true, a.neg, a.c, a.q, rnd_mode, pfpsf);
}
