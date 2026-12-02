// SPDX-License-Identifier: MIT
// Minimum and maximum, remainders, fdim and modf.
#include "bid128_internal.h"

#include "D128ArithCompare.h"
#include "D128ArithDiv.h"
#include "D128NonComputational.h"

#define SIGN_BIT 0x8000000000000000u

BID_UINT128 __bid128_sub(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_round_integral_zero(BID_UINT128 x, _IDEC_flags *pfpsf);

BID_UINT128 __bid128_minnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_maxnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_minnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_maxnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_rem(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_fmod(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_fdim(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 __bid128_modf(BID_UINT128 x, BID_UINT128 *pint, _IDEC_flags *pfpsf);

// Whether the minimum of two numbers is x.
static bool minIsX(D128 x, D128 y) {
    if (!d128_isEqual(x, y)) {
        return d128_isLess(x, y);
    }
    if (!d128_isFNZ(x) || d128_qExp(x) == d128_qExp(y)) {
        return true;
    }
    // Equal values: the larger exponent if positive, the smaller if negative.
    return (d128_qExp(x) > d128_qExp(y)) != d128_signFlag(x);
}

// Whether the number of smaller magnitude is x.
static bool minMagIsX(D128 x, D128 y) {
    D128 xMag = d128_abs(x);
    D128 yMag = d128_abs(y);
    if (!d128_isEqual(xMag, yMag)) {
        return d128_isLess(xMag, yMag);
    }
    if (d128_isZER(x)) {
        return true;
    }
    if (d128_isINF(x) || d128_qExp(x) == d128_qExp(y)) {
        return d128_signFlag(x);
    }
    return !d128_signFlag(y);
}

static BID_UINT128 minMax(BID_UINT128 x, BID_UINT128 y, bool max, bool mag, _IDEC_flags *pfpsf) {
    D128 dx = shim_decode(x);
    D128 dy = shim_decode(y);
    if (d128_isNAN(dx) || d128_isNAN(dy)) {
        // A quiet NaN gives way to a number; a signaling one does not.
        if (d128_isQNAN(dx) && !d128_isNAN(dy)) {
            return shim_encode(dy);
        }
        if (d128_isQNAN(dy) && !d128_isNAN(dx)) {
            return shim_encode(dx);
        }
        Flags flags = flags_make();
        Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
        D128 r = ctxNanOperand2_ctxnull(&ctx, dx, dy);
        *pfpsf |= shim_flags(flags);
        return shim_encode(r);
    }
    bool takeX = (mag) ? minMagIsX(dx, dy) : minIsX(dx, dy);
    bool bothZero = d128_isZER(dx) && d128_isZER(dy);
    if (max && (mag || !bothZero)) {
        takeX = !takeX;
    }
    return shim_encode((takeX) ? dx : dy);
}

BID_UINT128 __bid128_minnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, false, false, pfpsf);
}

BID_UINT128 __bid128_maxnum(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, true, false, pfpsf);
}

BID_UINT128 __bid128_minnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, false, true, pfpsf);
}

BID_UINT128 __bid128_maxnum_mag(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return minMax(x, y, true, true, pfpsf);
}

#define REMAINDER(name, op)                                                    \
    BID_UINT128 name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {       \
        Flags flags = flags_make();                                            \
        Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);                \
        D128 r = op(shim_decode(x), shim_decode(y), &ctx);                     \
        *pfpsf |= shim_flags(flags);                                           \
        return shim_encode(r);                                                 \
    }

REMAINDER(__bid128_rem, d128_remainderNear_ctx)
REMAINDER(__bid128_fmod, d128_remainderTrunc_ctx)

// x - y if x > y or either is a NaN, and +0 otherwise.
BID_UINT128 __bid128_fdim(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    D128 dx = shim_decode(x);
    D128 dy = shim_decode(y);
    if (!d128_isNAN(dx) && !d128_isNAN(dy) && !d128_isGreater(dx, dy)) {
        BID_UINT128 zero = {{0, 0x3040000000000000u}};
        return zero;
    }
    return __bid128_sub(x, y, rnd_mode, pfpsf);
}

// Both parts get x's sign. The fraction of an infinity is a zero with the top exponent.
BID_UINT128 __bid128_modf(BID_UINT128 x, BID_UINT128 *pint, _IDEC_flags *pfpsf) {
    uint64_t sign = x.w[1] & SIGN_BIT;
    BID_UINT128 whole = __bid128_round_integral_zero(x, pfpsf);
    BID_UINT128 part = {{0, 0x5ffe000000000000u}};
    if ((x.w[1] & 0x7c00000000000000u) != 0x7800000000000000u) {
        part = __bid128_sub(x, whole, 0, pfpsf);
    }
    whole.w[1] |= sign;
    part.w[1] |= sign;
    *pint = whole;
    return part;
}
