// SPDX-License-Identifier: MIT
#include "D128ArithDiv.h"

#include <stddef.h> // NULL

#include "D128ToIntegral.h"       // d128_roundToIntegralTowardZeroSignalInexact_ctxnull
#include "Finalize.h"             // finalize_128_ctxnull
#include "FinalizeTte.h"          // bitLen_u64
#include "Native128.h"            // umulFull_64_64x64, addCarry64, subBorrow64
#include "ReciprocalDivMG.h"      // vReciprocal_64_64_mgNewton, divRem_q64r64_128x64x64_v_mg
#include "Tier0.h"                // ctz_int_64, clz_int_64
#include "MulPow10.h"             // mulPow10_256_128, mulPow10_128_128
#include "PrimitiveTables.h"      // pow10_128_dw0/dw1 (PT power-of-ten detect)
#include "Residue.h"              // residueFromRemainderDivisor_64
#include "U128Arith.h"            // fromLoHi_128_64x64, isZero_bool_128, shl/sub/cmp_128
#include "U128DivRem.h"           // divRem_q128r64_128x64, Quot128Rem64
#include "U128Strip.h"            // strip_s128sc_128, Stripped128StripCount
#include "U256Div.h"              // u256DivResidue_128, u256DivRem_128
#include "U256Mul.h"              // mul_256_128x128
#include "Verify.h"
#include "Round05Up.h"

static D128 divFnzFnz_rnd_ctx(D128 x, D128 y, bool resultSign, Round rounding, Context *ctxnull);
static D128 divPow10Divisor_rnd_ctx(D128 x, bool resultSign, int qPreferred, int m,
                                    Round rounding, Context *ctxnull);
static D128 divIntFnzFnz_rnd_ctx(D128 x, D128 y, Context *ctxnull);
static D128 remainderTruncFnzFnz(D128 x, D128 y);
static D128 remainderNearFnzFnz(D128 x, D128 y);

static int imin(int a, int b) { return (a < b) ? a : b; }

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

