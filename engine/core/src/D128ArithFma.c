// SPDX-License-Identifier: MIT
#include "D128ArithFma.h"

#include <stddef.h> // NULL

#include "CalcBitLenDigitLen.h" // digitLen_int_256
#include "D128ArithAdd.h"    // d128_add_rnd_ctxnull, preferMinimumQExp_exact
#include "DivPow10.h"           // div_256_pow10_checked_q256res
#include "Finalize.h"           // finalize_256_ctxnull
#include "FinalizeTte.h"        // digitLen_u128/u256, pow10_4, divRemPow10_256, divRemPow10_recip128
#include "Native128.h"          // umulFull_64_64x64, addCarry64, subBorrow64
#include "PrimitiveTables.h"    // pow10_128_dw0/dw1
#include "MulPow10.h"           // mulPow10_256_256
#include "Residue.h"            // residueSubtractionInverse
#include "Tier0.h"              // ushr_64_64
#include "U256.h"
#include "U256AddSub.h"         // add/sub_256_256x256, subAbs_d256swap_256x256, Diff256Swap
#include "U256Mul.h"            // mul_256_128x128
#include "Verify.h"
#include "Round05Up.h"

static int imin(int a, int b) { return (a < b) ? a : b; }
static int imax(int a, int b) { return (a > b) ? a : b; }
static bool u256IsZero(U256 v) { return (v.dw0 | v.dw1 | v.dw2 | v.dw3) == 0; }

static D128 fmaSlow_rnd_ctxnull(D128 x, D128 y, D128 a, U256 prod, Round rounding, Context *ctxnull);
static D128 fmaNanOperand_ctxnull(D128 x, D128 y, D128 a, Context *ctxnull);
static D128 fmaZeroProd_ctxnull(D128 x, D128 y, D128 a, Round rounding, Context *ctxnull);
static D128 fmaInfProdCtx(bool infSign, D128 a);
static D128 fmaFnzFnzZer_ctxnull(bool prodSign, int prodQ, U256 prod, D128 a, Round rounding,
                             Context *ctxnull);
static D128 addWideAndFinalize_rnd_ctxnull(bool prodSign, int prodQ, U256 prodCoeff, bool aSign,
                                       int aQ, U256 aCoeff, bool zeroSign, Round rounding,
                                       Context *ctxnull);
static D128 addWideAndFinalizeLikeSign_rnd_ctxnull(bool sign, int mQ, U256 mCoeff, int nQ,
                                               U256 nCoeff, Round rounding, Context *ctxnull);
static D128 addWideAndFinalizeUnlikeSign_rnd_ctxnull(bool mSign, int mQ, U256 mCoeff, bool nSign,
                                                 int nQ, U256 nCoeff, bool zeroSign,
                                                 Round rounding, Context *ctxnull);

