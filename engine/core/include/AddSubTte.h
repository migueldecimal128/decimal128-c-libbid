// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_ADDSUBTTE_H
#define DECIMAL128C_CORE_ADDSUBTTE_H

// The ties-to-even add and subtract without a context past their inline first path
// (GoUbdKernelGapWorkOrder.md L4, L5), in two bodies. addSub_slow_tte, the word
// paths, is force-inlined into d128_add_slow_tte (D128ArithAdd.c) and
// d128_subtract_slow_tte (D128ArithSub.c); addSub_rest_tte, everything past them, into
// d128_add_rest_tte and d128_subtract_rest_tte. Go writes the body twice (its inliner
// stops at cost 80); C shares it. Internal to the core: include only from those two
// files.
//
// With a context (ctxnull not NULL) they also raise inexact, which the remainder of the
// biased division tells: it is half of the divisor exactly when nothing was lost. The
// multiply, divide and FMA kernels do the same.
//
// The word paths take two finite operands with one-word coefficients (their high
// words hold no coefficient bits, which also excludes the specials): one exponent
// (a sum, or a difference chosen by a select), or exponents at most 19 apart. There
// the operand with the larger exponent is scaled by 10^gap, one 64x64 multiply, and
// the other added or subtracted: no magnitude comparison and no digit count. The
// result is at the smaller exponent, the preferred one, so it is exact; one that
// needs 35 digits or more (it would round) goes on. An exact cancellation is +0, as
// rounding ties to even gives.
//
// Everything else is one tail call to d128_add_rest_tte or d128_subtract_rest_tte, a
// frame of its own: the word paths need no callee-saved registers, so the slow
// entries stay frameless leaves and do not pay the general body's register saves
// (DecimalAnnexComparisonWorkOrder.md §3.2). On same-exponent data the word paths
// are most of the slow-path traffic.

#include <stdbool.h>
#include <stdint.h>

#include "Compiler.h"        // PRIM_ALWAYS_INLINE
#include "D128.h"
#include "D128ArithAdd.h"    // d128_add_slow_rnd_ctxnull
#include "D128ArithSub.h"    // d128_subtract_slow_rnd_ctxnull
#include "FinalizeTte.h"     // divRemPow10_recip128, digitLen_u128
#include "Native128.h"       // umulFull_64_64x64, addCarry64, subBorrow64
#include "PrimitiveTables.h" // pow10_128_dw0/dw1

#define ADDSUB_TTE_SIGN (INT64_C(1) << 49)
#define ADDSUB_TTE_HI49 ((UINT64_C(1) << 49) - 1)
#define ADDSUB_TTE_EXP_MASK (~((INT64_C(1) << 50) - 1)) // the qExp field of a high word

