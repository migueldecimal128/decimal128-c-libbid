// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "bid_arith.h"

#include "DivPow10.h"
#include "MulPow10.h"
#include "Round.h"
#include "U128Strip.h"
#include "U256Div.h"
#include "U256Mul.h"

#define SIGN_BIT 0x8000000000000000u

PRIM_ALWAYS_INLINE U256 wide(bid_u128 c) {
    U256 r = {.dw0 = (int64_t)c, .dw1 = (int64_t)(c >> 64), .dw2 = 0, .dw3 = 0};
    return r;
}

PRIM_ALWAYS_INLINE bid_u128 low128(U256 c) { return ((bid_u128)(uint64_t)c.dw1 << 64) | (uint64_t)c.dw0; }

PRIM_ALWAYS_INLINE int digits256(U256 c) {
    return digitLen_u256((uint64_t)c.dw0, (uint64_t)c.dw1, (uint64_t)c.dw2, (uint64_t)c.dw3);
}

static PRIM_NOINLINE BID_UINT128 overflow(bool neg, Round round, _IDEC_flags *pfpsf) {
    *pfpsf |= 0x28;
    BID_UINT128 inf = BID128_INIT_LOW_HIGH(0, ((uint64_t)neg << 63) | BID_INF_HI);
    return roundingOverflowsToInfinity(round, neg) ? inf : bid_pack((uint64_t)neg << 63, 12287, bid_ten(34) - 1);
}

BID_UINT128 d128bid_finish(bool neg, int e, U256 c, Residue residue, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Round round = shim_round(rnd_mode);
    uint64_t sign = (uint64_t)neg << 63;
    bid_u128 q = low128(c);
    if ((c.dw0 | c.dw1 | c.dw2 | c.dw3) == 0) {
        int biased = e + 6176;
        return bid_pack(sign, (biased < 0) ? 0 : (biased > 12287) ? 12287 : biased, 0);
    }
    int digits = digits256(c);
    int drop = (digits > 34) ? digits - 34 : 0;
    bool tiny = -6176 - e > drop;
    if (tiny) {
        drop = -6176 - e;
    }
    if (drop > 0) {
        Residue r = RESIDUE_LT_HALF;
        q = 0;
        if (drop < digits) {
            Quot128Residue qr;
            if ((c.dw2 | c.dw3) == 0) {
                U128 c128 = {.dw0 = c.dw0, .dw1 = c.dw1};
                qr = div_128_pow10_q128res(c128, drop);
            } else {
                qr = div_256_pow10_q128res(c, drop);
            }
            q = ((bid_u128)(uint64_t)qr.quotDw1 << 64) | (uint64_t)qr.quotDw0;
            r = qr.residue;
        } else if (drop == digits) {
            r = residueFromDecadeWithDigitLen_256(c, digits);
        }
        residue = residueMerge(r, residue);
        e += drop;
    }
    if (residue != RESIDUE_EXACT) {
        *pfpsf |= tiny ? 0x30 : 0x20;
        q += needsRoundUp(round, neg, ((uint64_t)q & 1) != 0, residue);
        if (q == bid_ten(34)) {
            q = bid_ten(33);
            e++;
        }
    }
    if (e > 6111) {
        int excess = e - 6111;
        if ((excess > 33) || (bid_digits(q) + excess > 34)) {
            return overflow(neg, round, pfpsf);
        }
        q *= bid_ten(excess);
        e = 6111;
    }
    return bid_pack(sign, e + 6176, q);
}

// c * 10^e with the exponent lowered toward low, as far as 34 digits allow.
PRIM_ALWAYS_INLINE BID_UINT128 lowered(bool neg, int e, U256 c, int low, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int room = 34 - digits256(c);
    room = (room < e - low) ? room : e - low;
    if (room > 0) {
        c = wide(low128(c) * bid_ten(room));
        e -= room;
    }
    return d128bid_finish(neg, e, c, RESIDUE_EXACT, rnd_mode, pfpsf);
}

