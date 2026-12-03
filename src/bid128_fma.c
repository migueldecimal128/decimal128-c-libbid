// SPDX-License-Identifier: MIT
// Fused multiply-add, on the stored BID words for ties-to-even (see bid128_addsub.c).
// The kernel is the engine's (D128ArithFma.c).

#include <stddef.h>
#include <stdint.h>

#include "bid_kernel.h"

#include "D128ArithFma.h"
#include "FinalizeTte.h"
#include "MulPow10.h"
#include "Native128.h"
#include "PrimitiveTables.h"
#include "Tier0.h"
#include "U256.h"

BID_UINT128 d128bid_add(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

static PRIM_NOINLINE BID_UINT128 fmaGeneral(BID_UINT128 x, BID_UINT128 y, BID_UINT128 a, _IDEC_round rnd_mode,
                                            _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_fma_ctx(shim_decode(x), shim_decode(y), shim_decode(a), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

static PRIM_NOINLINE BID_UINT128 fmaWords(BID_UINT128 x, BID_UINT128 y, BID_UINT128 a, _IDEC_flags *pfpsf) {
    uint64_t xl = x.w[0], xh = (x.w[1] & BID_HI49);
    uint64_t yl = y.w[0], yh = (y.w[1] & BID_HI49);
    uint64_t al = a.w[0], ah = (a.w[1] & BID_HI49);
    if ((!bid_admit(x) || !bid_admit(y)) || !bid_admit(a) || ((xl | xh) == 0) || ((yl | yh) == 0) || ((al | ah) == 0)) {
        return fmaGeneral(x, y, a, 0, pfpsf);
    }
    uint64_t z;
    // The product, four words.
    uint64_t g00, g01, g10, g11;
    uint64_t p0 = umulFull_64_64x64(xl, yl, &g00);
    uint64_t f01 = umulFull_64_64x64(xl, yh, &g01);
    uint64_t f10 = umulFull_64_64x64(xh, yl, &g10);
    uint64_t f11 = umulFull_64_64x64(xh, yh, &g11);
    uint64_t p1, p2, p3;
    uint64_t k1 = addCarry64(0, g00, f01, &p1);
    uint64_t k2 = addCarry64(0, p1, f10, &p1);
    k1 = addCarry64(k1, g01, g10, &p2);
    k2 = addCarry64(k2, p2, f11, &p2);
    p3 = g11 + k1 + k2;
    int ep = bid_qExp(x) + bid_qExp(y);
    int ea = bid_qExp(a);
    int64_t pSign = ((int64_t)x.w[1] ^ (int64_t)y.w[1]) & BID_SIGN;
    int64_t aSign = (int64_t)a.w[1] & BID_SIGN;
    if (((p3 | p2) == 0) && ((p1 >> 48) == 0) && (ep >= -6176) && (ep <= 6111)) {
        return d128bid_add(bid_make((int64_t)p0, (int64_t)((uint64_t)(ep + 6176) << 49) | pSign | (int64_t)p1), a, 0, pfpsf);
    }
    int dp = digitLen_u256(p0, p1, p2, p3);
    int da = digitLen_u128(al, ah);

    uint64_t s0, s1, s2 = 0, s3 = 0; // the exact sum, or a scaled to 34 digits
    int exp;
    int64_t sign;
    bool inexact = false;
    uint64_t c;
    if (((ep >= ea) && (dp + ep - ea <= 76)) || ((ea > ep) && (da + ea - ep <= 76))) {
        // Exact alignment: m * 10^G at n's exponent, then +- n.
        uint64_t m0, m1, m2, m3, n0, n1, n2, n3;
        int g;
        int64_t mSign;
        if (ep >= ea) {
            m0 = p0; m1 = p1; m2 = p2; m3 = p3;
            n0 = al; n1 = ah; n2 = 0; n3 = 0;
            mSign = pSign; g = ep - ea; exp = ea;
        } else {
            m0 = al; m1 = ah; m2 = 0; m3 = 0;
            n0 = p0; n1 = p1; n2 = p2; n3 = p3;
            mSign = aSign; g = ea - ep; exp = ep;
        }
        int64_t nSign = (pSign ^ aSign) ^ mSign;
        if (g > 0) {
            U256 sc = mulPow10_256_256((int64_t)m0, (int64_t)m1, (int64_t)m2, (int64_t)m3, g);
            m0 = (uint64_t)sc.dw0; m1 = (uint64_t)sc.dw1; m2 = (uint64_t)sc.dw2; m3 = (uint64_t)sc.dw3;
        }
        sign = mSign;
        if (pSign == aSign) {
            c = addCarry64(0, m0, n0, &s0);
            c = addCarry64(c, m1, n1, &s1);
            c = addCarry64(c, m2, n2, &s2);
            s3 = m3 + n3 + c;
        } else {
            c = subBorrow64(0, m0, n0, &s0);
            c = subBorrow64(c, m1, n1, &s1);
            c = subBorrow64(c, m2, n2, &s2);
            c = subBorrow64(c, m3, n3, &s3);
            if (c != 0) {
                // n was the larger: negate, take its sign.
                c = subBorrow64(0, 0, s0, &s0);
                c = subBorrow64(c, 0, s1, &s1);
                c = subBorrow64(c, 0, s2, &s2);
                subBorrow64(c, 0, s3, &s3);
                sign = nSign;
            }
            if (((s0 | s1 | s2 | s3) == 0) && (exp >= -6176) && (exp <= 6111)) {
                return bid_make(0, (int64_t)((uint64_t)(exp + 6176) << 49)); // an exact cancellation: +0
            }
        }
        // Rounded once to 34 digits.
        int j = digitLen_u256(s0, s1, s2, s3) - 34;
        if (j > 0) {
            if (exp + j < -6176) {
                // The subnormal range removes more digits than the precision does.
                return fmaGeneral(x, y, a, 0, pfpsf);
            }
            uint64_t h0, h1, h2, h3;
            pow10_4(j, &h0, &h1, &h2, &h3);
            h0 = (h0 >> 1) | (h1 << 63);
            h1 = (h1 >> 1) | (h2 << 63);
            h2 = (h2 >> 1) | (h3 << 63);
            h3 = h3 >> 1;
            c = addCarry64(0, s0, h0, &s0);
            c = addCarry64(c, s1, h1, &s1);
            c = addCarry64(c, s2, h2, &s2);
            s3 += h3 + c;
            uint64_t r0, r1, r2, r3;
            divRemPow10_256(s0, s1, s2, s3, j, &s0, &s1, &r0, &r1, &r2, &r3);
            inexact = (r0 != h0) || (r1 != h1) || (r2 != h2) || (r3 != h3);
            s2 = 0; // the quotient is below 10^34 + 1
            s3 = 0;
            if ((r0 | r1 | r2 | r3) == 0) {
                s0 &= ~(uint64_t)1; // a tie: the even neighbour
            }
            exp = exp + j;
            if ((s1 == (uint64_t)pow10_128_dw1(34)) && (s0 == (uint64_t)pow10_128_dw0(34))) {
                s0 = (uint64_t)pow10_128_dw0(33);
                s1 = (uint64_t)pow10_128_dw1(33);
                exp = exp + 1;
            }
        }
    } else if (ea > ep) {
        // The addend far above the product: a scaled to 34 digits, p / 10^d rounded
        // half up beside it (d > 42 here, so the quotient is small; past 76, p is
        // below half a unit and only says the result is inexact).
        int m = 34 - da;
        uint64_t t0 = (uint64_t)pow10_128_dw0(m), t1 = (uint64_t)pow10_128_dw1(m);
        s0 = umulFull_64_64x64(al, t0, &s1);
        s1 += al * t1 + ah * t0;
        exp = ea - m;
        int d = exp - ep;
        uint64_t q0 = 0, q1 = 0, h0 = 0, h1 = 0, h2 = 0, h3 = 0;
        bool rbZero = false, rbBelowHalf = false, rbHalf = false;
        if (d <= 76) {
            pow10_4(d, &h0, &h1, &h2, &h3);
            h0 = (h0 >> 1) | (h1 << 63);
            h1 = (h1 >> 1) | (h2 << 63);
            h2 = (h2 >> 1) | (h3 << 63);
            h3 = h3 >> 1;
            uint64_t u0, u1, u2, u3;
            c = addCarry64(0, p0, h0, &u0);
            c = addCarry64(c, p1, h1, &u1);
            c = addCarry64(c, p2, h2, &u2);
            u3 = p3 + h3 + c;
            uint64_t r0, r1, r2, r3;
            divRemPow10_256(u0, u1, u2, u3, d, &q0, &q1, &r0, &r1, &r2, &r3);
            rbZero = ((r0 | r1 | r2 | r3) == 0);
            uint64_t lt = subBorrow64(0, r0, h0, &z);
            lt = subBorrow64(lt, r1, h1, &z);
            lt = subBorrow64(lt, r2, h2, &z);
            lt = subBorrow64(lt, r3, h3, &z);
            rbBelowHalf = (lt != 0);
            rbHalf = (r0 == h0) && (r1 == h1) && (r2 == h2) && (r3 == h3);
        }
        inexact = !rbHalf;
        sign = aSign; // a scaled is the larger magnitude
        if (pSign == aSign) {
            c = addCarry64(0, s0, q0, &s0);
            s1 += q1 + c;
            uint64_t bw = subBorrow64(0, s0, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, s1, (uint64_t)pow10_128_dw1(34), &z);
            if (bw == 0) {
                // 35 digits: rounded once more, at exp + 1, from the truncated sum
                // and whether anything below it is nonzero.
                if ((d <= 76) && rbBelowHalf) {
                    c = subBorrow64(0, s0, 1, &s0);
                    s1 -= c;
                }
                bool sticky = (d > 76) || !rbHalf;
                uint64_t u, u1;
                divRemPow10_recip128(s0, s1, 1, &s0, &s1, &u, &u1);
                inexact = sticky || (u != 0);
                if ((u > 5) || ((u == 5) && (sticky || ((s0 & 1) != 0)))) {
                    c = addCarry64(0, s0, 1, &s0);
                    s1 += c;
                }
                exp = exp + 1;
            } else if (rbZero) {
                s0 &= ~(uint64_t)1; // a tie: the even neighbour
            }
        } else {
            c = subBorrow64(0, s0, q0, &s0);
            s1 -= q1 + c;
            if (rbZero) {
                c = addCarry64(0, s0, s0 & 1, &s0); // halfway: the even one
                s1 += c;
            }
            uint64_t bw = subBorrow64(0, (uint64_t)pow10_128_dw0(33), s0, &z);
            bw = subBorrow64(bw, (uint64_t)pow10_128_dw1(33), s1, &z);
            if (bw == 0) {
                // At most 10^33: a digit was lost to the scale.
                return fmaGeneral(x, y, a, 0, pfpsf);
            }
        }
    } else {
        return fmaGeneral(x, y, a, 0, pfpsf);
    }
    if (((s3 | s2) != 0) || (exp < -6176) || (exp > 6111)) {
        return fmaGeneral(x, y, a, 0, pfpsf);
    }
    uint64_t bw = subBorrow64(0, s0, (uint64_t)pow10_128_dw0(34), &z);
    bw = subBorrow64(bw, s1, (uint64_t)pow10_128_dw1(34), &z);
    if (bw == 0) {
        return fmaGeneral(x, y, a, 0, pfpsf);
    }
    if (inexact) { *pfpsf |= BID_INEXACT; }
    return bid_make((int64_t)s0, (int64_t)((uint64_t)(exp + 6176) << 49) | sign | (int64_t)s1);
}

BID_UINT128 d128bid_fma(BID_UINT128 x, BID_UINT128 y, BID_UINT128 z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_fma(BID_UINT128 x, BID_UINT128 y, BID_UINT128 z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return (rnd_mode == 0) ? fmaWords(x, y, z, pfpsf) : fmaGeneral(x, y, z, rnd_mode, pfpsf);
}