// isSub selects subtract: y's sign is flipped (x - y = x + (-y)), and the fallback is
// the subtract slow entry. Both callers pass a constant.
PRIM_ALWAYS_INLINE D128 addSub_slow_tte(D128 x, D128 y, bool isSub, Context *ctxnull) {
    int64_t xh = x.ubdHi64;
    int64_t yh = (isSub) ? (y.ubdHi64 ^ ADDSUB_TTE_SIGN) : y.ubdHi64;
    uint64_t z;
    // One exponent and one sign with one-word coefficients (the sum and its carry)
    // is taken by the inline entry (d128_add_tte, d128_subtract_tte) before this.
    if ((((uint64_t)xh | (uint64_t)yh) << 15) == 0) {
        // Both coefficients one word (which excludes the specials).
        if ((((uint64_t)xh ^ (uint64_t)yh) >> 50) == 0) {
            // One exponent, opposite signs: the difference that did not borrow,
            // chosen by a select (either way about half the time). An exact zero
            // is +0.
            uint64_t d;
            uint64_t bw = subBorrow64(0, (uint64_t)x.ubdLo64, (uint64_t)y.ubdLo64, &d);
            if (bw != 0) {
                d = (uint64_t)y.ubdLo64 - (uint64_t)x.ubdLo64;
            }
            int64_t sign = (xh ^ (int64_t)(bw << 49)) & ADDSUB_TTE_SIGN;
            if (d == 0) {
                sign = 0;
            }
            return d128_make((int64_t)d, (xh & ~ADDSUB_TTE_SIGN) | sign);
        }
        // a has the larger exponent (the high words order by it), b the other,
        // whose exponent is the result's. Which one it is goes with the kind of
        // data, so it is a branch.
        uint64_t al = (uint64_t)x.ubdLo64, bl = (uint64_t)y.ubdLo64;
        int64_t ah = xh, bh = yh;
        if (xh < yh) {
            al = (uint64_t)y.ubdLo64;
            bl = (uint64_t)x.ubdLo64;
            ah = yh;
            bh = xh;
        }
        uint64_t gap = (uint64_t)((ah >> 50) - (bh >> 50));
        if (gap <= 19) {
            uint64_t hi;
            uint64_t lo = umulFull_64_64x64(al, (uint64_t)pow10_128_dw0((int)gap), &hi);
            int64_t sign = ah & ADDSUB_TTE_SIGN;
            if (((ah ^ bh) & ADDSUB_TTE_SIGN) == 0) {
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
                    sign = sign ^ ADDSUB_TTE_SIGN;
                }
                if ((hi | lo) == 0) {
                    sign = 0; // an exact cancellation: +0
                }
            }
            // Below 10^34: the borrow of the subtraction.
            uint64_t bw = subBorrow64(0, lo, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, hi, (uint64_t)pow10_128_dw1(34), &z);
            if (bw != 0) {
                return d128_make((int64_t)lo, (bh & ADDSUB_TTE_EXP_MASK) | sign | (int64_t)hi);
            }
        }
    }
    return (isSub) ? d128_subtract_rest_tte(x, y, ctxnull) : d128_add_rest_tte(x, y, ctxnull);
}