// fives_64 returns how many times 5 divides n (n != 0) and writes n without those
// factors to *rest. n is a multiple of 5 exactly when n times the inverse of 5
// modulo 2^64 is at most floor((2^64 - 1) / 5), and that product is then n / 5.
static inline int fives_64(uint64_t n, uint64_t *rest) {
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

// fivesUpTo_128 returns how many times 5 divides (hi:lo), which is not zero, up to
// limit: the 128-bit form of fives_64's test.
static inline int fivesUpTo_128(uint64_t lo, uint64_t hi, int limit) {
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

// divideSlow_tte is what d128_divide_tte's one-word path does not take. A two-word
// divisor (20 to 34 digits) with finite nonzero operands has the same scale, bias and
// reading of the remainder as the one-word path, with the division as two
// Moller-Granlund 3-by-2 steps (Alg. 5). Everything else goes to
// d128_divide_rnd_ctxnull. It is a function of its own, reached from the one-word
// path's fallback, as in every port (in Go the other placements slowed the one-word
// bands).
static PRIM_NOINLINE D128 divideSlow_tte(D128 x, D128 y, Context *ctxnull) {
    uint64_t a = (uint64_t)x.ubdLo64, xhi = (uint64_t)d128_hi49(x);
    uint64_t b = (uint64_t)y.ubdLo64, yhi = (uint64_t)d128_hi49(y);
    if (!bothFinite(x, y) || (yhi == 0) || ((a | xhi) == 0)) {
        return d128_divide_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
    }
    int64_t signBit = (x.ubdHi64 ^ y.ubdHi64) & (INT64_C(1) << 49);
    int exp = d128_qExp(x) - d128_qExp(y);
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

    // Biased by half the divisor.
    uint64_t hl = (b >> 1) | (yhi << 63), hh = yhi >> 1;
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
        int fy = fivesUpTo_128(yol, yoh, 64);
        int j = imax3(ty - tx, fy - fivesUpTo_128(a, xhi, fy), 0);
        divExactPow10_128(q0, q1, k - j, &q0, &q1);
        e2 = exp - j;
    } else if (((remLo | remHi) == 0) && ((b & 1) == 0)) {
        q0 &= ~(uint64_t)1; // a tie: the even neighbour
    }
    if (((q1 == (uint64_t)pow10_128_dw1(34)) && (q0 == (uint64_t)pow10_128_dw0(34))) || (e2 < -6176) || (e2 > 6111)) {
        return d128_divide_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
    }
    if (ctxnull != NULL && !((remLo == hl) && (remHi == hh))) { flags_set(ctxnull->flags, EXC754_INEXACT); }
    return d128_make((int64_t)q0, (int64_t)((uint64_t)(int64_t)e2 << 50) | signBit | (int64_t)q1);
}

// d128_divide_tte is the ties-to-even divide without a context, in one frame for a
// one-word divisor (GoUbdKernelGapWorkOrder.md L2, L3); everything else goes to
// divideSlow_tte, which takes a two-word divisor in one more frame. Every other case
// (a special or zero operand, an exponent that leaves the format, a quotient that
// rounds up to 10^34) goes to d128_divide_rnd_ctxnull, which gives the same value
// there.
//
//   - A power-of-ten divisor moves the point: the dividend, stripped of up to
//     digits(y) - 1 trailing zeros toward the preferred exponent.
//   - Otherwise the dividend is scaled by 10^k so that the quotient has exactly 34
//     digits (k from the digit counts and one branch-free compare), half of the
//     divisor is added, and the division is two steps of two words by one. The
//     rounded quotient is then the truncated one; a remainder equal to the half
//     means the division was exact (the quotient is stripped back toward the
//     preferred exponent), and a zero remainder with an even divisor is a tie
//     (made even).
//   - The two steps divide by 32-bit halves on the hardware divider for a
//     divisor below 2^32, and otherwise by the Moller-Granlund reciprocal
//     (vReciprocal_64_64_mgNewton, no divide): a 128/64 divide is a software
//     routine on arm64.
static PRIM_NOINLINE D128 divide_tte_ctxnull(D128 x, D128 y, Context *ctxnull) {
    uint64_t a = (uint64_t)x.ubdLo64, xhi = (uint64_t)d128_hi49(x), b = (uint64_t)y.ubdLo64;
    if (!bothFinite(x, y) || (d128_hi49(y) != 0) || (b == 0) || ((a | xhi) == 0)) {
        return divideSlow_tte(x, y, ctxnull);
    }
    int64_t signBit = (x.ubdHi64 ^ y.ubdHi64) & (INT64_C(1) << 49); // the quotient's sign, at bit 49
    int exp = d128_qExp(x) - d128_qExp(y);                           // the preferred exponent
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
            return d128_divide_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
        }
        return d128_make((int64_t)q0, (int64_t)((uint64_t)(int64_t)e << 50) | signBit | (int64_t)q1);
    }

    // An exact quotient of one-word operands, without the long division
    // (GoUbdKernelGapWorkOrder.md L3). With b = 2^tb * 5^fb * g, b divides
    // a * 10^j for some j exactly when g divides a; the least such j is then
    // max(tb - twos(a), fb - fives(a), 0), and a * 10^j / b is the result at j
    // places below the preferred exponent, already stripped. An inexact division
    // leaves at the test of g.
    if (xhi == 0) {
        int tb = ctz_int_64((int64_t)b);
        uint64_t g;
        int fb = fives_64(b >> tb, &g);
        if (a % g == 0) {
            int fa = fivesUpTo_128(a, 0, fb);
            int j = imax3(tb - ctz_int_64((int64_t)a), fb - fa, 0);
            if (j <= 19) {
                uint64_t hi;
                uint64_t lo = umulFull_64_64x64(a, (uint64_t)pow10_128_dw0(j), &hi);
                if (hi == 0) {
                    int e = exp - j;
                    if ((e >= -6176) && (e <= 6111)) {
                        return d128_make((int64_t)(lo / b), (int64_t)((uint64_t)(int64_t)e << 50) | signBit);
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
        int fb = fives_64(b >> tb, &g);
        int tx = ctz_int_64((int64_t)a);
        if (a == 0) {
            tx = 64 + ctz_int_64((int64_t)xhi);
        }
        int j = imax3(tb - tx, fb - fivesUpTo_128(a, xhi, fb), 0);
        divExactPow10_128(q0, q1, k - j, &q0, &q1);
        e = exp - j;
    } else if ((rem == 0) && ((b & 1) == 0)) {
        q0 &= ~(uint64_t)1; // a tie: the even neighbour
    }
    if (((q1 == (uint64_t)pow10_128_dw1(34)) && (q0 == (uint64_t)pow10_128_dw0(34))) || (e < -6176) || (e > 6111)) {
        return d128_divide_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
    }
    if (ctxnull != NULL && rem != half) { flags_set(ctxnull->flags, EXC754_INEXACT); }
    return d128_make((int64_t)q0, (int64_t)((uint64_t)(int64_t)e << 50) | signBit | (int64_t)q1);
}

D128 d128_divide_tte(D128 x, D128 y) { return divide_tte_ctxnull(x, y, NULL); }

D128 d128_divide_rnd(D128 x, D128 y, Round rnd) {
    return d128_divide_rnd_ctxnull(x, y, rnd, NULL);
}

D128 d128_divide_ctx(D128 x, D128 y, Context *ctx) {
    if (ctx->round == ROUND_TIES_TO_EVEN) {
        return divide_tte_ctxnull(x, y, ctx);
    }
    return d128_divide_rnd_ctxnull(x, y, ctx->round, ctx);
}

// MARK: - divideInteger

D128 d128_divideInteger(D128 x, D128 y) { return d128_divideInteger_ctxnull(x, y, NULL); }
D128 d128_divideInteger_ctx(D128 x, D128 y, Context *ctx) {
    return d128_divideInteger_ctxnull(x, y, ctx);
}

D128 d128_divide_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_divide_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    bool resultSign = d128_signFlag(x) != d128_signFlag(y);
    if (bothFinite(x, y)) {
        if (d128_isNotZER(x) && d128_isNotZER(y)) {
            return divFnzFnz_rnd_ctx(x, y, resultSign, rounding, ctxnull);
        }
        if (d128_isZER(x) && d128_isZER(y)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_ZERO_BY_ZERO, D128_QNAN0);
        }
        if (d128_isZER(x)) {
            return d128_zero(resultSign, d128_qExp(x) - d128_qExp(y));
        }
        return ctxSignalDivByZero_ctxnull(ctxnull, resultSign);
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    verify("", d128_isINF(x) || d128_isINF(y));
    if (d128_isINF(x) && d128_isINF(y)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_INF_BY_INF, D128_QNAN0);
    }
    if (d128_isINF(y)) {
        return d128_zero(resultSign, -6176);
    }
    return d128_infinity(resultSign);
}

D128 d128_remainderTrunc(D128 x, D128 y) { return d128_remainderTrunc_ctxnull(x, y, NULL); }

D128 d128_remainderTrunc_ctx(D128 x, D128 y, Context *ctx) {
    return d128_remainderTrunc_ctxnull(x, y, ctx);
}

D128 d128_remainderTrunc_ctxnull(D128 x, D128 y, Context *ctxnull) {
    if (bothFinite(x, y)) {
        if (d128_isNotZER(x) && d128_isNotZER(y)) {
            return remainderTruncFnzFnz(x, y);
        }
        if (d128_isZER(x) && d128_isNotZER(y)) {
            return d128_zero(d128_signFlag(x), imin(d128_qExp(x), d128_qExp(y)));
        }
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_BY_ZERO_IN_REMAINDER_OP, D128_QNAN0);
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    if (d128_isINF(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_INF_NUMERATOR_IN_REMAINDER_OP, D128_QNAN0);
    }
    return x;
}

D128 d128_remainderNear(D128 x, D128 y) { return d128_remainderNear_ctxnull(x, y, NULL); }

D128 d128_remainderNear_ctx(D128 x, D128 y, Context *ctx) {
    return d128_remainderNear_ctxnull(x, y, ctx);
}

D128 d128_remainderNear_ctxnull(D128 x, D128 y, Context *ctxnull) {
    if (bothFinite(x, y)) {
        if (d128_isNotZER(x) && d128_isNotZER(y)) {
            return remainderNearFnzFnz(x, y);
        }
        if (d128_isZER(x) && d128_isNotZER(y)) {
            return d128_zero(d128_signFlag(x), imin(d128_qExp(x), d128_qExp(y)));
        }
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_BY_ZERO_IN_REMAINDER_OP, D128_QNAN0);
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    if (d128_isINF(x)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_INF_NUMERATOR_IN_REMAINDER_OP, D128_QNAN0);
    }
    return x;
}

