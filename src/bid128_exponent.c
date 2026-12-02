// SPDX-License-Identifier: MIT
// Functions that read or change the exponent, or step to a neighboring value.
#include "bid128_internal.h"

#include <limits.h>
#include <stddef.h>

#include "D128ArithCompare.h"
#include "D128LogBScaleB.h"
#include "D128NextUpDown.h"

#define SIGN_BIT 0x8000000000000000u
#define SPECIAL 0x7800000000000000u
#define STEERING 0x6000000000000000u

static int biasedExponent(uint64_t hi) {
    return (int)(((hi & STEERING) == STEERING) ? ((hi >> 47) & 0x3fff) : ((hi >> 49) & 0x3fff));
}

static bool isSpecial(uint64_t hi) { return (hi & SPECIAL) == SPECIAL; }

BID_UINT128 __bid128_quantize(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_quantum(BID_UINT128 x, _IDEC_flags *pfpsf);
int __bid128_quantexp(BID_UINT128 x, _IDEC_flags *pfpsf);
long long __bid128_llquantexp(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_scalbn(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_ldexp(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_scalbln(BID_UINT128 x, long n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
int __bid128_ilogb(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_logb(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_frexp(BID_UINT128 x, int *exp);
BID_UINT128 __bid128_nextup(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_nextdown(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_nextafter(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_nexttoward(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

BID_UINT128 __bid128_quantize(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(shim_round(rnd_mode), &flags);
    D128 r = d128_quantize_ctx(shim_decode(x), shim_decode(y), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

BID_UINT128 __bid128_quantum(BID_UINT128 x, _IDEC_flags *pfpsf) {
    (void)pfpsf;
    uint64_t hi = x.w[1];
    BID_UINT128 res = {{1, (uint64_t)biasedExponent(hi) << 49}};
    if (isSpecial(hi)) {
        bool isNaN = (hi & 0x7c00000000000000u) == 0x7c00000000000000u;
        // libbid leaves a NaN's low word unset.
        res.w[0] = (isNaN) ? x.w[0] : 0;
        res.w[1] = (isNaN) ? (hi & 0xfdffffffffffffffu) : SPECIAL;
    }
    return res;
}

int __bid128_quantexp(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (isSpecial(x.w[1])) {
        *pfpsf |= 0x01;
        return INT_MIN;
    }
    return biasedExponent(x.w[1]) - 6176;
}

long long __bid128_llquantexp(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (isSpecial(x.w[1])) {
        *pfpsf |= 0x01;
        return LLONG_MIN;
    }
    return biasedExponent(x.w[1]) - 6176;
}

BID_UINT128 __bid128_scalbn(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const int maxExpon = 12287;
    D128 d = shim_decode(x);
    if (d128_isNAN(d)) {
        *pfpsf |= (d128_isSNAN(d)) ? 0x01 : 0;
        return shim_encode(d128_quieted(d));
    }
    x = shim_encode(d);
    if (d128_isINF(d)) {
        return x;
    }
    uint64_t sign = x.w[1] & SIGN_BIT;
    int64_t expon = (int64_t)biasedExponent(x.w[1]) + n;
    unsigned __int128 coeff = ((unsigned __int128)(x.w[1] & 0x0001ffffffffffffu) << 64) | x.w[0];
    if (coeff == 0) {
        expon = (expon < 0) ? 0 : (expon > maxExpon) ? maxExpon : expon;
    } else if (expon > maxExpon) {
        // libbid pads with zeros until the coefficient's high word reaches that of
        // 10^33. Just below 10^33 it stops one digit early and overflows.
        while ((uint64_t)(coeff >> 64) < 0x314dc6448d93u && expon > maxExpon) {
            coeff *= 10;
            expon--;
        }
        if (expon > maxExpon) {
            expon = INT_MAX;
        }
    }
    return shim_getBid128(sign, (int)expon, coeff, rnd_mode, pfpsf);
}

BID_UINT128 __bid128_ldexp(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return __bid128_scalbn(x, n, rnd_mode, pfpsf);
}

BID_UINT128 __bid128_scalbln(BID_UINT128 x, long n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int n1 = (n > INT_MAX) ? INT_MAX : (n < INT_MIN) ? INT_MIN : (int)n;
    return __bid128_scalbn(x, n1, rnd_mode, pfpsf);
}

int __bid128_ilogb(BID_UINT128 x, _IDEC_flags *pfpsf) {
    D128 d = shim_decode(x);
    if (!d128_isFNZ(d)) {
        *pfpsf |= 0x01;
        return (d128_isINF(d)) ? INT_MAX : INT_MIN;
    }
    return d128_sciExp(d);
}

BID_UINT128 __bid128_logb(BID_UINT128 x, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
    D128 r = d128_logB_ctxnull(shim_decode(x), &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

BID_UINT128 __bid128_frexp(BID_UINT128 x, int *exp) {
    uint64_t hi = x.w[1];
    *exp = 0;
    if (isSpecial(hi)) {
        // Returned as it came, except that a signaling NaN is made quiet.
        if ((hi & 0x7e00000000000000u) == 0x7e00000000000000u) {
            x.w[1] = hi & 0xfdffffffffffffffu;
        }
        return x;
    }
    D128 d = shim_decode(x);
    if (d128_isZER(d)) {
        BID_UINT128 res = {{0, (hi & SIGN_BIT) | ((uint64_t)biasedExponent(hi) << 49)}};
        return res;
    }
    int digits = d128_digitLen(d);
    *exp = biasedExponent(hi) - 6176 + digits;
    BID_UINT128 res = {{x.w[0], (hi & 0x8001ffffffffffffu) | ((uint64_t)(6176 - digits) << 49)}};
    return res;
}

static BID_UINT128 next(BID_UINT128 x, bool up, _IDEC_flags *pfpsf) {
    Flags flags = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
    D128 d = shim_decode(x);
    D128 r = (up) ? d128_nextUp_ctxnull(d, &ctx) : d128_nextDown_ctxnull(d, &ctx);
    *pfpsf |= shim_flags(flags);
    return shim_encode(r);
}

BID_UINT128 __bid128_nextup(BID_UINT128 x, _IDEC_flags *pfpsf) { return next(x, true, pfpsf); }
BID_UINT128 __bid128_nextdown(BID_UINT128 x, _IDEC_flags *pfpsf) { return next(x, false, pfpsf); }

BID_UINT128 __bid128_nextafter(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    D128 dx = shim_decode(x);
    D128 dy = shim_decode(y);
    if (d128_isNAN(dx) || d128_isNAN(dy)) {
        Flags flags = flags_make();
        Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
        D128 r = ctxNanOperand2_ctxnull(&ctx, dx, dy);
        *pfpsf |= shim_flags(flags);
        return shim_encode(r);
    }
    D128 r;
    if (d128_isEqual(dx, dy)) {
        BID_UINT128 same = shim_encode(dx);
        same.w[1] = (same.w[1] & ~SIGN_BIT) | (y.w[1] & SIGN_BIT);
        r = shim_decode(same);
    } else if (d128_isGreater(dx, dy)) {
        r = d128_nextDown_ctxnull(dx, NULL);
    } else {
        r = d128_nextUp_ctxnull(dx, NULL);
    }
    if (d128_isFIN(dx) && d128_isINF(r)) {
        *pfpsf |= 0x28; // overflow, inexact
    }
    bool tiny = d128_isZER(r) || d128_isSubnormal(r);
    if (tiny && !d128_isEqual(dx, r)) {
        *pfpsf |= 0x30; // underflow, inexact
    }
    return shim_encode(r);
}

BID_UINT128 __bid128_nexttoward(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return __bid128_nextafter(x, y, pfpsf);
}
