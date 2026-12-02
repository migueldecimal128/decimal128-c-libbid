// SPDX-License-Identifier: MIT
#include "D128LogBScaleB.h"

#include "CalcBitLenDigitLen.h" // digitLen_int_128
#include "DivPow10.h"           // div_128_pow10_checked_q128res
#include "Finalize.h"           // finalize_128_ctxnull
#include "MulPow10.h"           // mulPow10_128_128
#include <stddef.h> // NULL

#include "U128Arith.h" // isZero_bool_128, fromLoHi
#include "Round05Up.h"

static int imin(int a, int b) { return (a < b) ? a : b; }
static int imax(int a, int b) { return (a > b) ? a : b; }

D128 d128_logB_ctxnull(D128 x, Context *ctxnull) {
    if (d128_isZER(x)) {
        return ctxSignalDivByZero_ctxnull(ctxnull, true);
    }
    if (d128_isFNZ(x)) {
        return d128_fromInt64(d128_sciExp(x));
    }
    if (d128_isINF(x)) {
        return D128_POS_INFINITY;
    }
    return ctxNanOperand1_ctxnull(ctxnull, x);
}

D128 d128_scaleB_ctxnull(D128 x, int pow10Delta, Context *ctxnull) {
    if (d128_isFIN(x)) {
        int pow10DeltaCapped = imax(imin(pow10Delta, 100000), -100000);
        int qNew = d128_qExp(x) + pow10DeltaCapped;
        Round rounding = (ctxnull != NULL) ? ctxnull->round : ROUND_TIES_TO_EVEN;
        if (rounding == ROUND_05_UP) {
            // Cold route: toward zero, then fix the last digit (Round05Up.h).
            Flags local = flags_make();
            Context tz = context_make(ROUND_TOWARD_ZERO, &local);
            D128 t = finalize_128_ctxnull(d128_signFlag(x), qNew, d128_u128(x), RESIDUE_EXACT,
                                          ROUND_TOWARD_ZERO, &tz);
            return round05Up_finish_ctxnull(t, &local, ctxnull);
        }
        return finalize_128_ctxnull(d128_signFlag(x), qNew, d128_u128(x), RESIDUE_EXACT, rounding,
                                ctxnull);
    }
    if (d128_isINF(x)) {
        return x;
    }
    return ctxNanOperand1_ctxnull(ctxnull, x);
}

bool d128_isSameQuantum(D128 x, D128 other) {
    if (d128_isFIN(x)) {
        return d128_isFIN(other) && d128_qExp(x) == d128_qExp(other);
    }
    if (d128_isINF(x)) {
        return d128_isINF(other);
    }
    return d128_isNAN(other);
}

int64_t d128_quantumInt_ctxnull(D128 x, Context *ctxnull) {
    if (d128_isFIN(x)) {
        return d128_qExp(x);
    }
    (void)ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_QUANTUM_OF_NON_FINITE, x);
    return INT64_MIN;
}

// Returns `x` rescaled to the quantum (encoded exponent) of `y`, per
// IEEE 754-2019 Section 5.3.2 `quantize`.
//
// The numerical value of `x` is rounded -- under `ctx`'s rounding -- to the
// exponent of `y`, keeping the sign of `x`. Moving to a *finer* quantum
// (`qExp(y) < qExp(x)`) appends zeros and is always exact; moving to
// a *coarser* quantum rounds and may signal `inexact`.
//
// | Inputs                          | Result                              |
// |---------------------------------|-------------------------------------|
// | both finite, fits in 34 digits  | value of `x` at `qExp(y)`           |
// | both finite, needs > 34 digits  | NaN, signals `invalidOperation`     |
// | both +/-inf                         | +/-inf with the sign of `x`             |
// | exactly one +/-inf                  | NaN, signals `invalidOperation`     |
// | any NaN                         | propagated NaN (sNaN => invalid)     |
//
// `quantize` never signals `overflow` or `underflow`: the target exponent
// comes from a valid operand, and the coefficient either shrinks (coarser)
// or is checked against precision up front (finer).
//
// `_rnd_ctxnull` is the canonical body (rounding as a value, sink optional);
// the `_tte` / `_rnd` / `_ctx` rungs below forward into it -- the same factoring
// as `d128_divide_*` (D128ArithDiv). `quantize` is the sole rounding op with a
// `_rnd` form; the non-rounding neighbours (scaleB/logB/...) keep bare `_ctxnull`.
D128 d128_quantize_tte(D128 x, D128 y) {
    return d128_quantize_rnd_ctxnull(x, y, ROUND_TIES_TO_EVEN, NULL);
}

D128 d128_quantize_rnd(D128 x, D128 y, Round rnd) {
    return d128_quantize_rnd_ctxnull(x, y, rnd, NULL);
}

D128 d128_quantize_ctx(D128 x, D128 y, Context *ctx) {
    return d128_quantize_rnd_ctxnull(x, y, ctx->round, ctx);
}

D128 d128_quantize_rnd_ctxnull(D128 x, D128 y, Round rounding, Context *ctxnull) {
    if (rounding == ROUND_05_UP) {
        // Cold route: toward zero, then fix the last digit (Round05Up.h).
        Flags local = flags_make();
        Context tz = context_make(ROUND_TOWARD_ZERO, &local);
        D128 t = d128_quantize_rnd_ctxnull(x, y, ROUND_TOWARD_ZERO, &tz);
        return round05Up_finish_ctxnull(t, &local, ctxnull);
    }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        return ctxNanOperand2_ctxnull(ctxnull, x, y);
    }
    bool xInf = d128_isINF(x);
    bool yInf = d128_isINF(y);
    if (xInf || yInf) {
        if (xInf && yInf) {
            return d128_infinity(d128_signFlag(x));
        }
        return ctxSignalInvalidOperation_ctxnull(ctxnull,
                                             INVALID_CAUSE_QUANTIZE_EXACTLY_ONE_OPERAND_IS_INFINITE, D128_QNAN0);
    }

    // Both finite. Result takes x's sign and y's exponent.
    bool sign = d128_signFlag(x);
    int qTarget = d128_qExp(y);
    U128 coeff = d128_u128(x);

    if (isZero_bool_128(coeff.dw0, coeff.dw1)) {
        return d128_zero(sign, qTarget);
    }

    int delta = d128_qExp(x) - qTarget;
    if (delta == 0) {
        return x;
    }
    if (delta > 0) {
        // Finer quantum: append delta zeros (exact unless > 34 digits).
        if (digitLen_int_128(coeff.dw0, coeff.dw1) + delta > 34) {
            return ctxSignalInvalidOperation_ctxnull(
                ctxnull, INVALID_CAUSE_QUANTIZE_RESULT_WOULD_EXCEED_PRECISION, D128_QNAN0);
        }
        U128 scaled = mulPow10_128_128(coeff.dw0, coeff.dw1, delta);
        return finalize_128_ctxnull(sign, qTarget, scaled, RESIDUE_EXACT, rounding, ctxnull);
    }
    // Coarser quantum: drop -delta low digits, rounding via finalize.
    Quot128Residue qr = div_128_pow10_checked_q128res(coeff, -delta);
    U128 reduced = fromLoHi_128_64x64(qr.quotDw0, qr.quotDw1);
    return finalize_128_ctxnull(sign, qTarget, reduced, qr.residue, rounding, ctxnull);
}
