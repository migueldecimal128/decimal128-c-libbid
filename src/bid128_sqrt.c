// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Square root, in every rounding mode.

#include <math.h>
#include <stdint.h>

#include "bid_kernel.h"

#include "MulPow10.h"
#include "ReciprocalDivMG.h"
#include "U128Strip.h"
#include "U256.h"

typedef unsigned __int128 u128;
typedef __int128 s128;

// A zero, a negative value, an infinity, a NaN or a value that is not canonical.
static PRIM_NOINLINE BID_UINT128 sqrtSpecial(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x)) {
        return bid_quiet(x, pfpsf);
    }
    x = bid_canonical(x);
    uint64_t sign = x.w[BID_HIGH_128W] & (uint64_t)BID_SIGN;
    if (bid_isFinite(x) && (bid_coeff(x) == 0)) {
        return bid_pack(sign, (bid_qExp(x) >> 1) + 6176, 0);
    }
    return (sign != 0) ? bid_invalid(pfpsf) : x;
}

// floor(sqrt(a)) for a >= 2^126, and the remainder.
PRIM_ALWAYS_INLINE uint64_t sqrt128(u128 *rem, u128 a) {
    // Right to about 53 bits, then one step of Newton's method makes it right to within
    // a unit or two.
    double d = sqrt((double)(uint64_t)(a >> 64)) * 4294967296.0;
    uint64_t s = (d >= 18446744073709551615.0) ? UINT64_MAX : (uint64_t)d;
    s128 r = (s128)(a - (u128)s * s);
    int64_t step = (int64_t)((double)r / (2.0 * d));
    s = (step > 0 && s > UINT64_MAX - (uint64_t)step) ? UINT64_MAX : s + (uint64_t)step;
    r = (s128)(a - (u128)s * s);
    while (r < 0) {
        s--;
        r += (s128)(((u128)s << 1) + 1);
    }
    while ((u128)r > (u128)s << 1) {
        r -= (s128)(((u128)s << 1) + 1);
        s++;
    }
    *rem = (u128)r;
    return s;
}

BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t c0 = x.w[BID_LOW_128W], c1 = x.w[BID_HIGH_128W] & BID_HI49;
    if (!bid_admit(x) || ((x.w[BID_HIGH_128W] >> 63) != 0) || ((c0 | c1) == 0)) {
        return sqrtSpecial(x, pfpsf);
    }
    // R = c * 10^k, of 67 or 68 digits, with an even exponent left over. Its root has 34
    // digits.
    int q = bid_qExp(x);
    int k = 68 - digitLen_u128(c0, c1);
    k -= (q - k) & 1;
    int e = (q - k) >> 1;
    U256 R = mulPow10_256_128((int64_t)c0, (int64_t)c1, k);

    // Shifted by an even count so that the top word's highest bit, or the next, is set.
    unsigned t = (unsigned)clz_int_64(R.dw3) & ~1u; // 30 to 36
    uint64_t r3 = (uint64_t)R.dw3, r2 = (uint64_t)R.dw2, r1 = (uint64_t)R.dw1, r0 = (uint64_t)R.dw0;
    uint64_t n3 = (r3 << t) | (r2 >> (64 - t));
    uint64_t n2 = (r2 << t) | (r1 >> (64 - t));
    uint64_t n1 = (r1 << t) | (r0 >> (64 - t));

    // The root's high word, then its low word by one division (Zimmermann's Karatsuba
    // square root, without its last correction).
    u128 rem;
    uint64_t high = sqrt128(&rem, ((u128)n3 << 64) | n2);
    uint64_t num1 = (uint64_t)(rem >> 1), num0 = ((uint64_t)rem << 63) | (n1 >> 1);
    uint64_t low = UINT64_MAX;
    if (num1 < high) {
        uint64_t v = (uint64_t)vReciprocal_64_64_mgNewton(high);
        low = (uint64_t)divRem_q64r64_128x64x64_v_mg((int64_t)num1, (int64_t)num0, (int64_t)high, (int64_t)v).quotDw0;
    }
    u128 s = (((u128)high << 64) | low) >> (t / 2);

    // Exact now: s = floor(sqrt(R)). The remainder is below 2^115.
    u128 R128 = ((u128)r1 << 64) | r0;
    s128 diff = (s128)(R128 - s * s);
    while (diff < 0) {
        s--;
        diff += (s128)((s << 1) + 1);
    }
    while ((u128)diff > (s << 1)) {
        diff -= (s128)((s << 1) + 1);
        s++;
    }

    if (diff == 0) {
        // Exact: toward the preferred exponent, floor(q / 2).
        Stripped128StripCount st = strip_s128sc_128((int64_t)s, (int64_t)(s >> 64), (q >> 1) - e);
        s = ((u128)(uint64_t)st.strippedDw1 << 64) | (uint64_t)st.strippedDw0;
        e += st.stripCount;
    } else {
        *pfpsf |= BID_INEXACT;
        // The root is never halfway: above half exactly when the remainder exceeds s.
        bool up = (rnd_mode == 2) || (((rnd_mode == 0) || (rnd_mode == 4)) && ((u128)diff > s));
        s += up;
        if (((uint64_t)s == p10lo(34)) && ((uint64_t)(s >> 64) == p10hi(34))) {
            s = ((u128)p10hi(33) << 64) | p10lo(33);
            e++;
        }
    }
    return bid_make((int64_t)s, (int64_t)(((uint64_t)(e + 6176) << 49) | (uint64_t)(s >> 64)));
}
