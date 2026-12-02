// SPDX-License-Identifier: MIT
#include "D128LogD48.h"

#include "D48AddSub.h"           // d48_add, d48_subtract
#include "D48Compare.h"          // d48_cmpMag
#include "D48Div.h"              // d48_divide
#include "D48Fma.h"              // d48_fma
#include "D48LogConstants.h"     // padeLn/Log10/LogQ weights, D48_ONE, D48_Z_THRESHOLD, D48_LN10, tables
#include "D48Sqrt.h"             // d48_sqrt
#include "DivPow10RecipMul320.h" // divPow10_checked_q320res

D48 d48_padeEval(D48 zArg, const D48 *P, int pCount, const D48 *Q, int qCount) {
    D48 pAcc = P[pCount - 1];
    int i = pCount - 2;
    while (i >= 0) { pAcc = d48_fma(pAcc, zArg, P[i]); i -= 1; }

    D48 qAcc = Q[qCount - 1];
    i = qCount - 2;
    while (i >= 0) { qAcc = d48_fma(qAcc, zArg, Q[i]); i -= 1; }

    return d48_divide(pAcc, qAcc);
}

// The leading decimal digit of x rounded to nearest (ties away), in [1,10];
// callers treat 10 as 1 with the exponent bumped.
static int extractKMostSigDigitRounded(D48 x) {
    int digitLen = d48_digitLen(x);
    if (digitLen == 1) {
        return (int)x.coeffDw0;
    }
    Quot320Residue qr = divPow10_checked_q320res(d48_u320(x), digitLen - 1);
    int d = (int)qr.quotDw0;
    if ((qr.residue == RESIDUE_HALF) || (qr.residue == RESIDUE_GT_HALF)) {
        d += 1; // ties away from zero
    }
    return d;
}

D48 d48_logMagnitude(D48 xd, bool isLog10) {
    // Argument reduction: x = k*10^e with k the rounded leading digit, so
    // c' = x / (k*10^e) in [~0.75, 1.5).
    int eExp = d48_sciExp(xd);
    int k = extractKMostSigDigitRounded(xd);
    if (k == 10) {
        k = 1;
        eExp += 1;
    }

    D48 divisor = d48_fromSignQExp_64x64x64(false, eExp, (int64_t)k, 0, 0);
    D48 cPrime = d48_divide(xd, divisor);

    // Square-root reduction until |c' - 1| < 0.02; ln(c') = 2^N * ln(c'^(1/2^N)).
    D48 zArg = d48_subtract(cPrime, D48_ONE);
    int sqrtCount = 0;
    while (d48_cmpMag(zArg, D48_Z_THRESHOLD) >= 0) {
        cPrime = d48_sqrt(cPrime);
        zArg = d48_subtract(cPrime, D48_ONE);
        sqrtCount += 1;
    }

    const D48 *pWeights = (isLog10) ? padeLog10PWeights : padeLnPWeights;
    D48 r = d48_padeEval(zArg, pWeights, PADE_LN_P_COUNT, padeLogQWeights, PADE_LOG_Q_COUNT);
    r = d48_multiply(r, zArg);                       // log(c'^(1/2^N)) ~ z*P(z)/Q(z)
    D48 twoPowN = d48_fromInt32((int64_t)1 << sqrtCount); // 2^N
    D48 eVal = d48_fromInt32(eExp);

    if (isLog10) {
        // log10(x) = 2^N*r + log10(k) + e
        r = d48_fma(r, twoPowN, D48_LOG10_TABLE[k]);
        r = d48_add(r, eVal);
    } else {
        // ln(x) = 2^N*r + ln(k) + e*ln(10)
        r = d48_fma(r, twoPowN, D48_LN_TABLE[k]);
        r = d48_fma(eVal, D48_LN10, r);
    }
    return r;
}