D128 d128_divideInteger_ctxnull(D128 x, D128 y, Context *ctxnull) {
    if (bothFinite(x, y)) {
        if (d128_isNotZER(x) && d128_isNotZER(y)) {
            return divIntFnzFnz_rnd_ctx(x, y, ctxnull);
        }
        bool resultSign = d128_signFlag(x) != d128_signFlag(y);
        if (d128_isZER(x) && d128_isZER(y)) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_ZERO_BY_ZERO, D128_QNAN0);
        }
        if (d128_isZER(x)) {
            return d128_zero(resultSign, 0);
        }
        return ctxSignalDivByZero_ctxnull(ctxnull, resultSign);
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    bool resultSign = d128_signFlag(x) != d128_signFlag(y);
    verify("", d128_isINF(x) || d128_isINF(y));
    if (d128_isINF(x) && d128_isINF(y)) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_INF_BY_INF, D128_QNAN0);
    }
    if (d128_isINF(x)) {
        return d128_infinity(resultSign);
    }
    return d128_zero(resultSign, 0);
}

static D128 divFnzFnz_rnd_ctx(D128 x, D128 y, bool resultSign, Round rounding, Context *ctxnull) {
    // Power-of-ten divisor fast path (PT). When y is a power of ten,
    // x / y = Cx * 10^(qExp(x) - qExp(y) - m) is exact and coefficient-preserving
    // (m = digitLen(y) - 1), so we skip the dividend scale + 256/128 divide and reuse
    // the exact trailing-zero strip + finalize. "Divisor coefficient is a power of ten"
    // is cohort-invariant, so one dword compare detects every representation of y.
    int m = d128_digitLen(y) - 1;
    U128 yCoeff = d128_u128(y);
    int qPreferred = d128_qExp(x) - d128_qExp(y);
    if (yCoeff.dw0 == pow10_128_dw0(m) && yCoeff.dw1 == pow10_128_dw1(m)) {
        return divPow10Divisor_rnd_ctx(x, resultSign, qPreferred, m, rounding, ctxnull);
    }

    // CD-width divisor (digitLen(y) <= 4, so m <= 3). Two sub-paths:
    //   (a) integer-exact: xCoeff / yCoeff has remainder 0, so qI already sits at the preferred
    //       exponent as the canonical cohort member -- return it directly, no scale and
    //       no trailing-zero strip. This is the ET band: one 128/64 divide.
    //   (b) inexact: the scaled dividend is exactly 34 + digitLen(y) <= 38 digits, so it
    //       fits 128 bits, and the divisor fits 64 bits -- the whole correctly-rounded
    //       result is a single 128/64 on the scaled numerator. This is the WD/XD
    //       scaled-numerator path (below) narrowed to 128-bit width; it stays 128 bits
    //       throughout rather than widening the dividend to 256 for a full-width divide.
    if (m <= 3) {
        U128 xCoeff = d128_u128(x);
        Quot128Rem64 qint = divRem_q128r64_128x64(xCoeff.dw0, xCoeff.dw1, yCoeff.dw0);
        if (qint.remDw0 == 0 && !isZero_bool_128(qint.quotDw0, qint.quotDw1)) {
            return finalize_128_ctxnull(resultSign, qPreferred,
                                        fromLoHi_128_64x64(qint.quotDw0, qint.quotDw1),
                                        RESIDUE_EXACT, rounding, ctxnull);
        }
        int digitLenDeltaCD = d128_digitLen(x) - (m + 1);
        int numeratorScaleCD = 34 - digitLenDeltaCD;
        verify("", numeratorScaleCD > 0);
        U128 scaledNumCD = mulPow10_128_128(x.ubdLo64, d128_hi49(x), numeratorScaleCD);
        Quot128Rem64 qr = divRem_q128r64_128x64(scaledNumCD.dw0, scaledNumCD.dw1, yCoeff.dw0);
        Residue residueCD = residueFromRemainderDivisor_64(qr.remDw0, yCoeff.dw0);
        int qZcd = qPreferred - numeratorScaleCD;
        U128 coefficientCD = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
        if (residueCD == RESIDUE_EXACT && qZcd < qPreferred) {
            Stripped128StripCount ss = strip_s128sc_128(coefficientCD.dw0, coefficientCD.dw1,
                                                        qPreferred - qZcd);
            coefficientCD = fromLoHi_128_64x64(ss.strippedDw0, ss.strippedDw1);
            qZcd += ss.stripCount;
        }
        return finalize_128_ctxnull(resultSign, qZcd, coefficientCD, residueCD, rounding, ctxnull);
    }

    int digitLenDelta = d128_digitLen(x) - (m + 1);
    int numeratorScale = 34 - digitLenDelta;
    verify("", numeratorScale > 0);

    // Scale x up so the quotient carries a full 34 (+1 guard) digits.
    U256 scaledNumerator = mulPow10_256_128(x.ubdLo64, d128_hi49(x), numeratorScale);
    Quot128Residue qr = u256DivResidue_128(scaledNumerator, yCoeff);
    U128 quot = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    Residue residue = qr.residue;

    int qZ = qPreferred - numeratorScale;
    U128 coefficient = quot;

    // Exact quotient below the preferred exponent: strip trailing zeros back
    // toward the preferred exponent (preserves the natural cohort).
    if (residue == RESIDUE_EXACT && qZ < qPreferred) {
        Stripped128StripCount ss = strip_s128sc_128(coefficient.dw0, coefficient.dw1,
                                                    qPreferred - qZ);
        coefficient = fromLoHi_128_64x64(ss.strippedDw0, ss.strippedDw1);
        qZ += ss.stripCount;
    }

    return finalize_128_ctxnull(resultSign, qZ, coefficient, residue, rounding, ctxnull);
}

