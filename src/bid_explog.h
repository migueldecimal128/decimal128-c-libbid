// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128_C_LIBBID_EXPLOG_H
#define DECIMAL128_C_LIBBID_EXPLOG_H

// The parts of exp and log that other functions use.

#include "bid_fixed.h"

// |c * 10^q|, below 10^18 and at least 10^-35, as 256 fraction bits and an integer word
PRIM_ALWAYS_INLINE void toFixed(uint64_t o[5], u128 c, int q) {
    if (q >= 0) {
        o[0] = o[1] = o[2] = o[3] = 0;
        o[4] = (uint64_t)c * p10lo(q);
    } else {
        uint64_t p[7];
        int sh = wordsDecimal(p, c, q);
        wordsShiftRight(o, 5, p, 7, sh - 256);
    }
}

// e^x for |x| = o, at most 14200, as y 10^k: y has 188 fraction bits, its error is below 6
// of the last, and it is 1 or a last bit less, to 10. False, never in practice, when r is
// not below ln 10 as computed.
PRIM_ALWAYS_INLINE bool expCore(uint64_t o[5], bool neg, FixedThreeWords *yOut, int *kOut) {
    uint64_t *f = o;
    int64_t whole = (int64_t)o[4];
    if (neg) { // x, rounded down
        whole = -whole - ((f[0] | f[1] | f[2] | f[3]) != 0);
        wordsNegate(f, 4);
    }
    // k, then r in [0, ln 10). The estimate of k is off by at most 1.
    double t = ((double)whole + (double)f[3] * 0x1p-64) * 0.43429448190325182765;
    int64_t k = (int64_t)t;
    k -= ((double)k > t);
    uint64_t ak = (uint64_t)((k < 0) ? -k : k), kl[5], r[4], b = 0;
    wordsMultiply(kl, &ak, 1, FIXED_LN10, 4);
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
    FixedThreeWords s = {{r[1], r[2], r[3] & ((UINT64_C(1) << 56) - 1)}};
    // e = e^s - 1 = s + s^2 (1/2! + s/3! + ... + s^18/20!). The high terms need 128 bits.
    u128 s2 = wordsToUnsigned128(s.w[2], s.w[1]), h = fixedTop(FIXED_FACT[20]);
    for (int n = 19; n >= 9; n--) h = fixedTop(FIXED_FACT[n]) + multiplyHigh128(h, s2);
    FixedThreeWords p = fixedOf(h);
    uint64_t none;
    for (int n = 8; n >= 2; n--) p = fixedAdd(fixedLoad(FIXED_FACT[n]), fixedMultiply(p, s), &none);
    FixedThreeWords e = fixedAdd(s, fixedMultiply(fixedSquare(s), p), &none);
    // Last bits of error, all told: e below 2.7, m below 4.5 (2^-192); a below 1.9, and y
    // below 6 (2^-188). Times 10^33, that is below 2^-75 of a unit in the last place.
    FixedThreeWords m = fixedLoad(EXP_T3[i3]);
    m = fixedAdd(fixedAdd(m, e, &none), fixedMultiply(m, e), &none);
    FixedThreeWords a = fixedLoad(EXP_T1[i1]);
    a = fixedAdd(a, fixedMultiply(a, fixedLoad(EXP_T2[i2])), &none);
    *yOut = fixedAdd(a, fixedMultiply(a, m), &none);
    *kOut = (int)k;
    return true;
}

