// SPDX-License-Identifier: MIT
#include "BasicFinance.h"

#include "D128ArithAdd.h"      // d128_add_tte
#include "D128ArithSub.h"      // d128_subtract_tte
#include "D128ArithCompare.h"     // d128_isLess, d128_isGreater
#include "D128ArithDiv.h"         // d128_divide_tte
#include "D128ArithMul.h"         // d128_multiply_tte
#include "D128Compound.h"         // d128_compound_tte
#include "D128NonComputational.h" // d128_abs, d128_negate
#include "D128Parse.h"            // d128_parseOrNaN
#include "D128Rootn.h"            // d128_rootn_tte
#include "Verify.h"

static const D128 FIN_ONE = {.ubdLo64 = 1, .ubdHi64 = 0};
static const D128 FIN_ZERO = {.ubdLo64 = 0, .ubdHi64 = 0};
static const D128 FIN_HALF_CENT = {.ubdLo64 = 5, .ubdHi64 = (int64_t)0xFFF4000000000000ULL}; // 0.005

// Ported from the Swift reference (BasicFinance.swift). Ties-to-even, quiet.

D128 d128_simpleInterest_tte(D128 principal, D128 rate, D128 periods) {
    return d128_multiply_tte(d128_multiply_tte(principal, rate), periods);
}

D128 d128_compoundInterest_tte(D128 principal, D128 rate, int numPeriods) {
    return d128_multiply_tte(principal, d128_compound_tte(rate, numPeriods));
}

D128 d128_effectiveAnnualRate_tte(D128 nominalRate, int timesPerYear) {
    D128 perPeriod = d128_divide_tte(nominalRate, d128_fromInt64(timesPerYear));
    return d128_subtract_tte(d128_compound_tte(perPeriod, timesPerYear), FIN_ONE);
}

D128 d128_mortgagePayment_tte(D128 principal, D128 periodicRate, int numPayments) {
    if (d128_isZER(periodicRate)) {
        return d128_divide_tte(principal, d128_fromInt64(numPayments));
    }
    D128 factor = d128_compound_tte(periodicRate, numPayments); // (1+r)^n
    D128 num = d128_multiply_tte(d128_multiply_tte(principal, periodicRate), factor);
    D128 denom = d128_subtract_tte(factor, FIN_ONE);
    return d128_divide_tte(num, denom);
}

void d128_amortizationSchedule_tte(D128 principal, D128 periodicRate, int numPayments, AmortizationRow *out) {
    demand("amortizationSchedule: numPayments exceeds 100000", numPayments <= 100000);
    D128 payment = d128_mortgagePayment_tte(principal, periodicRate, numPayments);
    D128 balance = principal;
    int p = 1;
    while (p <= numPayments) {
        D128 interest = d128_multiply_tte(balance, periodicRate);
        D128 principalPaid = d128_subtract_tte(payment, interest);
        balance = d128_subtract_tte(balance, principalPaid);
        if (p == numPayments && d128_isLess(d128_abs(balance), FIN_HALF_CENT)) {
            balance = FIN_ZERO;
        }
        out[p - 1].period = p;
        out[p - 1].payment = payment;
        out[p - 1].interest = interest;
        out[p - 1].principalPaid = principalPaid;
        out[p - 1].balance = balance;
        p += 1;
    }
}

D128 d128_presentValueAnnuity_tte(D128 payment, D128 periodicRate, int numPeriods) {
    if (d128_isZER(periodicRate)) {
        return d128_multiply_tte(payment, d128_fromInt64(numPeriods));
    }
    D128 discount = d128_divide_tte(FIN_ONE, d128_compound_tte(periodicRate, numPeriods));
    D128 oneMinus = d128_subtract_tte(FIN_ONE, discount);
    return d128_divide_tte(d128_multiply_tte(payment, oneMinus), periodicRate);
}

