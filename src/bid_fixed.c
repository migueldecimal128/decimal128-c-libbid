// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "bid_fixed.h"

bool d128bid_fixed_decimal(const uint64_t *m, int n, int sh, int *guess, int window, u128 *zOut, bool *half) {
    int d = *guess;
    uint64_t p[14] = {0}, o[7]; // o: 256 fraction bits, then 192 integer bits
    u128 z;
    for (int tries = 0;; tries++) {
        if ((tries == 4) || (d > 33) || (d < -42)) return false;
        uint64_t t[4];
        pow10_4(&t[0], &t[1], &t[2], &t[3], 33 - d);
        mul_u64Array(p + 1, m, n, t, 4); // and 64 more fraction bits, so that sh + 64 >= 256
        shr_u64Array(o, 7, p, n + 5, sh - 192);
        z = pack_128_64x64(o[5], o[4]);
        if ((o[6] != 0) || (z >= 10 * powerOfTen128(33))) {
            d++;
        } else if (z < powerOfTen128(33)) {
            d--;
        } else {
            break;
        }
    }
    // The fraction is within the window of 0, a half or 1 when its bits after the first,
    // up to the window, are all equal.
    uint64_t f3 = o[3] << 1 | o[2] >> 63, f2 = o[2] << 1 | o[1] >> 63, f1 = o[1] << 1 | o[0] >> 63, f0 = o[0] << 1;
    uint64_t f[4] = {f0, f1, f2, f3}, ones = ~UINT64_C(0), all0 = 0, all1 = ones;
    for (int left = window - 1, i = 3; left > 0; left -= 64, i--) {
        uint64_t mask = (left >= 64) ? ones : ~(ones >> left);
        all0 |= f[i] & mask;
        all1 &= f[i] | ~mask;
    }
    if ((window > 1) && ((all0 == 0) || (all1 == ones))) return false;
    *guess = d;
    *zOut = z;
    *half = (o[3] >> 63) != 0;
    return true;
}

bool d128bid_fixed_round(const uint64_t *m, int n, int sh, int d, bool neg, int window, _IDEC_round rnd,
                         _IDEC_flags *pfpsf, BID_UINT128 *res) {
    u128 z;
    bool half;
    if (!d128bid_fixed_decimal(m, n, sh, &d, window, &z, &half)) return false;
    *res = fixed_result(z, half, neg, d - 33, rnd, pfpsf);
    return true;
}

// a = a * b / 2^512, for a with one integer word and b without
static void mul512(uint64_t a[9], const uint64_t b[8]) {
    uint64_t p[17];
    mul_u64Array(p, a, 9, b, 8);
    for (int i = 0; i < 9; i++) a[i] = p[i + 8];
}

static void div512(uint64_t a[9], uint64_t d) {
    u128 r = 0;
    for (int i = 8; i >= 0; i--) {
        r = (r << 64) | a[i];
        a[i] = (uint64_t)(r / d);
        r %= d;
    }
}

bool d128bid_fixed_slow(FixedFn fn, bool neg, u128 c, int q, _IDEC_round rnd, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    // x = c * 10^q, 512 fraction bits
    uint64_t y[10] = {0};
    y[8] = (uint64_t)c;
    y[9] = (uint64_t)(c >> 64);
    for (int k = -q; k > 0; k -= 19) {
        int d = (k < 19) ? k : 19;
        uint64_t r = 0;
        for (int i = 9; i >= 0; i--) y[i] = udiv128_pow10(&r, r, y[i], d);
    }
    bool log = (fn == FIXED_LOG) || (fn == FIXED_LOG2) || (fn == FIXED_LOG10);
    if (fn == FIXED_EXP2) { // e^(x ln 2)
        uint64_t x9[9];
        for (int i = 0; i < 9; i++) x9[i] = y[i];
        mul512(x9, FIXED_LN2_512);
        for (int i = 0; i < 9; i++) y[i] = x9[i];
    }
    if (fn == FIXED_EXP10) { // e^(x ln 10); x has no integer part
        uint64_t p[17];
        mul_u64Array(p, y, 8, FIXED_LN10_512, 9);
        for (int i = 0; i < 9; i++) y[i] = p[i + 8];
    }
    // |x|^13 < 2^-512. Horner, from the last term: s = 1 + s x / n, or 1/n - s x.
    uint64_t s[9] = {0};
    s[8] = 1;
    bool subtract = log ? !neg : neg;
    if (log) div512(s, 14);
    for (int n = 13; n >= 1; n--) {
        uint64_t one[9] = {0}, b = 0;
        one[8] = 1;
        mul512(s, y);
        if (log) {
            div512(one, (uint64_t)n);
        } else {
            div512(s, (uint64_t)n);
        }
        for (int i = 0; i < 9; i++) {
            b = subtract ? subBorrow64(&s[i], b, one[i], s[i]) : addCarry64(&s[i], b, one[i], s[i]);
        }
    }
    if (fn == FIXED_EXPM1) {
        uint64_t b = 0;
        s[8]--;
        if (neg) {
            for (int i = 0; i < 9; i++) b = subBorrow64(&s[i], b, 0, s[i]);
        }
        int d = q + digitLen_u128((uint64_t)c, (uint64_t)(c >> 64)) - 1;
        return d128bid_fixed_round(s, 9, 512, d, neg, 240, rnd, pfpsf, res);
    }
    if (!log) return d128bid_fixed_round(s, 9, 512, neg ? -1 : 0, false, 240, rnd, pfpsf, res);
    mul512(s, y);
    int sh = 512;
    if (fn == FIXED_LOG2) {
        mul512(s, FIXED_INVLN2_511);
        sh = 511;
    }
    if (fn == FIXED_LOG10) mul512(s, FIXED_INVLN10_512);
    int d = q + digitLen_u128((uint64_t)c, (uint64_t)(c >> 64)) - 1;
    return d128bid_fixed_round(s, 9, sh, d, neg, 240, rnd, pfpsf, res);
}