// PT fast path: divide by a power of ten (value 10^(m + qExp(y))).
// The result is exact and keeps the dividend's coefficient: `Cx * 10^(qPreferred - m)`,
// where `qPreferred = qExp(x) - qExp(y)`. As in the general exact case, the natural
// exponent sits `m` below the preferred exponent, so strip up to `m` trailing zeros
// from `Cx` back toward it (no-op when `Cx` has none), then let `finalize` apply the
// usual range/clamp/subnormal handling. Never rounds.
static D128 divPow10Divisor_rnd_ctx(D128 x, bool resultSign, int qPreferred, int m,
                                    Round rounding, Context *ctxnull) {
    int qZ = qPreferred - m;
    U128 coefficient = d128_u128(x);
    if (m > 0) {  // qZ < qPreferred: trailing zeros in Cx can move us back toward preferred
        Stripped128StripCount ss = strip_s128sc_128(coefficient.dw0, coefficient.dw1, m);
        coefficient = fromLoHi_128_64x64(ss.strippedDw0, ss.strippedDw1);
        qZ += ss.stripCount;
    }
    return finalize_128_ctxnull(resultSign, qZ, coefficient, RESIDUE_EXACT, rounding, ctxnull);
}

static D128 divIntFnzFnz_rnd_ctx(D128 x, D128 y, Context *ctxnull) {
    D128 q1 = d128_divide_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, NULL); // quiet
    verify("", d128_isFIN(q1));
 
    // Round to integral toward zero: drops the fractional part, qExp >= 0.
    D128 q2 = d128_roundToIntegralTowardZeroSignalInexact_ctxnull(q1, NULL);
    verify("", d128_isFIN(q2));
    int q2Q = d128_qExp(q2);
    verify("", q2Q >= 0);
 
    if (q2Q == 0) {
        return q2;
    }
    if (d128_isZER(q2)) {
        return d128_zero(d128_signFlag(q2), 0);
    }
    int zQ = q2Q;
    int digitLen = d128_digitLen(q2);
    int headroom = 34 - digitLen;
    if (headroom < zQ) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_DIV_INT_OVERFLOWS_COEFFICIENT, D128_QNAN0);
    }
    return decimalFNZ_128(d128_signFlag(q2), 0, mulPow10_128_128(q2.ubdLo64, d128_hi49(q2), zQ));
}

