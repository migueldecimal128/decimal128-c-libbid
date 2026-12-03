// SPDX-License-Identifier: MIT
#include "D128ArithMul.h"

#include <stddef.h> // NULL

#include "Finalize.h"  // finalize_256_ctxnull
#include "FinalizeTte.h" // digitLen_u256 (and recip10_128_m/s via PrimitiveTables.h)
#include "Native128.h"   // umulFull_64_64x64, addCarry64, subBorrow64
#include "PrimitiveTables.h" // pow10_128_dw0/dw1
#include "Tier0.h"     // ushr_64_64
#include "U256Mul.h"   // mul_256_128x128
#include "Verify.h"
#include "Round05Up.h"

// Slow entry: the wide 128*128->256 product (with its own fits-in-112
// early-out before finalize), plus the zero and non-finite cases. Kept out of
// line so the fast entry stays small; square's fast entry also tail-calls
// it.
PRIM_NOINLINE D128 d128_multiply_slow_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    // Declared in D128ArithMul.h; the fast entry, the _tte/_rnd/_ctx wrappers and the
    // square fast entry are static inline there.
    int64_t xHi49 = d128_hi49(x);
    int64_t yHi49 = d128_hi49(y);
    U256 prod = mul_256_128x128(x.ubdLo64, xHi49, y.ubdLo64, yHi49);
    int64_t hi49Sum = xHi49 + yHi49;
    int prodQExp = d128_qExp(x) + d128_qExp(y);
    bool prodSignFlag = d128_signFlag(x) != d128_signFlag(y);
    if (ushr_64_64(hi49Sum, 48) == 0 && prodQExp >= -6176 && prodQExp <= 6111
        && ((prod.dw3 | prod.dw2) == 0 && ushr_64_64(prod.dw1, 48) == 0)) {
        // Secondary fast return: coefficients too wide for the 64x64 guard, but
        // the full product still fits in 112 bits canonical -> skip finalize.
        U128 lo = {.dw0 = prod.dw0, .dw1 = prod.dw1};
        return d128_fromSignQExpCoeff(prodSignFlag, prodQExp, lo);
    }
    if (bothFinite(x, y)) {
        // Reuse the product computed above (no recompute) and round.
        return finalize_256_ctxnull(prodSignFlag, prodQExp, prod, RESIDUE_EXACT, rounding, ctxnull);
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    verify("", d128_isINF(x) || d128_isINF(y));
    if ((d128_isINF(x) && d128_isZER(y)) || (d128_isINF(y) && d128_isZER(x))) {
        return ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_MUL_ZERO_BY_INFINITY, D128_QNAN0);
    }
    return d128_infinity(prodSignFlag);
}

