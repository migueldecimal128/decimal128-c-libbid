// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Cube root, correctly rounded: the root of a whole number in fixed point, and where that
// does not decide, whole-number cubes that do.
#include "bid_fixed.h"

#include <math.h>

#include "U128Strip.h"

#define THIRD128 wordsToUnsigned128(UINT64_C(0x5555555555555555), UINT64_C(0x5555555555555555))

// n^3 against m: -1, 0 or 1. n is below 2^115.
static int compareCube(u128 n, const uint64_t m[6]) {
    uint64_t w[2] = {(uint64_t)n, (uint64_t)(n >> 64)}, sq[4], cu[6];
    wordsMultiply(sq, w, 2, w, 2);
    wordsMultiply(cu, sq, 4, w, 2);
    for (int i = 5; i >= 0; i--) {
        if (cu[i] != m[i]) return (cu[i] < m[i]) ? -1 : 1;
    }
    return 0;
}

static u128 addCapped(u128 a, u128 b) { return (a > ~b) ? ~(u128)0 : a + b; }

// Near an integer or a half: sets *z to the root rounded down, and returns whether the rest is
// 0 (RESIDUE_EXACT), or else below or above a half.
static PRIM_NOINLINE Residue decide(u128 *z, bool nearHalf, bool high, const uint64_t R[6]) {
    if (nearHalf) {
        uint64_t R8[6];
        for (int i = 5; i > 0; i--) R8[i] = (R[i] << 3) | (R[i - 1] >> 61);
        R8[0] = R[0] << 3;
        return (compareCube(2 * *z + 1, R8) < 0) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF; // never equal: odd and even
    }
    u128 n = *z + high;
    int c = compareCube(n, R);
    *z = n - (c > 0);
    return (c == 0) ? RESIDUE_EXACT : (c > 0) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF;
}

BID_UINT128 d128bid_cbrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_cbrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    u128 c = bid_coeff(x);
    uint64_t sign = x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN;
    if (!bid_admit(x) || (c == 0)) {
        if (bid_isNaN(x)) return bid_quiet(x, pfpsf);
        // The preferred exponent is floor(q / 3), as for rootn in IEEE 754-2019.
        return bid_isInf(x) ? bid_canonical(x) : bid_pack(sign, (bid_biased(x.w[BID_HIGH_128W]) + 2 * 6176) / 3, 0);
    }
    // R = c * 10^(k + m) has 100 to 102 digits, and what is left of the exponent is a
    // multiple of 3: |x| = R * 10^(3 e). The root of R has 34 digits.
    int q = bid_qExp(x), k = 34 - bid_digits(c);
    c *= bid_ten(k);
    int m = 66 + (q - k + 3 * 6176) % 3;
    int e = (q - k - m) / 3;
    uint64_t C[2] = {(uint64_t)c, (uint64_t)(c >> 64)}, P[4], R[6], A[6];
    pow10_4(m, &P[0], &P[1], &P[2], &P[3]);
    wordsMultiply(R, P, 4, C, 2);

    // a = R * 2^sh / 2^384, in [1/8, 1), with sh a multiple of 3. R has 329 to 339 bits.
    int sh = (64 - bitLen_u64(R[5])) / 3 * 3;
    A[5] = (R[5] << sh) | (R[4] >> (64 - sh));
    A[4] = (R[4] << sh) | (R[3] >> (64 - sh));
    A[3] = (R[3] << sh) | (R[2] >> (64 - sh));
    u128 a = wordsToUnsigned128(A[5], A[4]);

    // z = 1 / (2 cbrt a), in (1/2, 1]: from about 50 bits by a Newton step, to about 97.
    double d = 0.5 / cbrt((double)A[5] * 0x1p-64);
    u128 z = wordsToUnsigned128((d >= 0.99999999999999) ? ~UINT64_C(0) : (uint64_t)(d * 0x1p64), 0);
    u128 t = multiplyHigh128(multiplyHigh128(multiplyHigh128(z, z), z), a), eighth = (u128)1 << 125;
    bool low = t < eighth;
    u128 step = multiplyHigh128(multiplyHigh128(z, low ? eighth - t : t - eighth) << 3, THIRD128);
    z = low ? addCapped(z, step) : z - step;

    // g = cbrt a = 4 a z^2, to about 96 bits, then a Newton step with the same z.
    u128 zz = multiplyHigh128(z, z), g4 = multiplyHigh128(a, zz);
    u128 g0 = ((g4 >> 126) != 0) ? ~(u128)0 : g4 << 2;
    FixedThreeWords g = fixedOf(g0), cube = fixedMultiply(fixedMultiply(g, g), g), top = {{A[3], A[4], A[5]}};
    bool under = (cube.w[2] != top.w[2]) ? cube.w[2] < top.w[2]
               : (cube.w[1] != top.w[1]) ? cube.w[1] < top.w[1] : cube.w[0] < top.w[0];
    FixedThreeWords diff = under ? fixedSubtract(top, cube) : fixedSubtract(cube, top); // below 2^-90
    u128 fix = multiplyHigh128(multiplyHigh128(wordsToUnsigned128(diff.w[1], diff.w[0]), zz) << 2, THIRD128);
    FixedThreeWords fix3 = {{(uint64_t)fix, (uint64_t)(fix >> 64), 0}};
    uint64_t none;
    g = under ? fixedAdd(g, fix3, &none) : fixedSubtract(g, fix3);

    // The root of R is g * 2^bits: its whole part, and 64 bits of fraction. The error is
    // below 2^-70, even if the 50 bits were 46.
    int bits = (384 - sh) / 3, drop = 128 - bits; // 109 to 113 bits
    u128 s = wordsToUnsigned128(g.w[2], g.w[1]) >> drop;
    uint64_t f = (uint64_t)(wordsToUnsigned128(g.w[1], g.w[0]) >> drop);
    const uint64_t window = UINT64_C(1) << 20;
    bool half = (f >> 63) != 0;
    bool nearHalf = f - (UINT64_C(1) << 63) + window < 2 * window;
    if (nearHalf || (f + window < 2 * window)) {
        Residue r = decide(&s, nearHalf, half, R);
        if (r == RESIDUE_EXACT) {
            // Toward the preferred exponent, floor(q / 3).
            int preferred = (q + 3 * 6176) / 3 - 6176;
            Stripped128StripCount st = strip_s128sc_128((int64_t)s, (int64_t)(s >> 64), preferred - e);
            return bid_pack(sign, e + st.stripCount + 6176, wordsToUnsigned128((uint64_t)st.strippedDw1, (uint64_t)st.strippedDw0));
        }
        half = r == RESIDUE_GT_HALF;
    }
    return fixed_result(s, half, sign != 0, e, rnd_mode, pfpsf);
}
