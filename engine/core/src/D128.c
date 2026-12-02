// SPDX-License-Identifier: MIT
#include "D128.h"

// Non-finite encoding constants (D128.swift). The bias forces non-finite
// coefficients into the bits 44..48 band so they read as >= 10^34; it lives
// wholly within the 49-bit coefficient field.
static const int64_t D128_NON_FINITE_BIAS = INT64_C(0x1F00000000000);
static const int64_t D128_INF_HI64 = INT64_C(14) << 59;
static const int64_t D128_NAN_HI64 = INT64_C(15) << 59;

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

D128 d128_infinity(bool sign) {
    int64_t signBit = (int64_t)((sign) ? 1 : 0) << 49;
    return d128_make(0, D128_INF_HI64 | signBit | D128_NON_FINITE_BIAS);
}

D128 d128_nan_64x64(bool sign, bool signaling, int64_t payloadDw0, int64_t payloadDw1) {
    int64_t payload110Lo;
    int64_t payload110Hi;
    if (cmp_int_128x128_pow10(payloadDw0, payloadDw1, 33) >= 0) {
        payload110Lo = 0;
        payload110Hi = 0;
    } else {
        payload110Lo = payloadDw0;
        payload110Hi = payloadDw1;
    }
    int64_t payloadLo64 = payload110Lo;
    int64_t payloadHi46 = payload110Hi;
    int64_t payloadHi2 = ushr_64_64(payloadHi46, 44);
    int64_t payloadMid44 = payloadHi46 & ((INT64_C(1) << 44) - 1);
    int64_t payloadMid44Biased = D128_NON_FINITE_BIAS + payloadMid44;
    verify("", payloadMid44Biased < (INT64_C(1) << 49));
    int64_t signBit = (int64_t)((sign) ? 1 : 0) << 49;
    int64_t payloadQBits = payloadHi2 << 50;
    int64_t snanBit = (int64_t)((signaling) ? 1 : 0) << 58;
    int64_t ubdHi = D128_NAN_HI64 | snanBit | payloadQBits | signBit | payloadMid44Biased;
    return d128_make(payloadLo64, ubdHi);
}

U128 d128_nanPayload(D128 x) {
    if (!d128_isNAN(x)) {
        U128 z = {.dw0 = 0, .dw1 = 0};
        return z;
    }
    int64_t ubdHi = x.ubdHi64;
    int64_t payloadMid44Biased = ubdHi & ((INT64_C(1) << 49) - 1);
    verify("", payloadMid44Biased >= D128_NON_FINITE_BIAS);
    int64_t payloadMid44 = payloadMid44Biased - D128_NON_FINITE_BIAS;
    int64_t payloadHi2 = ushr_64_64(ubdHi, 50) & 0x03;
    int64_t payloadHi46 = (payloadHi2 << 44) | payloadMid44;
    return fromLoHi_128_64x64(x.ubdLo64, payloadHi46);
}

// Canonical non-finite constants (machine-checked against the factories above
// in test_d128). Bit patterns: NAN_HI64 / INF_HI64 OR the bias, OR the sNaN /
// sign bits.
const D128 D128_QNAN0 = {.ubdLo64 = 0, .ubdHi64 = INT64_C(0x7801F00000000000)};
const D128 D128_SNAN0 = {.ubdLo64 = 0, .ubdHi64 = INT64_C(0x7C01F00000000000)};
const D128 D128_POS_INFINITY = {.ubdLo64 = 0, .ubdHi64 = INT64_C(0x7001F00000000000)};
const D128 D128_NEG_INFINITY = {.ubdLo64 = 0, .ubdHi64 = INT64_C(0x7003F00000000000)};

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
    int64_t qExpAndSignBit = (int64_t)((uint64_t)(int64_t)qExp << 50)
                           | (int64_t)((uint64_t)((sign) ? 1 : 0) << 49);
    D128 d;
    d.ubdLo64 = dw0;
    d.ubdHi64 = qExpAndSignBit | dw1;
    return d;
}
