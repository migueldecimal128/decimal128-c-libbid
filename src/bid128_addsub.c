// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Add and subtract: fast kernels for ties-to-even. The other rounding modes, and what the
// kernels do not take, are in bid_arith.c. The kernels are decimal128-c's (AddSubTte.h),
// with the fields where BID has them.

#include <stdbool.h>
#include <stdint.h>

#include "bid_arith.h"

static BID_UINT128 addRest(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
static BID_UINT128 subRest(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

// Coefficients of one word, and exponents at most 19 apart: always exact. isSub is a
// constant in both callers, and flips y's sign.
PRIM_ALWAYS_INLINE BID_UINT128 addSubWords(BID_UINT128 x, BID_UINT128 y, bool isSub, _IDEC_flags *pfpsf) {
    int64_t xh = (int64_t)x.w[BID_HIGH_128W];
    int64_t yh = (isSub) ? ((int64_t)y.w[BID_HIGH_128W] ^ BID_SIGN) : (int64_t)y.w[BID_HIGH_128W];
    uint64_t z;
    // One exponent and one sign with one-word coefficients (the sum and its carry)
    // is taken by the inline entry (d128_add_tte, d128_subtract_tte) before this.
    if (((((uint64_t)xh | (uint64_t)yh) << 15) | bid_special((uint64_t)xh) | bid_special((uint64_t)yh)) == 0) {
        // Both coefficients one word (which excludes the specials).
        if (((xh ^ yh) & BID_EXP_MASK) == 0) {
            // One exponent, opposite signs: the difference that did not borrow,
            // chosen by a select (either way about half the time). An exact zero
            // is +0.
            uint64_t d;
            uint64_t bw = subBorrow64(0, (uint64_t)x.w[BID_LOW_128W], (uint64_t)y.w[BID_LOW_128W], &d);
            if (bw != 0) {
                d = (uint64_t)y.w[BID_LOW_128W] - (uint64_t)x.w[BID_LOW_128W];
            }
            int64_t sign = (xh ^ (int64_t)(bw << 63)) & BID_SIGN;
            if (d == 0) {
                sign = 0;
            }
            return bid_make((int64_t)d, (xh & ~BID_SIGN) | sign);
        }
        // a has the larger exponent (the high words order by it), b the other,
        // whose exponent is the result's. Which one it is goes with the kind of
        // data, so it is a branch.
        uint64_t al = (uint64_t)x.w[BID_LOW_128W], bl = (uint64_t)y.w[BID_LOW_128W];
        int64_t ah = xh, bh = yh;
        if ((xh & ~BID_SIGN) < (yh & ~BID_SIGN)) {
            al = (uint64_t)y.w[BID_LOW_128W];
            bl = (uint64_t)x.w[BID_LOW_128W];
            ah = yh;
            bh = xh;
        }
        uint64_t gap = (uint64_t)(((ah & BID_EXP_MASK) >> 49) - ((bh & BID_EXP_MASK) >> 49));
        if (gap <= 19) {
            uint64_t hi;
            uint64_t lo = umulFull_64_64x64(al, (uint64_t)pow10_128_dw0((int)gap), &hi);
            int64_t sign = ah & BID_SIGN;
            if (((ah ^ bh) & BID_SIGN) == 0) {
                uint64_t c = addCarry64(0, lo, bl, &lo);
                hi += c;
            } else {
                // a * 10^gap - b is negative only when a * 10^gap is below 2^64:
                // then b's magnitude, the larger, less it, by a select.
                uint64_t d;
                uint64_t b = subBorrow64(0, lo, bl, &d);
                uint64_t bw = subBorrow64(b, hi, 0, &hi);
                lo = d;
                if (bw != 0) {
                    lo = 0 - d;
                    hi = 0;
                    sign = sign ^ BID_SIGN;
                }
                if ((hi | lo) == 0) {
                    sign = 0; // an exact cancellation: +0
                }
            }
            // Below 10^34: the borrow of the subtraction.
            uint64_t bw = subBorrow64(0, lo, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, hi, (uint64_t)pow10_128_dw1(34), &z);
            if (bw != 0) {
                return bid_make((int64_t)lo, (bh & BID_EXP_MASK) | sign | (int64_t)hi);
            }
        }
    }
    return (isSub) ? subRest(x, y, pfpsf) : addRest(x, y, pfpsf);
}

// Everything else that rounds ties to even. It raises inexact from the remainder of the
// biased division, which is half of the divisor exactly when nothing was lost.
PRIM_ALWAYS_INLINE BID_UINT128 addSubRest(BID_UINT128 x, BID_UINT128 y, bool isSub, _IDEC_flags *pfpsf) {
    int64_t xh = (int64_t)x.w[BID_HIGH_128W];
    int64_t yh = (isSub) ? ((int64_t)y.w[BID_HIGH_128W] ^ BID_SIGN) : (int64_t)y.w[BID_HIGH_128W];
    uint64_t z;
    if (!bid_admit(x) || !bid_admit(y)) {
        goto slow;
    }
    {
        // Coefficients of up to two words, exponents close enough that the one
        // with the larger exponent, scaled to the other's, still has at most 34
        // digits: the sum or difference is exact at the smaller exponent, the
        // preferred one, unless it reaches 10^34.
        if ((((uint64_t)xh ^ (uint64_t)yh) >> 49) == 0) {
            // One exponent and one sign: the two-word sum, exact below 10^34.
            uint64_t lo;
            uint64_t c = addCarry64(0, (uint64_t)x.w[BID_LOW_128W], (uint64_t)y.w[BID_LOW_128W], &lo);
            uint64_t hi = ((uint64_t)xh & BID_HI49) + ((uint64_t)yh & BID_HI49) + c;
            uint64_t bw = subBorrow64(0, lo, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, hi, (uint64_t)pow10_128_dw1(34), &z);
            if (bw != 0) {
                return bid_make((int64_t)lo, (xh & ~(int64_t)BID_HI49) | (int64_t)hi);
            }
        } else if (((xh ^ yh) & BID_EXP_MASK) == 0) {
            // One exponent, opposite signs: the two-word difference that did not
            // borrow, chosen by selects. Its magnitude is at most the larger
            // operand's, below 10^34, so it is exact: no digit count and no 10^34
            // check. An exact zero is +0.
            uint64_t lo, hi, nlo, nhi;
            uint64_t b = subBorrow64(0, (uint64_t)x.w[BID_LOW_128W], (uint64_t)y.w[BID_LOW_128W], &lo);
            uint64_t bw = subBorrow64(b, (uint64_t)xh & BID_HI49, (uint64_t)yh & BID_HI49, &hi);
            uint64_t m = 0 - bw; // all ones when y's magnitude was the larger
            uint64_t nb = subBorrow64(0, 0, lo, &nlo);
            subBorrow64(nb, 0, hi, &nhi);
            lo = (lo & ~m) | (nlo & m);
            hi = (hi & ~m) | (nhi & m);
            int64_t sign = (xh ^ (int64_t)(bw << 63)) & BID_SIGN;
            if ((hi | lo) == 0) {
                sign = 0; // an exact cancellation: +0
            }
            return bid_make((int64_t)lo, (xh & BID_EXP_MASK) | sign | (int64_t)hi);
        }
        uint64_t al = (uint64_t)x.w[BID_LOW_128W], bl = (uint64_t)y.w[BID_LOW_128W];
        int64_t ah = xh, bh = yh;
        if ((xh & ~BID_SIGN) < (yh & ~BID_SIGN)) {
            al = (uint64_t)y.w[BID_LOW_128W];
            bl = (uint64_t)x.w[BID_LOW_128W];
            ah = yh;
            bh = xh;
        }
        uint64_t a1 = (uint64_t)ah & BID_HI49, b1 = (uint64_t)bh & BID_HI49;
        int gap = (int)(((ah & BID_EXP_MASK) >> 49) - ((bh & BID_EXP_MASK) >> 49));
        int da = 0; // a's digits; a gap of 0 always fits, so it is not counted then
        if (gap != 0) {
            da = digitLen_u128(al, a1);
        }
        if (gap <= 34 - da) {
            uint64_t t0 = (uint64_t)pow10_128_dw0(gap), t1 = (uint64_t)pow10_128_dw1(gap);
            uint64_t hi;
            uint64_t lo = umulFull_64_64x64(al, t0, &hi);
            hi += al * t1 + a1 * t0;
            int64_t sign = ah & BID_SIGN;
            if (((ah ^ bh) & BID_SIGN) == 0) {
                uint64_t c = addCarry64(0, lo, bl, &lo);
                addCarry64(c, hi, b1, &hi);
            } else {
                uint64_t b = subBorrow64(0, lo, bl, &lo);
                b = subBorrow64(b, hi, b1, &hi);
                // A borrow means b's magnitude was the larger: the negation and b's
                // sign, by selects (the borrow goes either way on aligned data).
                uint64_t nl, nh;
                uint64_t nb = subBorrow64(0, 0, lo, &nl);
                subBorrow64(nb, 0, hi, &nh);
                lo = (b != 0) ? nl : lo;
                hi = (b != 0) ? nh : hi;
                sign = sign ^ (int64_t)(b << 63);
                if ((hi | lo) == 0) {
                    sign = 0; // an exact cancellation: +0
                }
            }
            uint64_t bw = subBorrow64(0, lo, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, hi, (uint64_t)pow10_128_dw1(34), &z);
            if (bw != 0) {
                return bid_make((int64_t)lo, (bh & BID_EXP_MASK) | sign | (int64_t)hi);
            }
        } else if (da != 0) {
            // The result rounds. a is scaled to 34
            // digits, p = a * 10^m, and the result is p + or - b / 10^d at the
            // exponent exp = bExp + d. b / 10^d is rounded half up by adding half of
            // 10^d first: q, and the remainder rb of b + half, which is 0 exactly at
            // a tie. A far b is below half a unit: q = 0 and it only says the result
            // is inexact.
            int m = 34 - da;
            int d = gap - m;
            int exp = (int)((bh & BID_EXP_MASK) >> 49) + d;
            uint64_t t0 = (uint64_t)pow10_128_dw0(m), t1 = (uint64_t)pow10_128_dw1(m);
            uint64_t sh;
            uint64_t sl = umulFull_64_64x64(al, t0, &sh);
            sh += al * t1 + a1 * t0;
            uint64_t q0 = 0, q1 = 0, rb0 = 1, rb1 = 0, h0 = 0, h1 = 0, c;
            // b < 2^bits. Far when 2^bits is at most half of 10^d, so b / 10^d rounds to 0; always
            // so past d = 34. (d * 217706) >> 16 is log2(10^d), rounded down.
            uint64_t top = (b1 != 0) ? b1 : (bl | 1);
            int64_t bits = ((b1 != 0) ? 128 : 64) - __builtin_clzll(top);
            bool far = bits < (((int64_t)d * 217706) >> 16);
            if (!far) {
                uint64_t d0 = (uint64_t)pow10_128_dw0(d), d1 = (uint64_t)pow10_128_dw1(d);
                h0 = (d0 >> 1) | (d1 << 63);
                h1 = d1 >> 1;
                uint64_t tl, th;
                c = addCarry64(0, bl, h0, &tl);
                addCarry64(c, b1, h1, &th);
                // (th:tl) / 10^d by the reciprocal (FinalizeTte.h).
                divRemPow10_recip128(tl, th, d, &q0, &q1, &rb0, &rb1);
            }
            bool tie = ((rb0 | rb1) == 0);
            bool inexact = (far) ? ((bl | b1) != 0) : ((rb0 != h0) || (rb1 != h1));
            int64_t sign = ah & BID_SIGN; // p is the larger magnitude
            if (((ah ^ bh) & BID_SIGN) == 0) {
                c = addCarry64(0, sl, q0, &sl);
                sh += q1 + c;
                uint64_t bw = subBorrow64(0, sl, (uint64_t)pow10_128_dw0(34), &z);
                bw = subBorrow64(bw, sh, (uint64_t)pow10_128_dw1(34), &z);
                if (bw == 0) {
                    // 35 digits: round once more, at exp + 1, from the truncated
                    // sum (less the unit q's rounding added) and whether anything
                    // below it is nonzero.
                    uint64_t lt = subBorrow64(0, rb0, h0, &z);
                    lt = subBorrow64(lt, rb1, h1, &z);
                    if ((d <= 34) && (lt != 0)) {
                        c = subBorrow64(0, sl, 1, &sl);
                        sh -= c;
                    }
                    bool sticky = (d > 34) || (rb0 != h0) || (rb1 != h1);
                    uint64_t u, u1;
                    divRemPow10_recip128(sl, sh, 1, &sl, &sh, &u, &u1);
                    inexact = sticky || (u != 0);
                    if ((u > 5) || ((u == 5) && (sticky || ((sl & 1) != 0)))) {
                        c = addCarry64(0, sl, 1, &sl);
                        sh += c;
                    }
                    exp = exp + 1;
                } else if (tie) {
                    sl &= ~(uint64_t)1; // a tie: the even neighbour
                }
            } else {
                c = subBorrow64(0, sl, q0, &sl);
                sh -= q1 + c;
                if (tie) {
                    // p - b / 10^d lies halfway between s and s + 1: the even one.
                    c = addCarry64(0, sl, sl & 1, &sl);
                    sh += c;
                }
                uint64_t bw = subBorrow64(0, (uint64_t)pow10_128_dw0(33), sl, &z);
                bw = subBorrow64(bw, (uint64_t)pow10_128_dw1(33), sh, &z);
                if (bw == 0) {
                    // At most 10^33: a digit was lost to the scale. For d up to 4
                    // the exact difference at bExp still fits two words; it is
                    // rounded to 34 digits from there.
                    if (d > 4) {
                        goto slow;
                    }
                    uint64_t g0 = (uint64_t)pow10_128_dw0(gap), g1 = (uint64_t)pow10_128_dw1(gap);
                    sl = umulFull_64_64x64(al, g0, &sh);
                    sh += al * g1 + a1 * g0;
                    c = subBorrow64(0, sl, bl, &sl);
                    subBorrow64(c, sh, b1, &sh);
                    exp = (int)((bh & BID_EXP_MASK) >> 49);
                    inexact = false;
                    int j = digitLen_u128(sl, sh) - 34;
                    if (j > 0) {
                        uint64_t j0 = (uint64_t)pow10_128_dw0(j), j1 = (uint64_t)pow10_128_dw1(j);
                        c = addCarry64(0, sl, (j0 >> 1) | (j1 << 63), &sl);
                        sh += (j1 >> 1) + c;
                        uint64_t r0, r1;
                        divRemPow10_recip128(sl, sh, j, &sl, &sh, &r0, &r1);
                        inexact = (r0 != ((j0 >> 1) | (j1 << 63))) || (r1 != (j1 >> 1));
                        if ((r0 | r1) == 0) {
                            sl &= ~(uint64_t)1; // a tie: the even neighbour
                        }
                        exp = exp + j;
                    }
                }
            }
            uint64_t bw = subBorrow64(0, sl, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, sh, (uint64_t)pow10_128_dw1(34), &z);
            if ((bw != 0) && (exp <= 12287)) {
                if (inexact) { *pfpsf |= BID_INEXACT; }
                return bid_make((int64_t)sl, (int64_t)((uint64_t)exp << 49) | sign | (int64_t)sh);
            }
        }
    }
slow:
    return d128bid_addGeneral(x, y, isSub, 0, pfpsf);
}

// The word paths need no saved registers; the rest is out of line so that they pay
// for none.
static PRIM_NOINLINE BID_UINT128 addRest(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return addSubRest(x, y, false, pfpsf);
}

static PRIM_NOINLINE BID_UINT128 subRest(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return addSubRest(x, y, true, pfpsf);
}

static PRIM_NOINLINE BID_UINT128 addWords(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return addSubWords(x, y, false, pfpsf);
}

static PRIM_NOINLINE BID_UINT128 subWords(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return addSubWords(x, y, true, pfpsf);
}

BID_UINT128 d128bid_add(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sub(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// First, in every rounding mode: one sign, one exponent and coefficients of one word
// (for subtract, opposite signs). The sum's carry goes into x's high word.

BID_UINT128 d128bid_add(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t xh = x.w[BID_HIGH_128W];
    if (((xh ^ y.w[BID_HIGH_128W]) | (xh << 15) | bid_special(xh)) == 0) {
        uint64_t lo = x.w[BID_LOW_128W] + y.w[BID_LOW_128W];
        return bid_make((int64_t)lo, (int64_t)(xh + (lo < x.w[BID_LOW_128W])));
    }
    if (rnd_mode == 0) {
        return addWords(x, y, pfpsf);
    }
    return d128bid_addGeneral(x, y, false, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_sub(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    uint64_t xh = x.w[BID_HIGH_128W];
    if (((xh ^ y.w[BID_HIGH_128W] ^ (uint64_t)BID_SIGN) | (xh << 15) | bid_special(xh)) == 0) {
        uint64_t lo = x.w[BID_LOW_128W] + y.w[BID_LOW_128W];
        return bid_make((int64_t)lo, (int64_t)(xh + (lo < x.w[BID_LOW_128W])));
    }
    if (rnd_mode == 0) {
        return subWords(x, y, pfpsf);
    }
    return d128bid_addGeneral(x, y, true, rnd_mode, pfpsf);
}