// The same rounded, with the sign resultNeg and an error below 2^-window of a unit, times 10^n or, when less1, minus 1, rounded; with less1 the result is above 10^33.
// False when undecided, or near the ends of the range.
PRIM_ALWAYS_INLINE bool expFixed(uint64_t o[5], bool neg, int n, bool less1, bool resultNeg, int window, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    FixedThreeWords y;
    int k;
    if (!expCore(o, neg, &y, &k)) return false;
    uint64_t ten[2] = {p10lo(33), p10hi(33)}, w[5];
    wordsMultiply(w, y.w, 3, ten, 2);
    u128 z = wordsToUnsigned128((w[3] >> 60) | (w[4] << 4), (w[2] >> 60) | (w[3] << 4));
    u128 fr = wordsToUnsigned128((w[2] << 4) | (w[1] >> 60), (w[1] << 4) | (w[0] >> 60));
    if (less1) {
        u128 one = 0; // in the last of 128 fraction bits
        if (k == 33) {
            z--;
        } else if (k - 33 <= 38) {
            one = ~(u128)0; // over 10^(k - 33), 19 digits at a time
            for (int m = k - 33; m > 0; m -= 19) {
                uint64_t r, hi = udiv128_pow10(0, (uint64_t)(one >> 64), (m < 19) ? m : 19, &r);
                one = ((u128)hi << 64) | udiv128_pow10(r, (uint64_t)one, (m < 19) ? m : 19, &r);
            }
        }
        z -= fr < one;
        fr -= one;
    }
    u128 gap = (u128)1 << (128 - window), half = (u128)1 << 127;
    if ((fr + gap < 2 * gap) || (fr - half + gap < 2 * gap)) return false;
    // The last exponent in range is left out, for rounding up to the next.
    int e10 = k + n - 33;
    if ((z < fixedTen(33)) || (z >= 10 * fixedTen(33)) || (e10 < -6176) || (e10 > 6110)) return false;
    *res = fixed_result(z, fr >= half, resultNeg, e10, rnd_mode, pfpsf);
    return true;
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
    wordsMultiply(p, &a, 1, f, 4);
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
    wordsMultiply(w, &a, 1, v, 3);
    w[3] += a;
    for (int i = 0; i < 3; i++) v[i] = (w[i] >> bits) | (w[i + 1] << (64 - bits));
}

// s += ln(1 + v), to within 3 last bits. It overwrites v.
PRIM_ALWAYS_INLINE void lnCore(uint64_t v[3], uint64_t s[4]) {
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
    FixedThreeWords z = fixedLoad(v);
    u128 z2 = wordsToUnsigned128(z.w[2], z.w[1]), h = fixedTop(FIXED_INV[25]);
    for (int n = 24; n >= 9; n--) h = fixedTop(FIXED_INV[n]) - multiplyHigh128(h, z2);
    FixedThreeWords p = fixedOf(h);
    for (int n = 8; n >= 2; n--) p = fixedSubtract(fixedLoad(FIXED_INV[n]), fixedMultiply(p, z));
    FixedThreeWords l = fixedSubtract(z, fixedMultiply(fixedSquare(z), p));
    addFraction(s, l.w);
}

// |ln(1 + d * 10^q)| or, when neg, |ln(1 - d * 10^q)|, as m / 2^(the return value), for
// d * 10^q below 2^-16. The error is below 2^-187 of it.
PRIM_ALWAYS_INLINE int lnNear1(u128 d, int q, bool neg, uint64_t m[4]) {
    uint64_t p[7];
    int sh = wordsDecimal(p, d, q), top = 6;
    while (p[top] == 0) top--;
    int cut = 64 * top + bitLen_u64(p[top]) - 192;
    FixedThreeWords z, f; // |x - 1| = z / 2^(192 + g), and the same as a fraction
    wordsShiftRight(z.w, 3, p, 7, cut);
    int g = sh - cut - 192;
    wordsShiftRight(f.w, 3, z.w, 3, g);
    FixedThreeWords h = fixedLoad(FIXED_INV[13]);
    uint64_t carry = 0;
    for (int n = 12; n >= 2; n--) {
        FixedThreeWords t = fixedMultiply(h, f);
        h = neg ? fixedAdd(fixedLoad(FIXED_INV[n]), t, &carry) : fixedSubtract(fixedLoad(FIXED_INV[n]), t);
    }
    FixedThreeWords t = fixedMultiply(z, fixedMultiply(f, h));
    carry = 0;
    FixedThreeWords y = neg ? fixedAdd(z, t, &carry) : fixedSubtract(z, t);
    for (int i = 0; i < 3; i++) m[i] = y.w[i];
    m[3] = carry;
    return 192 + g;
}

#endif