// The ties-to-even add and subtract past the word paths of addSub_slow_tte: one body,
// force-inlined into d128_add_rest_tte and d128_subtract_rest_tte. isSub flips y's
// sign, as there. First coefficients of up to two words at one exponent: the two-word
// sum, or the two-word difference chosen by selects, which cannot reach 10^34. Then
// those whose exponents are close enough that the scaled operand still has at most 34
// digits: the same arithmetic in two words, also exact. Then the rounding case (L5).
// Everything else goes to the general slow entry, which gets y itself: a NaN y never
// reaches the paths here (its high word holds coefficient bits), so subtract's flip of
// y's sign never changes which NaN is returned.
PRIM_ALWAYS_INLINE D128 addSub_rest_tte(D128 x, D128 y, bool isSub, Context *ctxnull) {
    int64_t xh = x.ubdHi64;
    int64_t yh = (isSub) ? (y.ubdHi64 ^ ADDSUB_TTE_SIGN) : y.ubdHi64;
    uint64_t z;
    if (bothFinite(x, y)) {
        // Coefficients of up to two words, exponents close enough that the one
        // with the larger exponent, scaled to the other's, still has at most 34
        // digits: the sum or difference is exact at the smaller exponent, the
        // preferred one, unless it reaches 10^34.
        if ((((uint64_t)xh ^ (uint64_t)yh) >> 49) == 0) {
            // One exponent and one sign: the two-word sum, exact below 10^34.
            uint64_t lo;
            uint64_t c = addCarry64(0, (uint64_t)x.ubdLo64, (uint64_t)y.ubdLo64, &lo);
            uint64_t hi = ((uint64_t)xh & ADDSUB_TTE_HI49) + ((uint64_t)yh & ADDSUB_TTE_HI49) + c;
            uint64_t bw = subBorrow64(0, lo, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, hi, (uint64_t)pow10_128_dw1(34), &z);
            if (bw != 0) {
                return d128_make((int64_t)lo, (xh & ~(int64_t)ADDSUB_TTE_HI49) | (int64_t)hi);
            }
        } else if ((((uint64_t)xh ^ (uint64_t)yh) >> 50) == 0) {
            // One exponent, opposite signs: the two-word difference that did not
            // borrow, chosen by selects. Its magnitude is at most the larger
            // operand's, below 10^34, so it is exact: no digit count and no 10^34
            // check. An exact zero is +0.
            uint64_t lo, hi, nlo, nhi;
            uint64_t b = subBorrow64(0, (uint64_t)x.ubdLo64, (uint64_t)y.ubdLo64, &lo);
            uint64_t bw = subBorrow64(b, (uint64_t)xh & ADDSUB_TTE_HI49, (uint64_t)yh & ADDSUB_TTE_HI49, &hi);
            uint64_t m = 0 - bw; // all ones when y's magnitude was the larger
            uint64_t nb = subBorrow64(0, 0, lo, &nlo);
            subBorrow64(nb, 0, hi, &nhi);
            lo = (lo & ~m) | (nlo & m);
            hi = (hi & ~m) | (nhi & m);
            int64_t sign = (xh ^ (int64_t)(bw << 49)) & ADDSUB_TTE_SIGN;
            if ((hi | lo) == 0) {
                sign = 0; // an exact cancellation: +0
            }
            return d128_make((int64_t)lo, (xh & ADDSUB_TTE_EXP_MASK) | sign | (int64_t)hi);
        }
        uint64_t al = (uint64_t)x.ubdLo64, bl = (uint64_t)y.ubdLo64;
        int64_t ah = xh, bh = yh;
        if (xh < yh) {
            al = (uint64_t)y.ubdLo64;
            bl = (uint64_t)x.ubdLo64;
            ah = yh;
            bh = xh;
        }
        uint64_t a1 = (uint64_t)ah & ADDSUB_TTE_HI49, b1 = (uint64_t)bh & ADDSUB_TTE_HI49;
        int gap = (int)((ah >> 50) - (bh >> 50));
        int da = 0; // a's digits; a gap of 0 always fits, so it is not counted then
        if (gap != 0) {
            da = digitLen_u128(al, a1);
        }
        if (gap <= 34 - da) {
            uint64_t t0 = (uint64_t)pow10_128_dw0(gap), t1 = (uint64_t)pow10_128_dw1(gap);
            uint64_t hi;
            uint64_t lo = umulFull_64_64x64(al, t0, &hi);
            hi += al * t1 + a1 * t0;
            int64_t sign = ah & ADDSUB_TTE_SIGN;
            if (((ah ^ bh) & ADDSUB_TTE_SIGN) == 0) {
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
                sign = sign ^ (int64_t)(b << 49);
                if ((hi | lo) == 0) {
                    sign = 0; // an exact cancellation: +0
                }
            }
            uint64_t bw = subBorrow64(0, lo, (uint64_t)pow10_128_dw0(34), &z);
            bw = subBorrow64(bw, hi, (uint64_t)pow10_128_dw1(34), &z);
            if (bw != 0) {
                return d128_make((int64_t)lo, (bh & ADDSUB_TTE_EXP_MASK) | sign | (int64_t)hi);
            }
        } else if (da != 0) {
            // The result rounds (GoUbdKernelGapWorkOrder.md L5). a is scaled to 34
            // digits, p = a * 10^m, and the result is p + or - b / 10^d at the
            // exponent exp = bExp + d. b / 10^d is rounded half up by adding half of
            // 10^d first: q, and the remainder rb of b + half, which is 0 exactly at
            // a tie. Past d = 34, b is below half a unit: q = 0 and it only says the
            // result is inexact.
            int m = 34 - da;
            int d = gap - m;
            int exp = (int)(bh >> 50) + d;
            uint64_t t0 = (uint64_t)pow10_128_dw0(m), t1 = (uint64_t)pow10_128_dw1(m);
            uint64_t sh;
            uint64_t sl = umulFull_64_64x64(al, t0, &sh);
            sh += al * t1 + a1 * t0;
            uint64_t q0 = 0, q1 = 0, rb0 = 1, rb1 = 0, h0 = 0, h1 = 0, c;
            if (d <= 34) {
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
            bool inexact = (d > 34) ? ((bl | b1) != 0) : ((rb0 != h0) || (rb1 != h1));
            int64_t sign = ah & ADDSUB_TTE_SIGN; // p is the larger magnitude
            if (((ah ^ bh) & ADDSUB_TTE_SIGN) == 0) {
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
                    exp = (int)(bh >> 50);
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
            if ((bw != 0) && (exp <= 6111)) {
                if (ctxnull != NULL && inexact) { flags_set(ctxnull->flags, EXC754_INEXACT); }
                return d128_make((int64_t)sl, (int64_t)((uint64_t)(int64_t)exp << 50) | sign | (int64_t)sh);
            }
        }
    }
slow:
    return (isSub) ? d128_subtract_slow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull)
                   : d128_add_slow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
}

#endif