// MARK: - remainder

// RemainderExactWorkOrder.md §2. Both remainders are exact for every finite
// non-zero x and y, however large the quotient x/y (IEEE 754-2019 §5.3.1).
// Everything happens on coefficients at the common exponent
// e = min(qExp(x), qExp(y)):
//
//   X = |x|'s coefficient at e,  h = |y|'s coefficient at e,  r2 = X mod 2h
//
// r2 gives both the truncated remainder (r2 or r2 - h) and the parity of the
// truncated quotient (odd iff r2 >= h), which remainderNear needs for ties.
// When qExp(x) > qExp(y), X = xCoeff * 10^k is never formed: r2 = xCoeff * (10^k mod 2h)
// mod 2h. No quotient is ever formed, and the result's coefficient is below h
// (or below xCoeff when qExp(x) < qExp(y)), so it always fits 34 digits at e.
// Signs are applied last: the result takes the sign of x, or its negation
// when remainderNear rounds the quotient away from zero.

// Whether qExp(x) < qExp(y) and the digit lengths alone show |y| > 2|x|:
// both quotients are 0 and both remainders are x itself.
static bool remQuotientIsZero(D128 x, D128 y) {
    int d = d128_qExp(y) - d128_qExp(x);
    return (d > 0) && (d128_digitLen(y) + d > d128_digitLen(x) + 1);
}