D128 d128_fma_rnd_ctxnull(D128 x, D128 y, D128 a, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_fma_rnd_ctxnull(x, y, a, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    U256 prod = mul_256_128x128(x.ubdLo64, d128_hi49(x), y.ubdLo64, d128_hi49(y));
    int prodQExp = (int)d128_qExp(x) + (int)d128_qExp(y);
    bool prodSignFlag = d128_signFlag(x) != d128_signFlag(y);
    // Fast path: product fits in 128 bits, exponent in range, x, y and a finite.
    // Then the product is exact as a D128 and product + a rounds exactly once.
    // x and y must be checked too: a special's qExp is an encoding code, and a
    // zero coefficient makes the product "fit", so the range test alone lets
    // Inf/NaN times a low-exponent zero through (CairoVectorsWorkOrder.md §3.2).
    if (((prod.dw3 | prod.dw2) == 0 && ushr_64_64(prod.dw1, 48) == 0)
        && prodQExp >= -6176 && prodQExp <= 6111
        && d128_isFIN(x) && d128_isFIN(y) && d128_isFIN(a)) {
        U128 lo = {.dw0 = prod.dw0, .dw1 = prod.dw1};
        D128 product = d128_fromSignQExpCoeff(prodSignFlag, prodQExp, lo);
        return d128_add_rnd_ctxnull(product, a, rounding, ctxnull);
    }
    return fmaSlow_rnd_ctxnull(x, y, a, prod, rounding, ctxnull);
}

// d128_fma_tte is the ties-to-even x * y + a without a context, in one frame for
// finite nonzero operands (GoUbdKernelGapWorkOrder.md, FMA). The product p is formed
// exactly (up to 68 digits); m is the operand with the larger exponent and n the
// other, G apart.
//
//   - Exact alignment (digits(m) + G <= 76): m * 10^G +- n is exact in four words at
//     n's exponent, and is rounded once to 34 digits: half of 10^j is added and one
//     reciprocal division by 10^j (divRemPow10_256) gives the quotient; a zero
//     remainder is a tie (made even). An exact cancellation is +0.
//   - The addend far above the product (m = a, past exact alignment): a is scaled to
//     34 digits and p / 10^d, rounded half up the same way, is added or subtracted,
//     as in d128_add_tte's rounding path; a sum of 35 digits is rounded once more
//     from the truncated sum and whether anything below is nonzero.
//
// A product of at most 112 bits is packed and added by d128_add_tte. Everything else
// (specials, zeros, a product far above the addend, results that leave the format or
// lose a digit) goes to d128_fma_rnd_ctxnull, which gives the same value there.
D128 d128_fma_tte(D128 x, D128 y, D128 a) {
    uint64_t xl = (uint64_t)x.ubdLo64, xh = (uint64_t)d128_hi49(x);
    uint64_t yl = (uint64_t)y.ubdLo64, yh = (uint64_t)d128_hi49(y);
    uint64_t al = (uint64_t)a.ubdLo64, ah = (uint64_t)d128_hi49(a);
    if (!bothFinite(x, y) || !d128_isFIN(a) || ((xl | xh) == 0) || ((yl | yh) == 0) || ((al | ah) == 0)) {
        return d128_fma_rnd_ctxnull(x, y, a, ROUND_TIES_TO_EVEN, NULL);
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
    int ep = d128_qExp(x) + d128_qExp(y);
    int ea = d128_qExp(a);
    int64_t pSign = (x.ubdHi64 ^ y.ubdHi64) & (INT64_C(1) << 49);
    int64_t aSign = a.ubdHi64 & (INT64_C(1) << 49);
    if (((p3 | p2) == 0) && ((p1 >> 48) == 0) && (ep >= -6176) && (ep <= 6111)) {
        return d128_add_tte(d128_make((int64_t)p0, (int64_t)((uint64_t)(int64_t)ep << 50) | pSign | (int64_t)p1), a);
    }
    int dp = digitLen_u256(p0, p1, p2, p3);
    int da = digitLen_u128(al, ah);

    uint64_t s0, s1, s2 = 0, s3 = 0; // the exact sum, or a scaled to 34 digits
    int exp;
    int64_t sign;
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
                return d128_make(0, (int64_t)((uint64_t)(int64_t)exp << 50)); // an exact cancellation: +0
            }
        }
        // Rounded once to 34 digits.
        int j = digitLen_u256(s0, s1, s2, s3) - 34;
        if (j > 0) {
            if (exp + j < -6176) {
                // The subnormal range removes more digits than the precision does.
                return d128_fma_rnd_ctxnull(x, y, a, ROUND_TIES_TO_EVEN, NULL);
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
                return d128_fma_rnd_ctxnull(x, y, a, ROUND_TIES_TO_EVEN, NULL);
            }
        }
    } else {
        return d128_fma_rnd_ctxnull(x, y, a, ROUND_TIES_TO_EVEN, NULL);
    }
    if (((s3 | s2) != 0) || (exp < -6176) || (exp > 6111)) {
        return d128_fma_rnd_ctxnull(x, y, a, ROUND_TIES_TO_EVEN, NULL);
    }
    uint64_t bw = subBorrow64(0, s0, (uint64_t)pow10_128_dw0(34), &z);
    bw = subBorrow64(bw, s1, (uint64_t)pow10_128_dw1(34), &z);
    if (bw == 0) {
        return d128_fma_rnd_ctxnull(x, y, a, ROUND_TIES_TO_EVEN, NULL);
    }
    return d128_make((int64_t)s0, (int64_t)((uint64_t)(int64_t)exp << 50) | sign | (int64_t)s1);
}

D128 d128_fma_rnd(D128 x, D128 y, D128 a, Round rnd) {
    return d128_fma_rnd_ctxnull(x, y, a, rnd, NULL);
}