// The sum, where 10^gap * hi needs more than 76 digits: six words, or only a residue.
static PRIM_NOINLINE BID_UINT128 sumWide(bool hiNeg, int he, U256 hi, bool subtract, U256 lo, int gap, int hiDigits,
                                         _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t h[4] = {(uint64_t)hi.dw0, (uint64_t)hi.dw1, (uint64_t)hi.dw2, (uint64_t)hi.dw3};
    if (hiDigits + gap > 115) {
        // lo is far below hi's last digit, once hi has 40 digits.
        int k = (hiDigits < 40) ? 40 - hiDigits : 0;
        if (k > 0) {
            hi = mulPow10_256_256(hi.dw0, hi.dw1, hi.dw2, hi.dw3, k);
        }
        Residue residue = RESIDUE_LT_HALF;
        if (subtract) {
            // hi minus a little: hi - 1, and more than half.
            uint64_t w0 = (uint64_t)hi.dw0, w1 = (uint64_t)hi.dw1, w2 = (uint64_t)hi.dw2, w3 = (uint64_t)hi.dw3;
            uint64_t b = subBorrow64(0, w0, 1, &w0);
            b = subBorrow64(b, w1, 0, &w1);
            b = subBorrow64(b, w2, 0, &w2);
            subBorrow64(b, w3, 0, &w3);
            U256 t = {.dw0 = (int64_t)w0, .dw1 = (int64_t)w1, .dw2 = (int64_t)w2, .dw3 = (int64_t)w3};
            hi = t;
            residue = RESIDUE_GT_HALF;
        }
        return d128bid_finish(hiNeg, he - k, hi, residue, rnd_mode, pfpsf);
    }
    // Exact, below 10^116.
    uint64_t w[8] = {h[0], h[1], h[2], h[3], 0, 0, 0, 0};
    for (int left = gap; left > 0; left -= 19) {
        uint64_t t = p10lo((left < 19) ? left : 19);
        bid_u128 carry = 0;
        for (int i = 0; i < 7; i++) {
            carry += (bid_u128)w[i] * t;
            w[i] = (uint64_t)carry;
            carry >>= 64;
        }
    }
    uint64_t l[7] = {(uint64_t)lo.dw0, (uint64_t)lo.dw1, (uint64_t)lo.dw2, (uint64_t)lo.dw3, 0, 0, 0};
    uint64_t c = 0;
    for (int i = 0; i < 7; i++) {
        c = (subtract) ? subBorrow64(c, w[i], l[i], &w[i]) : addCarry64(c, w[i], l[i], &w[i]);
    }
    // Digits off the end, until four words hold it.
    int e = he - gap;
    uint64_t sticky = 0;
    while ((w[4] | w[5] | w[6]) != 0) {
        uint64_t rem = 0;
        for (int i = 6; i >= 0; i--) {
            w[i] = udiv128_pow10(rem, w[i], 19, &rem);
        }
        sticky |= (uint64_t)rem;
        e += 19;
    }
    U256 r = {.dw0 = (int64_t)w[0], .dw1 = (int64_t)w[1], .dw2 = (int64_t)w[2], .dw3 = (int64_t)w[3]};
    return d128bid_finish(hiNeg, e, r, (sticky != 0) ? RESIDUE_LT_HALF : RESIDUE_EXACT, rnd_mode, pfpsf);
}