// h: |y|'s coefficient at e = min(qExp(x), qExp(y)). Below 10^35 once
// remQuotientIsZero has been ruled out.
static U128 remDivisorAtMinExp(D128 x, D128 y) {
    int d = d128_qExp(y) - d128_qExp(x);
    if (d <= 0) {
        return d128_u128(y);
    }
    verify("", d <= 34);
    return mulPow10_128_128(y.ubdLo64, d128_hi49(y), d);
}

// a mod m.
static U128 remMod(U128 a, U128 m) {
    U256 x = {.dw0 = a.dw0, .dw1 = a.dw1, .dw2 = 0, .dw3 = 0};
    Quot128Rem128 qr = u256DivRem_128(x, m);
    return fromLoHi_128_64x64(qr.remDw0, qr.remDw1);
}

// (a * b) mod m. The caller guarantees a * b / m < 2^128 (the u256DivRem_128
// contract): here always a < 2^128 and b < m, or a, b < m.
static U128 remMulMod(U128 a, U128 b, U128 m) {
    U256 p = mul_256_128x128(a.dw0, a.dw1, b.dw0, b.dw1);
    Quot128Rem128 qr = u256DivRem_128(p, m);
    return fromLoHi_128_64x64(qr.remDw0, qr.remDw1);
}

