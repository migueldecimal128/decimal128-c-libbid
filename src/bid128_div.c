// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Divide, on the stored BID words (see bid128_addsub.c). The kernels are the engine's
// (D128ArithDiv.c), here for every rounding mode; ties-to-even has its own copy.

#include <stddef.h>
#include <stdint.h>

#include "bid_arith.h"

#include "FinalizeTte.h"
#include "Native128.h"
#include "PrimitiveTables.h"
#include "ReciprocalDivMG.h"
#include "Tier0.h"
#include "U128Strip.h"
#include "Verify.h"

static int imax3(int a, int b, int c) {
    int m = (a > b) ? a : b;
    return (m > c) ? m : c;
}

// digitLen_word is the number of decimal digits of c (0 for 0): the estimate from
// the bit length is the count or one short, and it is short exactly when
// c - 10^t does not borrow.
static inline int digitLen_word(uint64_t c) {
    int t = (bitLen_u64(c) * 1233) >> 12;
    uint64_t z;
    uint64_t b = subBorrow64(0, c, (uint64_t)pow10_128_dw0(t), &z);
    return t + 1 - (int)b;
}

// factorsOf5_64 returns how many times 5 divides n (n != 0) and writes n without those
// factors to *rest. n is a multiple of 5 exactly when n times the inverse of 5
// modulo 2^64 is at most floor((2^64 - 1) / 5), and that product is then n / 5.
static inline int factorsOf5_64(uint64_t n, uint64_t *rest) {
    int c = 0;
    for (;;) {
        uint64_t m = n * UINT64_C(0xCCCCCCCCCCCCCCCD);
        if (m > UINT64_C(0x3333333333333333)) {
            *rest = n;
            return c;
        }
        n = m;
        c = c + 1;
    }
}

// factorsOf5UpTo_128 returns how many times 5 divides (hi:lo), which is not zero, up to
// limit: the 128-bit form of factorsOf5_64's test.
static inline int factorsOf5UpTo_128(uint64_t lo, uint64_t hi, int limit) {
    int c = 0;
    while (c < limit) {
        // m = (hi:lo) * (2^128 inverse of 5), modulo 2^128.
        uint64_t mh;
        uint64_t ml = umulFull_64_64x64(lo, UINT64_C(0xCCCCCCCCCCCCCCCD), &mh);
        mh += lo * UINT64_C(0xCCCCCCCCCCCCCCCC) + hi * UINT64_C(0xCCCCCCCCCCCCCCCD);
        if ((mh > UINT64_C(0x3333333333333333))
            || ((mh == UINT64_C(0x3333333333333333)) && (ml > UINT64_C(0x3333333333333333)))) {
            return c;
        }
        lo = ml;
        hi = mh;
        c = c + 1;
    }
    return c;
}

// divExactPow10_128 returns (hi:lo) / 10^s for a quotient known to be exact, s in
// [0, 34]: the factor 2^s is a shift, and the factor 5^s a multiply by its inverse
// modulo 2^128 (inv5pow_128, in PrimitiveTables).
static inline void divExactPow10_128(uint64_t lo, uint64_t hi, int s, uint64_t *qlo, uint64_t *qhi) {
    unsigned sh = (unsigned)s;
    // Go's shift by 64 gives 0; C's is undefined, so a zero shift keeps the word.
    lo = (lo >> sh) | ((sh != 0) ? hi << (64 - sh) : 0);
    hi >>= sh;
    uint64_t i0 = inv5pow_128((s << 1) & 127);
    uint64_t i1 = inv5pow_128(((s << 1) | 1) & 127);
    uint64_t qh;
    uint64_t ql = umulFull_64_64x64(lo, i0, &qh);
    qh += lo * i1 + hi * i0;
    *qlo = ql;
    *qhi = qh;
}

// What is added to the dividend before dividing, so that the truncated quotient is the rounded
// one: 0 nothing, 1 half the divisor, 2 the divisor less one. The division is exact when the
// remainder is what was added. signBit is the sign of the quotient.
PRIM_ALWAYS_INLINE int divKind(_IDEC_round rnd, int64_t signBit) {
    return ((rnd == 0) || (rnd == 4)) ? 1 : ((signBit != 0) ? (rnd == 1) : (rnd == 2)) ? 2 : 0;
}