D128 d128_fma_ctx(D128 x, D128 y, D128 a, Context *ctx) {
    return d128_fma_rnd_ctxnull(x, y, a, ctx->round, ctx);
}

static D128 fmaSlow_rnd_ctxnull(D128 x, D128 y, D128 a, U256 prod, Round rounding, Context *ctxnull) {
    if (d128_isNAN(x) || d128_isNAN(y) || d128_isNAN(a)) {
        return fmaNanOperand_ctxnull(x, y, a, ctxnull);
    }
    // a is INF (and not NaN). Result is a unless 0*INF or opposite-signed INF.
    if (d128_isINF(a)) {
        if ((d128_isZER(x) && d128_isINF(y)) || (d128_isINF(x) && d128_isZER(y))) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_MUL_ZERO_BY_INFINITY, D128_QNAN0);
        }
        if (d128_isINF(x) || d128_isINF(y)) {
            bool prodSign = d128_signFlag(x) != d128_signFlag(y);
            if (prodSign != d128_signFlag(a)) {
                return ctxSignalInvalidOperation_ctxnull(
                    ctxnull, INVALID_CAUSE_MAGNITUDE_SUBTRACTION_OF_INFINITIES, D128_QNAN0);
            }
        }
        return a;
    }
    // a is FIN past this point.
    if ((d128_isZER(x) && d128_isINF(y)) || (d128_isINF(x) && d128_isZER(y))) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_MUL_ZERO_BY_INFINITY, D128_QNAN0);
    }
    if (d128_isZER(x) || d128_isZER(y)) {
        return fmaZeroProd_ctxnull(x, y, a, rounding, ctxnull);
    }
    if (d128_isINF(x) || d128_isINF(y)) {
        bool prodSign = d128_signFlag(x) != d128_signFlag(y);
        return fmaInfProdCtx(prodSign, a);
    }
    // x, y both FNZ; a is FIN.
    bool prodSign = d128_signFlag(x) != d128_signFlag(y);
    int prodQ = (int)d128_qExp(x) + (int)d128_qExp(y);
    if (d128_isZER(a)) {
        return fmaFnzFnzZer_ctxnull(prodSign, prodQ, prod, a, rounding, ctxnull);
    }
    bool zeroSign = rounding == ROUND_TOWARD_NEGATIVE;
    U128 aCoeff128 = d128_u128(a);
    U256 aCoeff = {.dw0 = aCoeff128.dw0, .dw1 = aCoeff128.dw1, .dw2 = 0, .dw3 = 0};
    return addWideAndFinalize_rnd_ctxnull(prodSign, prodQ, prod, d128_signFlag(a),
                                      (int)d128_qExp(a), aCoeff, zeroSign, rounding, ctxnull);
}

// NaN propagation across three operands. sNaN priority: if any operand is
// sNaN, signal invalid-op and pick an sNaN to quiet; otherwise pick the
// first qNaN in (x, y, a) order. IEEE 754 also requires invalid-op to be
// raised if the product would have been 0*INF, even when a NaN is being
// propagated.
static D128 fmaNanOperand_ctxnull(D128 x, D128 y, D128 a, Context *ctxnull) {
    bool hasSNAN = d128_isSNAN(x) || d128_isSNAN(y) || d128_isSNAN(a);

    D128 pickedNaN;
    if (hasSNAN) {
        if (d128_isSNAN(x)) { pickedNaN = x; }
        else if (d128_isSNAN(y)) { pickedNaN = y; }
        else { pickedNaN = a; }
    } else {
        if (d128_isNAN(x)) { pickedNaN = x; }
        else if (d128_isNAN(y)) { pickedNaN = y; }
        else { pickedNaN = a; }
    }

    D128 quieted = d128_quieted(pickedNaN);

    if (hasSNAN) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_SNAN_OPERAND, quieted);
    }
    // No sNaN: if the NaN is only a AND the product is 0*INF, still signal.
    bool aIsTheOnlyNaN = !d128_isNAN(x) && !d128_isNAN(y) && d128_isNAN(a);
    if (aIsTheOnlyNaN) {
        if ((d128_isZER(x) && d128_isINF(y)) || (d128_isINF(x) && d128_isZER(y))) {
            return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_MUL_ZERO_BY_INFINITY, quieted);
        }
    }
    return quieted;
}