// 10^k mod m, k in 1...12287, m >= 2. k <= 38 reads the table; larger k
// runs left-to-right over 5-bit windows of k: acc <- acc^32 * 10^w mod m.
// Each squaring has acc < m, and each window multiply has 10^w < 2^103, so
// every quotient stays below 2^128.
static U128 remPow10Mod(int k, U128 m) {
    if (k <= 38) {
        return remMod(pow10U128(k), m);
    }
    int shift = 0;
    while ((k >> shift) > 31) {
        shift += 5;
    }
    U128 acc = remMod(pow10U128(k >> shift), m);
    while (shift > 0) {
        shift -= 5;
        int i = 0;
        while (i < 5) {
            acc = remMulMod(acc, acc, m);
            i += 1;
        }
        int w = (k >> shift) & 31;
        if (w != 0) {
            acc = remMulMod(pow10U128(w), acc, m);
        }
    }
    return acc;
}

// r2 = X mod 2h, X = |x|'s coefficient at e = min(qExp(x), qExp(y)).
static U128 remCoeffMod2H(D128 x, D128 y, U128 h) {
    U128 m = shl_128_128(h.dw0, h.dw1, 1);
    int k = d128_qExp(x) - d128_qExp(y);
    if (k <= 0) {
        return remMod(d128_u128(x), m);
    }
    return remMulMod(d128_u128(x), remPow10Mod(k, m), m);
}

// The finite result sign * r * 10^e; a zero r gives a zero of that sign.
static D128 remResult(bool sign, int e, U128 r) {
    if (isZero_bool_128(r.dw0, r.dw1)) {
        return d128_zero(sign, e);
    }
    return decimalFNZ_128(sign, e, r);
}

// x - trunc(x/y) * y, exact.
static D128 remainderTruncFnzFnz(D128 x, D128 y) {
    if (remQuotientIsZero(x, y)) {
        return x;
    }
    U128 h = remDivisorAtMinExp(x, y);
    U128 r2 = remCoeffMod2H(x, y, h);
    int e = imin(d128_qExp(x), d128_qExp(y));
    if (cmp_int_128x128(r2.dw0, r2.dw1, h.dw0, h.dw1) >= 0) {
        return remResult(d128_signFlag(x), e, sub_128_128x128(r2.dw0, r2.dw1, h.dw0, h.dw1));
    }
    return remResult(d128_signFlag(x), e, r2);
}

// x - n * y, n = x/y rounded to the nearest integer, ties to even; exact.
static D128 remainderNearFnzFnz(D128 x, D128 y) {
    if (remQuotientIsZero(x, y)) {
        return x;
    }
    U128 h = remDivisorAtMinExp(x, y);
    U128 r2 = remCoeffMod2H(x, y, h);
    int e = imin(d128_qExp(x), d128_qExp(y));
    bool truncIsOdd = (cmp_int_128x128(r2.dw0, r2.dw1, h.dw0, h.dw1) >= 0);
    U128 r = (truncIsOdd) ? sub_128_128x128(r2.dw0, r2.dw1, h.dw0, h.dw1) : r2;
    // Round the quotient away from zero when r > h/2, or r == h/2 and the
    // truncated quotient is odd: the remainder becomes -(h - r), 0 < h - r < h.
    U128 twoR = shl_128_128(r.dw0, r.dw1, 1);
    int cmp = cmp_int_128x128(twoR.dw0, twoR.dw1, h.dw0, h.dw1);
    if ((cmp > 0) || ((cmp == 0) && truncIsOdd)) {
        return decimalFNZ_128(!d128_signFlag(x), e, sub_128_128x128(h.dw0, h.dw1, r.dw0, r.dw1));
    }
    return remResult(d128_signFlag(x), e, r);
}