D128 d128_futureValueAnnuity_tte(D128 payment, D128 periodicRate, int numPeriods) {
    if (d128_isZER(periodicRate)) {
        return d128_multiply_tte(payment, d128_fromInt64(numPeriods));
    }
    D128 growth = d128_subtract_tte(d128_compound_tte(periodicRate, numPeriods), FIN_ONE);
    return d128_divide_tte(d128_multiply_tte(payment, growth), periodicRate);
}

D128 d128_presentValue_tte(D128 futureValue, D128 rate, int numPeriods) {
    return d128_divide_tte(futureValue, d128_compound_tte(rate, numPeriods));
}

D128 d128_futureValue_tte(D128 presentValue, D128 rate, int numPeriods) {
    return d128_multiply_tte(presentValue, d128_compound_tte(rate, numPeriods));
}

D128 d128_cagr_tte(D128 presentValue, D128 futureValue, int numPeriods) {
    verify("cagr: presentValue must be positive", d128_isGreater(presentValue, FIN_ZERO));
    verify("cagr: futureValue must be positive", d128_isGreater(futureValue, FIN_ZERO));
    D128 ratio = d128_divide_tte(futureValue, presentValue);
    return d128_subtract_tte(d128_rootn_tte(ratio, numPeriods), FIN_ONE);
}

D128 d128_npv_tte(D128 rate, const D128 *cashFlows, int count) {
    D128 result = FIN_ZERO;
    int t = 0;
    while (t < count) {
        D128 factor = d128_compound_tte(rate, t); // (1+rate)^t
        result = d128_add_tte(result, d128_divide_tte(cashFlows[t], factor));
        t += 1;
    }
    return result;
}

D128 d128_irr_tte(const D128 *cashFlows, int count, D128 guess, D128 tolerance, int maxIter) {
    verify("irr: need at least 2 cash flows", count >= 2);
    D128 rate = guess;
    int iter = 0;
    while (iter < maxIter) {
        D128 npvVal = FIN_ZERO;
        D128 npvDeriv = FIN_ZERO;
        D128 divisor = FIN_ONE;
        D128 onePlusR = d128_add_tte(FIN_ONE, rate);
        int t = 0;
        while (t < count) {
            D128 cf = cashFlows[t];
            npvVal = d128_add_tte(npvVal, d128_divide_tte(cf, divisor));
            if (t > 0) {
                // derivative term: -t * CF_t / (divisor * (1+r))
                D128 cfT = d128_multiply_tte(cf, d128_fromInt64(t));
                D128 denom = d128_multiply_tte(divisor, onePlusR);
                npvDeriv = d128_subtract_tte(npvDeriv, d128_divide_tte(cfT, denom));
            }
            divisor = d128_multiply_tte(divisor, onePlusR);
            t += 1;
        }
        if (d128_isZER(npvDeriv)) {
            return D128_QNAN0;
        }
        D128 step = d128_divide_tte(npvVal, npvDeriv);
        rate = d128_subtract_tte(rate, step);
        if (d128_isLess(d128_abs(step), tolerance)) {
            return rate;
        }
        iter += 1;
    }
    return D128_QNAN0; // did not converge
}

D128 d128_mirr_tte(const D128 *cashFlows, int count, D128 financeRate, D128 reinvestRate) {
    D128 pvNeg = FIN_ZERO;
    D128 fvPos = FIN_ZERO;
    int t = 0;
    while (t < count) {
        D128 cf = cashFlows[t];
        if (d128_isLess(cf, FIN_ZERO)) {
            pvNeg = d128_add_tte(pvNeg, d128_divide_tte(cf, d128_compound_tte(financeRate, t)));
        } else if (d128_isGreater(cf, FIN_ZERO)) {
            fvPos = d128_add_tte(fvPos, d128_multiply_tte(cf, d128_compound_tte(reinvestRate, count - 1 - t)));
        }
        t += 1;
    }
    verify("mirr: no negative cash flows found", !d128_isZER(pvNeg));
    D128 ratio = d128_divide_tte(fvPos, d128_negate(pvNeg));
    return d128_subtract_tte(d128_rootn_tte(ratio, count - 1), FIN_ONE);
}