PRIM_ALWAYS_INLINE BID_UINT128 divRestBody(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    uint64_t a = x.w[BID_LOW_128W], xhi = (x.w[BID_HIGH_128W] & BID_HI49);
    uint64_t b = y.w[BID_LOW_128W], yhi = (y.w[BID_HIGH_128W] & BID_HI49);
    if ((!bid_admit(x) || !bid_admit(y)) || (yhi == 0) || ((a | xhi) == 0)) {
        return d128bid_divGeneral(x, y, rnd, pfpsf);
    }
    int64_t signBit = ((int64_t)x.w[BID_HIGH_128W] ^ (int64_t)y.w[BID_HIGH_128W]) & BID_SIGN;
    int exp = bid_qExp(x) - bid_qExp(y);
    int dx = digitLen_u128(a, xhi), dy = digitLen_u128(b, yhi);
    // lt is 1 when x's leading digits are below y's once aligned: the shorter
    // coefficient is scaled by the difference, the other by 10^0.
    int e = dy - dx;
    int ex = (e < 0) ? 0 : e;
    int ey = (-e < 0) ? 0 : -e;
    uint64_t p0 = (uint64_t)pow10_128_dw0(ex), p1 = (uint64_t)pow10_128_dw1(ex);
    uint64_t xh, yh, z;
    uint64_t xl = umulFull_64_64x64(a, p0, &xh);
    xh += a * p1 + xhi * p0;
    p0 = (uint64_t)pow10_128_dw0(ey);
    p1 = (uint64_t)pow10_128_dw1(ey);
    uint64_t yl = umulFull_64_64x64(b, p0, &yh);
    yh += b * p1 + yhi * p0;
    uint64_t lt = subBorrow64(0, xl, yl, &z);
    lt = subBorrow64(lt, xh, yh, &z);
    int k = 33 + e + (int)lt;

    // n = x * 10^k, four words. Past the last 128-bit power, x takes the excess
    // first: it has at most dy - 4 digits then, so the product still fits two words.
    uint64_t ml = a, mh = xhi;
    int kt = k;
    if (k > 38) {
        p0 = (uint64_t)pow10_128_dw0(k - 38);
        p1 = (uint64_t)pow10_128_dw1(k - 38);
        ml = umulFull_64_64x64(a, p0, &mh);
        mh += a * p1 + xhi * p0;
        kt = 38;
    }
    uint64_t t0 = (uint64_t)pow10_128_dw0(kt), t1 = (uint64_t)pow10_128_dw1(kt);
    uint64_t h00, h01, h10, h11;
    uint64_t n0 = umulFull_64_64x64(ml, t0, &h00);
    uint64_t l01 = umulFull_64_64x64(ml, t1, &h01);
    uint64_t l10 = umulFull_64_64x64(mh, t0, &h10);
    uint64_t l11 = umulFull_64_64x64(mh, t1, &h11);
    uint64_t n1, n2, n3;
    uint64_t c1 = addCarry64(0, h00, l01, &n1);
    uint64_t c2 = addCarry64(0, n1, l10, &n1);
    c1 = addCarry64(c1, h01, h10, &n2);
    c2 = addCarry64(c2, n2, l11, &n2);
    n3 = h11 + c1 + c2;

    // Biased by half the divisor, or as divKind says.
    uint64_t hl = (b >> 1) | (yhi << 63), hh = yhi >> 1;
    if (rnd != 0) {
        int kind = divKind(rnd, signBit);
        uint64_t down = b - 1, downHi = yhi - (b == 0);
        hl = (kind == 1) ? hl : (kind == 2) ? down : 0;
        hh = (kind == 1) ? hh : (kind == 2) ? downHi : 0;
    }
    uint64_t c = addCarry64(0, n0, hl, &n0);
    c = addCarry64(c, n1, hh, &n1);
    c = addCarry64(c, n2, 0, &n2);
    n3 += c;

    // Normalized: the divisor's top bit set (s >= 15, since yhi < 2^49), the
    // dividend shifted with it. The quotient is below 2^113, so the first step's
    // quotient word is below 2^49 and its precondition (u2:u1) < (v1:v0) holds.
    unsigned s = (unsigned)clz_int_64((int64_t)yhi);
    unsigned rs = 64 - s;
    uint64_t v1 = (yhi << s) | (b >> rs), v0 = b << s;
    uint64_t vv = vReciprocal_64_128_mgNewton(v1, v0);
    Quot64Rem128 st = divRem_q64r128_192x128x64_v_mg((int64_t)((n3 << s) | (n2 >> rs)),
                                                     (int64_t)((n2 << s) | (n1 >> rs)),
                                                     (int64_t)((n1 << s) | (n0 >> rs)),
                                                     (int64_t)v1, (int64_t)v0, (int64_t)vv);
    uint64_t q1 = (uint64_t)st.quotDw0;
    st = divRem_q64r128_192x128x64_v_mg(st.remDw1, st.remDw0, (int64_t)(n0 << s),
                                        (int64_t)v1, (int64_t)v0, (int64_t)vv);
    uint64_t q0 = (uint64_t)st.quotDw0;
    uint64_t r0 = (uint64_t)st.remDw0, r1 = (uint64_t)st.remDw1;
    uint64_t remLo = (r0 >> s) | (r1 << rs), remHi = r1 >> s;
    int e2 = exp - k;
    if ((remLo == hl) && (remHi == hh)) {
        // Exact: q * y = x * 10^k, so q has k - j trailing zeros to strip, j the
        // least power for which y divides x * 10^j.
        int ty = ctz_int_64((int64_t)b);
        if (b == 0) {
            ty = 64 + ctz_int_64((int64_t)yhi);
        }
        int tx = ctz_int_64((int64_t)a);
        if (a == 0) {
            tx = 64 + ctz_int_64((int64_t)xhi);
        }
        // Go's shift by 64 gives 0; C's is undefined, so a zero shift keeps the word.
        uint64_t yol = (b >> (ty & 63)) | (((ty & 63) != 0) ? yhi << (64 - (ty & 63)) : 0);
        uint64_t yoh = yhi >> (ty & 63);
        if (ty >= 64) {
            yol = yhi >> (ty - 64);
            yoh = 0;
        }
        int fy = factorsOf5UpTo_128(yol, yoh, 64);
        int j = imax3(ty - tx, fy - factorsOf5UpTo_128(a, xhi, fy), 0);
        divExactPow10_128(q0, q1, k - j, &q0, &q1);
        e2 = exp - j;
    } else if ((rnd == 0) && ((remLo | remHi) == 0) && ((b & 1) == 0)) {
        q0 &= ~(uint64_t)1; // a tie: the even neighbour
    }
    if (((q1 == (uint64_t)pow10_128_dw1(34)) && (q0 == (uint64_t)pow10_128_dw0(34))) || (e2 < -6176) || (e2 > 6111)) {
        return d128bid_divGeneral(x, y, rnd, pfpsf);
    }
    if (!((remLo == hl) && (remHi == hh))) { *pfpsf |= BID_INEXACT; }
    return bid_make((int64_t)q0, (int64_t)((uint64_t)(e2 + 6176) << 49) | signBit | (int64_t)q1);
}

