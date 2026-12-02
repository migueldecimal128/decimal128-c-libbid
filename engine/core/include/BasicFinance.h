// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_BASICFINANCE_H
#define DECIMAL128C_CORE_BASICFINANCE_H

#include "D128.h"

// Financial functions built on the decimal128 Core ops. They live in Core (not the
// wrapper) so every platform shares one byte-identical implementation. These are
// compositions of the IEEE primitives, not IEEE operations themselves, so they expose
// no rounding/flag ladder -- a single ties-to-even (_tte) form each. compound(x, n) is
// (1+x)^n (d128_compound); rootn is the integer root.

typedef struct {
    int period;
    D128 payment;
    D128 interest;
    D128 principalPaid;
    D128 balance;
} AmortizationRow;

// Simple interest earned over `periods` periods: principal * rate * periods.
D128 d128_simpleInterest_tte(D128 principal, D128 rate, D128 periods);
// Future value with compound interest: principal * (1 + rate)^numPeriods.
D128 d128_compoundInterest_tte(D128 principal, D128 rate, int numPeriods);
// Effective annual rate: (1 + nominalRate / timesPerYear)^timesPerYear - 1.
D128 d128_effectiveAnnualRate_tte(D128 nominalRate, int timesPerYear);
// Fixed-rate mortgage / annuity payment: PV * r * (1+r)^n / ((1+r)^n - 1).
// r = 0 -> PV / n (interest-free loan).
D128 d128_mortgagePayment_tte(D128 principal, D128 periodicRate, int numPayments);
// Full amortization schedule -- one `AmortizationRow` per payment period. The
// final balance is clamped to exactly zero when its magnitude is below half a
// cent (fixed-payment rounding artifact).
void d128_amortizationSchedule_tte(D128 principal, D128 periodicRate, int numPayments, AmortizationRow *out);
// Present value of an ordinary annuity: PMT * (1 - (1+r)^-n) / r. r = 0 -> PMT * n.
D128 d128_presentValueAnnuity_tte(D128 payment, D128 periodicRate, int numPeriods);
// Future value of an ordinary annuity: PMT * ((1+r)^n - 1) / r. r = 0 -> PMT * n.
D128 d128_futureValueAnnuity_tte(D128 payment, D128 periodicRate, int numPeriods);
// Present value of a single future cash flow: FV / (1+r)^n.
D128 d128_presentValue_tte(D128 futureValue, D128 rate, int numPeriods);
// Future value of a single present cash flow: PV * (1+r)^n.
D128 d128_futureValue_tte(D128 presentValue, D128 rate, int numPeriods);
// Compound annual growth rate: (FV/PV)^(1/n) - 1. PV and FV must be positive.
D128 d128_cagr_tte(D128 presentValue, D128 futureValue, int numPeriods);
// Net present value of `cashFlows` discounted at `rate`. `cashFlows[0]` is the
// immediate (t = 0, undiscounted) flow. NPV = sum CF_t / (1+rate)^t.
D128 d128_npv_tte(D128 rate, const D128 *cashFlows, int count);
// Internal rate of return -- the rate making NPV(cashFlows) = 0, via
// Newton-Raphson with the analytic derivative. Returns NaN if the derivative
// vanishes or it fails to converge within `maxIter`. Needs >= 2 cash flows.
D128 d128_irr_tte(const D128 *cashFlows, int count, D128 guess, D128 tolerance, int maxIter);
// Modified IRR -- positive flows reinvested at `reinvestRate`, negative flows
// discounted at `financeRate`: (FV_pos / |PV_neg|)^(1/(n-1)) - 1. Needs at
// least one negative cash flow.
D128 d128_mirr_tte(const D128 *cashFlows, int count, D128 financeRate, D128 reinvestRate);

#endif