// Product is zero (x or y is ZER, both finite). a is FIN. Determine the
// signed-zero or scaled-FNZ result per IEEE 754.
static D128 fmaZeroProd_ctxnull(D128 x, D128 y, D128 a, Round rounding, Context *ctxnull) {
    (void)ctxnull;
    bool prodSign = d128_signFlag(x) != d128_signFlag(y);
    int prodQ = (int)d128_qExp(x) + (int)d128_qExp(y);

    if (d128_isZER(a)) {
        bool fmaSign;
        if (prodSign == d128_signFlag(a)) {
            fmaSign = prodSign;
        } else {
            fmaSign = rounding == ROUND_TOWARD_NEGATIVE;
        }
        return d128_zero(fmaSign, imin(prodQ, (int)d128_qExp(a)));
    }
    if (prodQ < (int)d128_qExp(a)) {
        return preferMinimumQExp_exact(a, prodQ);
    }
    return a;
}

// Product is infinite. a is FIN. The product dominates; result is the
// signed infinity.
static D128 fmaInfProdCtx(bool infSign, D128 a) {
    verify("", !d128_isNAN(a) && d128_isFIN(a));
    return d128_infinity(infSign);
}

// FNZ * FNZ + (signed zero). Result equals the product with preferred-
// exponent rule: result qExp = min(prodQ, aQ) when achievable.
static D128 fmaFnzFnzZer_ctxnull(bool prodSign, int prodQ, U256 prod, D128 a, Round rounding,
                             Context *ctxnull) {
    // Round the product first (handles out-of-range exponent + > 34 digits); if
    // it stays FNZ, apply the preferred-exponent rule against a.
    D128 productD128 = finalize_256_ctxnull(prodSign, prodQ, prod, RESIDUE_EXACT, rounding, ctxnull);
    if (d128_isFIN(productD128) && !d128_isZER(productD128)) {
        return preferMinimumQExp_exact(productD128, d128_qExp(a));
    }
    return productD128;
}

// FMA_EXACT_ALIGN_DIGITS is how far the larger-exponent operand may be scaled up so
// that alignment is exact. If scaling m by the whole exponent gap keeps it within
// this many digits, m is scaled all the way, nothing is shifted off n, and
// finalize_256 does the one and only divide. Any bound up to 76 is correct (both
// aligned operands are then below 10^76, so their sum is below 2*10^76 < 2^256);
// 69 covers the product's 68 digits plus one, and measured the same as 71.
// Past it, m is scaled only toward the 34-digit result precision and n is shifted
// right with a residue, which keeps the far-addend case on finalize's 128-bit path.
static const int FMA_EXACT_ALIGN_DIGITS = 69;

static D128 addWideAndFinalize_rnd_ctxnull(bool prodSign, int prodQ, U256 prodCoeff, bool aSign,
                                       int aQ, U256 aCoeff, bool zeroSign, Round rounding,
                                       Context *ctxnull) {
    // m = side with larger qExp.
    bool mSign, nSign;
    int mQ, nQ;
    U256 mCoeff, nCoeff;
    if (prodQ >= aQ) {
        mSign = prodSign; mQ = prodQ; mCoeff = prodCoeff;
        nSign = aSign; nQ = aQ; nCoeff = aCoeff;
    } else {
        mSign = aSign; mQ = aQ; mCoeff = aCoeff;
        nSign = prodSign; nQ = prodQ; nCoeff = prodCoeff;
    }

    if (mSign == nSign) {
        return addWideAndFinalizeLikeSign_rnd_ctxnull(mSign, mQ, mCoeff, nQ, nCoeff, rounding, ctxnull);
    }
    return addWideAndFinalizeUnlikeSign_rnd_ctxnull(mSign, mQ, mCoeff, nSign, nQ, nCoeff, zeroSign,
                                                rounding, ctxnull);
}