static PRIM_NOINLINE BID_UINT128 divRest(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return divRestBody(x, y, 0, pfpsf);
}

static PRIM_NOINLINE BID_UINT128 divRestModes(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    return divRestBody(x, y, rnd, pfpsf);
}

// divWordsBody is the divide, in one frame for a
// one-word divisor; everything else goes to
// divRestBody, which takes a two-word divisor in one more frame. Every other case
// (a special or zero operand, an exponent that leaves the format, a quotient that
// rounds up to 10^34) goes to divGeneral, which gives the same value
// there.
//
//   - A power-of-ten divisor moves the point: the dividend, stripped of up to
//     digits(y) - 1 trailing zeros toward the preferred exponent.
//   - Otherwise the dividend is scaled by 10^k so that the quotient has exactly 34
//     digits (k from the digit counts and one branch-free compare), half of the
//     divisor (or as divKind says) is added, and the division is two steps of two
//     words by one. The rounded quotient is then the truncated one; a remainder equal to what was added
//     means the division was exact (the quotient is stripped back toward the
//     preferred exponent), and for ties-to-even a zero remainder with an even
//     divisor is a tie (made even).
//   - The two steps divide by 32-bit halves on the hardware divider for a
//     divisor below 2^32, and otherwise by the Moller-Granlund reciprocal
//     (vReciprocal_64_64_mgNewton, no divide): a 128/64 divide is a software
//     routine on arm64.
PRIM_ALWAYS_INLINE BID_UINT128 divWordsBody(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    uint64_t a = x.w[BID_LOW_128W], xhi = (x.w[BID_HIGH_128W] & BID_HI49), b = y.w[BID_LOW_128W];
    if ((!bid_admit(x) || !bid_admit(y)) || ((y.w[BID_HIGH_128W] & BID_HI49) != 0) || (b == 0) || ((a | xhi) == 0)) {
        return (rnd == 0) ? divRest(x, y, pfpsf) : divRestModes(x, y, rnd, pfpsf);
    }
    int64_t signBit = ((int64_t)x.w[BID_HIGH_128W] ^ (int64_t)y.w[BID_HIGH_128W]) & BID_SIGN; // the quotient's sign, at bit 49
    int exp = bid_qExp(x) - bid_qExp(y);                           // the preferred exponent
    int db = digitLen_word(b);

    if (b == (uint64_t)pow10_128_dw0(db - 1)) {
        // A power of ten.
        uint64_t q0 = a, q1 = xhi;
        int e = exp - (db - 1);
        if (db > 1) {
            Stripped128StripCount ss = strip_s128sc_128((int64_t)a, (int64_t)xhi, db - 1);
            q0 = (uint64_t)ss.strippedDw0;
            q1 = (uint64_t)ss.strippedDw1;
            e = e + ss.stripCount;
        }
        if ((e < -6176) || (e > 6111)) {
            return d128bid_divGeneral(x, y, rnd, pfpsf);
        }
        return bid_make((int64_t)q0, (int64_t)((uint64_t)(e + 6176) << 49) | signBit | (int64_t)q1);
    }

    // An exact quotient of one-word operands, without the long division. With b = 2^tb * 5^fb * g, b divides
    // a * 10^j for some j exactly when g divides a; the least such j is then
    // max(tb - twos(a), fb - fives(a), 0), and a * 10^j / b is the result at j
    // places below the preferred exponent, already stripped. An inexact division
    // leaves at the test of g.
    if (xhi == 0) {
        int tb = ctz_int_64((int64_t)b);
        uint64_t g;
        int fb = factorsOf5_64(b >> tb, &g);
        if (a % g == 0) {
            int fa = factorsOf5UpTo_128(a, 0, fb);
            int j = imax3(tb - ctz_int_64((int64_t)a), fb - fa, 0);
            if (j <= 19) {
                uint64_t hi;
                uint64_t lo = umulFull_64_64x64(a, (uint64_t)pow10_128_dw0(j), &hi);
                if (hi == 0) {
                    int e = exp - j;
                    if ((e >= -6176) && (e <= 6111)) {
                        return bid_make((int64_t)(lo / b), (int64_t)((uint64_t)(e + 6176) << 49) | signBit);
                    }
                }
            }
        }
    }

    // The dividend scaled by 10^k, three words, with k such that the quotient has
    // 34 digits: lt is 1 when the dividend's leading digits are below the
    // divisor's once both are aligned.
    uint64_t n0, n1, n2, z;
    int k;
    if (xhi == 0) {
        // One-word dividend: whichever coefficient is shorter is scaled by the
        // difference in digits, the other by 10^0.
        int e = db - digitLen_word(a);
        int ea = (e < 0) ? 0 : e;
        int eb = (-e < 0) ? 0 : -e;
        uint64_t ah, bh;
        uint64_t al = umulFull_64_64x64(a, (uint64_t)pow10_128_dw0(ea), &ah);
        uint64_t bl = umulFull_64_64x64(b, (uint64_t)pow10_128_dw0(eb), &bh);
        uint64_t lt = subBorrow64(0, al, bl, &z);
        lt = subBorrow64(lt, ah, bh, &z);
        k = 33 + e + (int)lt;
        uint64_t m = a;
        int p = k;
        if (k > 38) {
            // Past the last 128-bit power: a has at most digits(b) - 4 digits
            // then, and a * 10^(k - 38) fits one word.
            m = a * (uint64_t)pow10_128_dw0(k - 38);
            p = 38;
        }
        uint64_t t0 = (uint64_t)pow10_128_dw0(p), t1 = (uint64_t)pow10_128_dw1(p);
        uint64_t h0, l1;
        n0 = umulFull_64_64x64(m, t0, &h0);
        l1 = umulFull_64_64x64(m, t1, &n2);
        uint64_t c = addCarry64(0, h0, l1, &n1);
        n2 += c;
    } else {
        // Two-word dividend: it is the longer by e >= 0 digits, and the divisor
        // scaled by 10^e still fits two words.
        int e = digitLen_int_128((int64_t)a, (int64_t)xhi) - db;
        uint64_t t0 = (uint64_t)pow10_128_dw0(e), t1 = (uint64_t)pow10_128_dw1(e);
        uint64_t bh;
        uint64_t bl = umulFull_64_64x64(b, t0, &bh);
        bh += b * t1;
        uint64_t lt = subBorrow64(0, a, bl, &z);
        lt = subBorrow64(lt, xhi, bh, &z);
        k = 33 - e + (int)lt;
        t0 = (uint64_t)pow10_128_dw0(k);
        t1 = (uint64_t)pow10_128_dw1(k);
        uint64_t h00, h01, h10;
        uint64_t l00 = umulFull_64_64x64(a, t0, &h00);
        uint64_t l01 = umulFull_64_64x64(a, t1, &h01);
        uint64_t l10 = umulFull_64_64x64(xhi, t0, &h10);
        n0 = l00;
        uint64_t c1 = addCarry64(0, h00, l01, &n1);
        uint64_t c2 = addCarry64(0, n1, l10, &n1);
        n2 = h01 + h10 + xhi * t1 + c1 + c2;
    }
    uint64_t half = b >> 1;
    if (rnd != 0) {
        int kind = divKind(rnd, signBit);
        half = (kind == 1) ? half : (kind == 2) ? b - 1 : 0;
    }
    uint64_t c = addCarry64(0, n0, half, &n0);
    c = addCarry64(c, n1, 0, &n1);
    n2 += c;

    // The quotient is below 2^113, so n2 < b: each step's quotient is one word.
    uint64_t q1, q0, rem;
    if ((b >> 32) == 0) {
        // 32 bits at a time: each partial dividend is below b * 2^32.
        uint64_t w = (n2 << 32) | (n1 >> 32);
        uint64_t qa = w / b;
        w = ((w - qa * b) << 32) | (n1 & UINT64_C(0xFFFFFFFF));
        uint64_t qb = w / b;
        w = ((w - qb * b) << 32) | (n0 >> 32);
        q1 = (qa << 32) | qb;
        qa = w / b;
        w = ((w - qa * b) << 32) | (n0 & UINT64_C(0xFFFFFFFF));
        qb = w / b;
        q0 = (qa << 32) | qb;
        rem = w - qb * b;
    } else {
        unsigned s = (unsigned)clz_int_64((int64_t)b);
        uint64_t d = b << s;
        uint64_t v = vReciprocal_64_64_mgNewton(d);
        // Go's shift by 64 gives 0; C's is undefined, so a zero shift keeps the word.
        uint64_t u2 = (n2 << s) | ((s != 0) ? n1 >> (64 - s) : 0);
        uint64_t u1 = (n1 << s) | ((s != 0) ? n0 >> (64 - s) : 0);
        Quot64Rem64 st = divRem_q64r64_128x64x64_v_mg((int64_t)u2, (int64_t)u1, (int64_t)d, (int64_t)v);
        q1 = (uint64_t)st.quotDw0;
        st = divRem_q64r64_128x64x64_v_mg(st.remDw0, (int64_t)(n0 << s), (int64_t)d, (int64_t)v);
        q0 = (uint64_t)st.quotDw0;
        rem = (uint64_t)st.remDw0 >> s;
    }

    int e = exp - k;
    if (rem == half) {
        // Exact: the zeros the scale put in go, as far as the preferred exponent.
        // q * b = x * 10^k, so q has k - j trailing zeros to strip, with j the
        // least power for which b divides x * 10^j (see the one-word test above):
        // one exact division by 10^(k - j).
        int tb = ctz_int_64((int64_t)b);
        uint64_t g;
        int fb = factorsOf5_64(b >> tb, &g);
        int tx = ctz_int_64((int64_t)a);
        if (a == 0) {
            tx = 64 + ctz_int_64((int64_t)xhi);
        }
        int j = imax3(tb - tx, fb - factorsOf5UpTo_128(a, xhi, fb), 0);
        divExactPow10_128(q0, q1, k - j, &q0, &q1);
        e = exp - j;
    } else if ((rnd == 0) && (rem == 0) && ((b & 1) == 0)) {
        q0 &= ~(uint64_t)1; // a tie: the even neighbour
    }
    if (((q1 == (uint64_t)pow10_128_dw1(34)) && (q0 == (uint64_t)pow10_128_dw0(34))) || (e < -6176) || (e > 6111)) {
        return d128bid_divGeneral(x, y, rnd, pfpsf);
    }
    if (rem != half) { *pfpsf |= BID_INEXACT; }
    return bid_make((int64_t)q0, (int64_t)((uint64_t)(e + 6176) << 49) | signBit | (int64_t)q1);
}

static PRIM_NOINLINE BID_UINT128 divWordsModes(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    return divWordsBody(x, y, rnd, pfpsf);
}

BID_UINT128 d128bid_div(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_div(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    // Ties to even is the kernel itself, with no second call.
    if (rnd_mode == 0) {
        return divWordsBody(x, y, 0, pfpsf);
    }
    return (rnd_mode <= 4) ? divWordsModes(x, y, rnd_mode, pfpsf) : d128bid_divGeneral(x, y, rnd_mode, pfpsf);
}