// d128_multiply_slow_tte is the ties-to-even multiply without a context past the
// compact product (d128_multiply_tte, D128ArithMul.h), in one frame: the 128x128
// product and its rounding. The general rounding (finalize_256_ctxnull: a digit
// count, a reciprocal division that classifies the discarded digits as a residue,
// then roundAndPack) serves every rounding mode and the context flags; ties to even
// without a context needs neither. Half of the divisor is added first, so the
// rounded quotient is the truncated one, and a tie is exactly a zero remainder,
// whose quotient is made even. Anything that is not a plain finite result in range
// (a special operand, an exponent that overflows or reaches the subnormal range)
// goes to d128_multiply_slow_rnd_ctxnull, which gives the same value there and
// handles those. GoUbdKernelGapWorkOrder.md L1.
PRIM_NOINLINE D128 d128_multiply_slow_tte(D128 x, D128 y, Context *ctxnull) {
    int prodQExp = d128_qExp(x) + d128_qExp(y);
    if (!bothFinite(x, y)) {
        return d128_multiply_slow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
    }
    int64_t signBit = (x.ubdHi64 ^ y.ubdHi64) & (INT64_C(1) << 49); // the product's sign, at bit 49
    int qExp = prodQExp;                                             // the product's exponent

    // The product, four words.
    uint64_t x0 = (uint64_t)x.ubdLo64, x1 = (uint64_t)d128_hi49(x);
    uint64_t y0 = (uint64_t)y.ubdLo64, y1 = (uint64_t)d128_hi49(y);
    uint64_t g00, g01, g10, g11;
    uint64_t p0 = umulFull_64_64x64(x0, y0, &g00);
    uint64_t f01 = umulFull_64_64x64(x0, y1, &g01);
    uint64_t f10 = umulFull_64_64x64(x1, y0, &g10);
    uint64_t f11 = umulFull_64_64x64(x1, y1, &g11);
    uint64_t p1, p2, p3;
    uint64_t k1 = addCarry64(0, g00, f01, &p1);
    uint64_t k2 = addCarry64(0, p1, f10, &p1);
    k1 = addCarry64(k1, g01, g10, &p2);
    k2 = addCarry64(k2, p2, f11, &p2);
    p3 = g11 + k1 + k2;

    // The digits of p, by the bit length and a borrow compare.
    int j = digitLen_u256(p0, p1, p2, p3) - 34;
    if (j <= 0) {
        // Fewer than 35 digits: exact.
        if ((qExp < -6176) || (qExp > 6111)) {
            return d128_multiply_slow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
        }
        return d128_make((int64_t)p0, (int64_t)((uint64_t)(int64_t)qExp << 50) | signBit | (int64_t)p1);
    }
    if (qExp + j < -6176) {
        // The subnormal range removes more digits than the precision does.
        return d128_multiply_slow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
    }

    // Biased by half of d = 10^j.
    uint64_t d0 = (uint64_t)pow10_128_dw0(j), d1 = (uint64_t)pow10_128_dw1(j);
    uint64_t c = addCarry64(0, p0, (d0 >> 1) | (d1 << 63), &p0);
    c = addCarry64(c, p1, d1 >> 1, &p1);
    c = addCarry64(c, p2, 0, &p2);
    p3 += c;

    // a = floor(p / 2^s), below 2^127.
    unsigned s = (unsigned)recip10_128_s(j & 63);
    uint64_t u0 = p0, u1 = p1, u2 = p2;
    if (s >= 64) {
        u0 = p1;
        u1 = p2;
        u2 = p3;
    }
    unsigned sh = s & 63;
    // Go's shift by 64 gives 0; C's is undefined, so a zero shift keeps the word.
    uint64_t a0 = (u0 >> sh) | ((sh != 0) ? u1 << (64 - sh) : 0);
    uint64_t a1 = (u1 >> sh) | ((sh != 0) ? u2 << (64 - sh) : 0);

    // qe = floor(a * m / 2^128).
    uint64_t m0 = recip10_128_m((j << 1) & 127);
    uint64_t m1 = recip10_128_m(((j << 1) | 1) & 127);
    uint64_t h00, h01, h10, h11, mid, z;
    umulFull_64_64x64(a0, m0, &h00);
    uint64_t l01 = umulFull_64_64x64(a0, m1, &h01);
    uint64_t l10 = umulFull_64_64x64(a1, m0, &h10);
    uint64_t l11 = umulFull_64_64x64(a1, m1, &h11);
    uint64_t c1 = addCarry64(0, h00, l01, &mid);
    uint64_t c2 = addCarry64(0, mid, l10, &z);
    uint64_t q0, q1;
    c1 = addCarry64(c1, h01, h10, &q0);
    c2 = addCarry64(c2, q0, l11, &q0);
    q1 = h11 + c1 + c2;

    // r = p - qe * d, exact in 128 bits; one correction when r >= d.
    uint64_t rh, rl;
    rl = umulFull_64_64x64(q0, d0, &rh);
    rh += q0 * d1 + q1 * d0;
    c = subBorrow64(0, p0, rl, &rl);
    subBorrow64(c, p1, rh, &rh);
    uint64_t lt = subBorrow64(0, rl, d0, &z);
    lt = subBorrow64(lt, rh, d1, &z);
    uint64_t ge = lt ^ 1; // 1 when r >= d
    c = addCarry64(0, q0, ge, &q0);
    q1 += c;
    c = subBorrow64(0, rl, d0 & (0 - ge), &rl);
    subBorrow64(c, rh, d1 & (0 - ge), &rh);
    if ((rl | rh) == 0) {
        q0 &= ~(uint64_t)1; // a tie: the even neighbour
    }

    int exp = qExp + j;
    if ((q0 == (uint64_t)pow10_128_dw0(34)) && (q1 == (uint64_t)pow10_128_dw1(34))) {
        // Rounded up to 10^34: one digit too many.
        q0 = (uint64_t)pow10_128_dw0(33);
        q1 = (uint64_t)pow10_128_dw1(33);
        exp = exp + 1;
    }
    if (exp > 6111) {
        return d128_multiply_slow_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, ctxnull);
    }
    if (ctxnull != NULL && ((rl != ((d0 >> 1) | (d1 << 63))) || (rh != (d1 >> 1)))) { flags_set(ctxnull->flags, EXC754_INEXACT); }
    return d128_make((int64_t)q0, (int64_t)((uint64_t)(int64_t)exp << 50) | signBit | (int64_t)q1);
}

PRIM_NOINLINE D128 d128_multiply05Up_ctxnull(D128 x, D128 y, Context *ctxnull) {
    Flags local = flags_make();
    Context tz = context_make(ROUND_TOWARD_ZERO, &local);
    D128 t = d128_multiply_slow_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
    return round05Up_finish_ctxnull(t, &local, ctxnull);
}