// Like-sign path. Result magnitude is |m| + |n| >= |m|.
// shiftLeft cap = max(0, targetDigits - m.digitLen()). Truncated bits of n
// are at most half an ULP at qAlign, absorbed by residue.
static D128 addWideAndFinalizeLikeSign_rnd_ctxnull(bool sign, int mQ, U256 mCoeff, int nQ,
                                               U256 nCoeff, Round rounding, Context *ctxnull) {
    int qDelta = mQ - nQ;
    verify("", qDelta >= 0);

    int mDigitLen = digitLen_int_256(mCoeff.dw0, mCoeff.dw1, mCoeff.dw2, mCoeff.dw3);
    int shiftLeft = qDelta;
    if (qDelta > FMA_EXACT_ALIGN_DIGITS - mDigitLen) {
        shiftLeft = imin(qDelta, imax(0, 34 - mDigitLen));
    }

    U256 mAligned = (shiftLeft == 0)
                        ? mCoeff
                        : mulPow10_256_256(mCoeff.dw0, mCoeff.dw1, mCoeff.dw2, mCoeff.dw3, shiftLeft);
    int qAlign = mQ - shiftLeft;
    int gap = qAlign - nQ;
    verify("", gap >= 0);

    Quot256Residue qr = div_256_pow10_checked_q256res(nCoeff, gap);
    U256 nAligned = {.dw0 = qr.quotDw0, .dw1 = qr.quotDw1, .dw2 = qr.quotDw2, .dw3 = qr.quotDw3};
    Residue residue = qr.residue;
    U256 coeffSum = add_256_256x256(mAligned.dw0, mAligned.dw1, mAligned.dw2, mAligned.dw3,
                                    nAligned.dw0, nAligned.dw1, nAligned.dw2, nAligned.dw3);
    return finalize_256_ctxnull(sign, qAlign, coeffSum, residue, rounding, ctxnull);
}

static D128 addWideAndFinalizeUnlikeSign_rnd_ctxnull(bool mSign, int mQ, U256 mCoeff, bool nSign,
                                                 int nQ, U256 nCoeff, bool zeroSign,
                                                 Round rounding, Context *ctxnull) {
    int qDelta = mQ - nQ;
    verify("", qDelta >= 0);

    int mDigitLen = digitLen_int_256(mCoeff.dw0, mCoeff.dw1, mCoeff.dw2, mCoeff.dw3);
    int shiftLeft = qDelta;
    if (qDelta > FMA_EXACT_ALIGN_DIGITS - mDigitLen) {
        int nDigitLen = digitLen_int_256(nCoeff.dw0, nCoeff.dw1, nCoeff.dw2, nCoeff.dw3);
        int maxCancellation = imin(mDigitLen, nDigitLen);
        int guardDigit = 1;
        shiftLeft = imin(qDelta, imax(0, 34 + maxCancellation + guardDigit - mDigitLen));
    }

    U256 mAligned = (shiftLeft == 0)
                        ? mCoeff
                        : mulPow10_256_256(mCoeff.dw0, mCoeff.dw1, mCoeff.dw2, mCoeff.dw3, shiftLeft);
    int qAlign = mQ - shiftLeft;
    int gap = qAlign - nQ;
    verify("", gap >= 0);

    Quot256Residue qr = div_256_pow10_checked_q256res(nCoeff, gap);
    U256 nAligned = {.dw0 = qr.quotDw0, .dw1 = qr.quotDw1, .dw2 = qr.quotDw2, .dw3 = qr.quotDw3};
    Residue residue = qr.residue;

    Diff256Swap ds = subAbs_d256swap_256x256(mAligned.dw0, mAligned.dw1, mAligned.dw2, mAligned.dw3,
                                             nAligned.dw0, nAligned.dw1, nAligned.dw2, nAligned.dw3);
    U256 diff = {.dw0 = ds.diffDw0, .dw1 = ds.diffDw1, .dw2 = ds.diffDw2, .dw3 = ds.diffDw3};
    if (u256IsZero(diff) && residue == RESIDUE_EXACT) {
        return d128_zero(zeroSign, qAlign);
    }
    if (ds.swap) {
        // |n| > |m|. Result takes n's sign; m is exact, no inversion.
        return finalize_256_ctxnull(nSign, qAlign, diff, residue, rounding, ctxnull);
    }
    // |m| >= |n|. Result takes m's sign; n's residue inverts.
    if (residue == RESIDUE_EXACT) {
        return finalize_256_ctxnull(mSign, qAlign, diff, RESIDUE_EXACT, rounding, ctxnull);
    }
    U256 diffMinus1 = sub_256_256x256(diff.dw0, diff.dw1, diff.dw2, diff.dw3, 1, 0, 0, 0);
    return finalize_256_ctxnull(mSign, qAlign, diffMinus1, residueSubtractionInverse(residue),
                            rounding, ctxnull);
}