// a * 10^ae + b * 10^be, neither zero.
PRIM_ALWAYS_INLINE BID_UINT128 sum(bool aNeg, int ae, U256 a, bool bNeg, int be, U256 b, _IDEC_round rnd_mode,
                                   _IDEC_flags *pfpsf) {
    bool subtract = aNeg != bNeg;
    if (ae < be) {
        U256 t = a;
        a = b;
        b = t;
        int i = ae;
        ae = be;
        be = i;
        bNeg = aNeg;
        aNeg = bNeg != subtract;
    }
    int gap = ae - be;
    if (gap > 0) {
        int digits = digits256(a);
        if (digits + gap > 76) {
            return sumWide(aNeg, ae, a, subtract, b, gap, digits, rnd_mode, pfpsf);
        }
        a = mulPow10_256_256(a.dw0, a.dw1, a.dw2, a.dw3, gap);
    }
    uint64_t s0, s1, s2, s3, c;
    if (!subtract) {
        c = addCarry64(0, (uint64_t)a.dw0, (uint64_t)b.dw0, &s0);
        c = addCarry64(c, (uint64_t)a.dw1, (uint64_t)b.dw1, &s1);
        c = addCarry64(c, (uint64_t)a.dw2, (uint64_t)b.dw2, &s2);
        s3 = (uint64_t)a.dw3 + (uint64_t)b.dw3 + c;
    } else {
        c = subBorrow64(0, (uint64_t)a.dw0, (uint64_t)b.dw0, &s0);
        c = subBorrow64(c, (uint64_t)a.dw1, (uint64_t)b.dw1, &s1);
        c = subBorrow64(c, (uint64_t)a.dw2, (uint64_t)b.dw2, &s2);
        c = subBorrow64(c, (uint64_t)a.dw3, (uint64_t)b.dw3, &s3);
        if (c != 0) {
            c = subBorrow64(0, 0, s0, &s0);
            c = subBorrow64(c, 0, s1, &s1);
            c = subBorrow64(c, 0, s2, &s2);
            subBorrow64(c, 0, s3, &s3);
            aNeg = !aNeg;
        }
        if ((s0 | s1 | s2 | s3) == 0) {
            aNeg = rnd_mode == 1; // an exact zero is negative only when rounding down
        }
    }
    U256 r = {.dw0 = (int64_t)s0, .dw1 = (int64_t)s1, .dw2 = (int64_t)s2, .dw3 = (int64_t)s3};
    return d128bid_finish(aNeg, be, r, RESIDUE_EXACT, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_addGeneral(BID_UINT128 x, BID_UINT128 y, bool isSub, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        return bid_quiet2(x, y, pfpsf);
    }
    x = bid_canonical(x);
    y = bid_canonical(y);
    y.w[BID_HIGH_128W] ^= (isSub) ? SIGN_BIT : 0;
    bool xNeg = (x.w[BID_HIGH_128W] >> 63) != 0, yNeg = (y.w[BID_HIGH_128W] >> 63) != 0;
    if (bid_isInf(x)) {
        return (bid_isInf(y) && (xNeg != yNeg)) ? bid_invalid(pfpsf) : x;
    }
    if (bid_isInf(y)) {
        return y;
    }
    bid_u128 a = bid_coeff(x), b = bid_coeff(y);
    int ae = bid_qExp(x), be = bid_qExp(y);
    if ((a == 0) || (b == 0)) {
        int e = (ae < be) ? ae : be;
        if ((a | b) == 0) {
            bool neg = (xNeg == yNeg) ? xNeg : rnd_mode == 1;
            return bid_pack((uint64_t)neg << 63, e + 6176, 0);
        }
        return (a == 0) ? lowered(yNeg, be, wide(b), e, rnd_mode, pfpsf) : lowered(xNeg, ae, wide(a), e, rnd_mode, pfpsf);
    }
    return sum(xNeg, ae, wide(a), yNeg, be, wide(b), rnd_mode, pfpsf);
}

BID_UINT128 d128bid_mulGeneral(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        return bid_quiet2(x, y, pfpsf);
    }
    bool neg = ((x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W]) >> 63) != 0;
    if (bid_isInf(x) || bid_isInf(y)) {
        BID_UINT128 inf = BID128_INIT_LOW_HIGH(0, ((uint64_t)neg << 63) | BID_INF_HI);
        return (bid_isZero(x) || bid_isZero(y)) ? bid_invalid(pfpsf) : inf;
    }
    x = bid_canonical(x);
    y = bid_canonical(y);
    U256 p = mul_256_128x128((int64_t)x.w[BID_LOW_128W], (int64_t)(x.w[BID_HIGH_128W] & BID_HI49), (int64_t)y.w[BID_LOW_128W], (int64_t)(y.w[BID_HIGH_128W] & BID_HI49));
    return d128bid_finish(neg, bid_qExp(x) + bid_qExp(y), p, RESIDUE_EXACT, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_divGeneral(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        return bid_quiet2(x, y, pfpsf);
    }
    bool neg = ((x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W]) >> 63) != 0;
    BID_UINT128 inf = BID128_INIT_LOW_HIGH(0, ((uint64_t)neg << 63) | BID_INF_HI);
    if (bid_isInf(x)) {
        return bid_isInf(y) ? bid_invalid(pfpsf) : inf;
    }
    if (bid_isInf(y)) {
        return bid_pack((uint64_t)neg << 63, 0, 0);
    }
    x = bid_canonical(x);
    y = bid_canonical(y);
    bid_u128 a = bid_coeff(x), b = bid_coeff(y);
    int e = bid_qExp(x) - bid_qExp(y); // the preferred exponent
    if (b == 0) {
        if (a == 0) {
            return bid_invalid(pfpsf);
        }
        *pfpsf |= 0x04;
        return inf;
    }
    if (a == 0) {
        return bid_finish128(neg, e, 0, RESIDUE_EXACT, rnd_mode, pfpsf);
    }
    // 35 or 36 digits of quotient.
    int k = 35 - bid_digits(a) + bid_digits(b);
    U256 n = mulPow10_256_128((int64_t)a, (int64_t)(a >> 64), k);
    U128 d = {.dw0 = (int64_t)b, .dw1 = (int64_t)(b >> 64)};
    Quot128Rem128 qr = u256DivRem_128(n, d);
    bid_u128 q = ((bid_u128)(uint64_t)qr.quotDw1 << 64) | (uint64_t)qr.quotDw0;
    if ((qr.remDw0 | qr.remDw1) != 0) {
        return bid_finish128(neg, e - k, q, RESIDUE_LT_HALF, rnd_mode, pfpsf);
    }
    Stripped128StripCount st = strip_s128sc_128(qr.quotDw0, qr.quotDw1, k);
    q = ((bid_u128)(uint64_t)st.strippedDw1 << 64) | (uint64_t)st.strippedDw0;
    return bid_finish128(neg, e - k + st.stripCount, q, RESIDUE_EXACT, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_fmaGeneral(BID_UINT128 x, BID_UINT128 y, BID_UINT128 a, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y) || bid_isNaN(a)) {
        // The first that is a NaN, of y, a and x.
        if (bid_isSNaN(x) || bid_isSNaN(y) || bid_isSNaN(a)) {
            *pfpsf |= BID_INVALID;
        }
        return bid_quiet(bid_isNaN(y) ? y : bid_isNaN(a) ? a : x, pfpsf);
    }
    bool pNeg = ((x.w[BID_HIGH_128W] ^ y.w[BID_HIGH_128W]) >> 63) != 0, aNeg = (a.w[BID_HIGH_128W] >> 63) != 0;
    if (bid_isInf(x) || bid_isInf(y)) {
        if (bid_isZero(x) || bid_isZero(y) || (bid_isInf(a) && (aNeg != pNeg))) {
            return bid_invalid(pfpsf);
        }
        BID_UINT128 inf = BID128_INIT_LOW_HIGH(0, ((uint64_t)pNeg << 63) | BID_INF_HI);
        return inf;
    }
    a = bid_canonical(a);
    if (bid_isInf(a)) {
        return a;
    }
    x = bid_canonical(x);
    y = bid_canonical(y);
    int pe = bid_qExp(x) + bid_qExp(y), ae = bid_qExp(a);
    int low = (pe < ae) ? pe : ae;
    bid_u128 c = bid_coeff(a);
    U256 p = mul_256_128x128((int64_t)x.w[BID_LOW_128W], (int64_t)(x.w[BID_HIGH_128W] & BID_HI49), (int64_t)y.w[BID_LOW_128W], (int64_t)(y.w[BID_HIGH_128W] & BID_HI49));
    if ((p.dw0 | p.dw1 | p.dw2 | p.dw3) == 0) {
        if (c == 0) {
            bool neg = (pNeg == aNeg) ? pNeg : rnd_mode == 1;
            return bid_finish128(neg, low, 0, RESIDUE_EXACT, rnd_mode, pfpsf);
        }
        // a, with its exponent lowered, but not below the smallest there is.
        return lowered(aNeg, ae, wide(c), (low < -6176) ? -6176 : low, rnd_mode, pfpsf);
    }
    if (c == 0) {
        return lowered(pNeg, pe, p, low, rnd_mode, pfpsf);
    }
    return sum(pNeg, pe, p, aNeg, ae, wide(c), rnd_mode, pfpsf);
}
