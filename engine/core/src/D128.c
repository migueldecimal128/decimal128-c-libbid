// SPDX-License-Identifier: MIT
#include "D128.h"

// MARK: - Scientific exponent

int d128_sciExp(D128 x) {
    int digitLen = d128_digitLen(x);
    return (int)d128_qExp(x) + digitLen + (int)((-(int64_t)digitLen) >> 63);
}

// MARK: - Range predicates

bool d128_isSubnormal(D128 x) {
    return d128_isFNZ(x) && d128_sciExp(x) < -6143;
}

bool d128_isNormal(D128 x) {
    return d128_isFNZ(x) && d128_sciExp(x) >= -6143;
}

bool d128_isCanonical(D128 x) {
    (void)x;
    return true;
}

int d128_ieeeClass(D128 x) {
    if (d128_isSNAN(x)) { return CLASS_SIGNALING_NAN; }
    if (d128_isQNAN(x)) { return CLASS_QUIET_NAN; }
    if (d128_isINF(x)) {
        return (d128_isNegative(x)) ? CLASS_NEGATIVE_INFINITY : CLASS_POSITIVE_INFINITY;
    }
    if (d128_isZER(x)) {
        return (d128_isNegative(x)) ? CLASS_NEGATIVE_ZERO : CLASS_POSITIVE_ZERO;
    }
    if (d128_isSubnormal(x)) {
        return (d128_isNegative(x)) ? CLASS_NEGATIVE_SUBNORMAL : CLASS_POSITIVE_SUBNORMAL;
    }
    return (d128_isNegative(x)) ? CLASS_NEGATIVE_NORMAL : CLASS_POSITIVE_NORMAL;
}

// MARK: - Non-finite factories

D128 d128_infinity(bool sign) { return (sign) ? D128_NEG_INFINITY : D128_POS_INFINITY; }

D128 d128_nan_64x64(bool sign, bool signaling, int64_t payloadDw0, int64_t payloadDw1) {
    if (cmp_int_128x128_pow10(payloadDw0, payloadDw1, 33) >= 0) {
        payloadDw0 = 0;
        payloadDw1 = 0;
    }
    uint64_t hi = ((uint64_t)((sign) ? 1 : 0) << 63) | (uint64_t)((signaling) ? D128_SNAN0 : D128_QNAN0).bidHi64;
    return d128_make(payloadDw0, (int64_t)hi | payloadDw1);
}

U128 d128_nanPayload(D128 x) {
    if (!d128_isNAN(x)) {
        U128 z = {.dw0 = 0, .dw1 = 0};
        return z;
    }
    return fromLoHi_128_64x64(x.bidLo64, x.bidHi64 & ((INT64_C(1) << 46) - 1));
}

const D128 D128_QNAN0 = {.bidLo64 = 0, .bidHi64 = INT64_C(0x7C00000000000000)};
const D128 D128_SNAN0 = {.bidLo64 = 0, .bidHi64 = INT64_C(0x7E00000000000000)};
const D128 D128_POS_INFINITY = {.bidLo64 = 0, .bidHi64 = INT64_C(0x7800000000000000)};
const D128 D128_NEG_INFINITY = {.bidLo64 = 0, .bidHi64 = (int64_t)UINT64_C(0xF800000000000000)};

// MARK: - Finite factories

static int64_t imin(int64_t a, int64_t b) { return (a < b) ? a : b; }
static int64_t imax(int64_t a, int64_t b) { return (a > b) ? a : b; }

D128 d128_zero(bool sign, int32_t qExp) {
    int32_t qClamped = (int32_t)imin(imax(qExp, -6176), 6111);
    U128 zero = {.dw0 = 0, .dw1 = 0};
    return d128_fromSignQExpCoeff(sign, qClamped, zero);
}

D128 decimalFNZ_128(bool sign, int32_t qExp, U128 coeff) {
    verify("", qExp >= -6176 && qExp <= 6111);
    verify("", coeff.dw0 != 0 || coeff.dw1 != 0);
    return d128_fromSignQExpCoeff(sign, qExp, coeff);
}

// Limb-native FNZ: pack the D128 straight from the coefficient dwords, without
// building a U128.
D128 decimalFNZ_64x64(bool sign, int32_t qExp, int64_t dw0, int64_t dw1) {
    verify("", qExp >= -6176 && qExp <= 6111);
    verify("", dw0 != 0 || dw1 != 0);
    verify("", isLt_pow10_34_bool_128(dw0, dw1));
    return d128_fromSignQExpCoeff(sign, qExp, fromLoHi_128_64x64(dw0, dw1));
}
