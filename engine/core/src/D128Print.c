// SPDX-License-Identifier: MIT
#include "D128Print.h"

#include "CalcBitLenDigitLen.h" // digitLen_int_128, digitLen_int_32
#include "Compiler.h"           // PRIM_NOINLINE
#include "D128Constants.h"      // ascii_*
#include "IntegerParsePrint.h"  // u128ToASCII, u64ToASCII, uIntToASCII, renderTailDigitsBeforeIndex
#include "U128Arith.h"          // isZero_bool_128, cmp_int_128x128
#include "Verify.h"

static int d128ToString(D128 x, int formatStyle, char *out);
static int toNonFiniteString(D128 x, uint8_t *ascii);
static int toFiniteString(bool sign, int qExp, U128 u128, int formatStyle, uint8_t *ascii);
static int toIntegerString(bool sign, U128 u128, uint8_t *ascii);
static int toDecimalPointString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii);
static int toExponentialString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii);
static int toEngineeringString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii);
static int toCoefficientQExpString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii);

static int imax(int a, int b) { return (a > b) ? a : b; }
static int imin(int a, int b) { return (a < b) ? a : b; }

static const char *const SPECIAL_VALUE_STRINGS[6] = {
    "Infinity", "-Infinity", "NaN", "-NaN", "sNaN", "-sNaN",
};

static const char *const SMALL_INTEGER_STRINGS[32] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
    "-0", "-1", "-2", "-3", "-4", "-5", "-6", "-7", "-8", "-9", "-10", "-11", "-12", "-13", "-14", "-15",
};

#define MIN_PLAIN_EXPONENT (-6)
#define SMALL_INTEGER_MAXX_POW2 4
#define SMALL_INTEGER_MAXX (INT64_C(1) << SMALL_INTEGER_MAXX_POW2)
#define SMALL_INTEGER_BCE ((1 << (SMALL_INTEGER_MAXX_POW2 + 1)) - 1)


// Copy a NUL-terminated literal into ascii; returns its length.
static int copyLiteral(uint8_t *ascii, const char *s) {
    int n = 0;
    while (s[n] != '\0') {
        ascii[n] = (uint8_t)s[n];
        n += 1;
    }
    return n;
}

int d128_format(D128 x, int formatStyle, char *out) {
    return d128ToString(x, formatStyle, out);
}

static PRIM_NOINLINE int d128ToString(D128 x, int formatStyle, char *out) {
    uint8_t ascii[64];
    // A minus sign is always written at index 0; routines overwrite it for
    // non-negative values.
    ascii[0] = ascii_minus;
    int len;
    if (d128_isFIN(x)) {
        len = toFiniteString(d128_signFlag(x), d128_qExp(x), d128_u128(x), formatStyle, ascii);
    } else {
        len = toNonFiniteString(x, ascii);
    }
    int i = 0;
    while (i < len) {
        out[i] = (char)ascii[i];
        i += 1;
    }
    out[len] = '\0';
    return len;
}

static int toNonFiniteString(D128 x, uint8_t *ascii) {
    int signBit = d128_signBit(x);
    if (d128_isINF(x)) {
        return copyLiteral(ascii, SPECIAL_VALUE_STRINGS[signBit]);
    }
    int snanBit = (d128_isNotSNAN(x)) ? 0 : 1;
    int nanIndex = 2 + (snanBit << 1);
    const char *nanStr = SPECIAL_VALUE_STRINGS[nanIndex + signBit];
    U128 nanPayload = d128_nanPayload(x);
    if (isZero_bool_128(nanPayload.dw0, nanPayload.dw1)) {
        return copyLiteral(ascii, nanStr);
    }

    int nanPrefLen = snanBit == (1) ? 4 : 3;
    int prefLen = signBit + nanPrefLen;
    int digitLen = digitLen_int_128(nanPayload.dw0, nanPayload.dw1);
    int totalLen = prefLen + digitLen;

    if (signBit == 1) {
        ascii[0] = ascii_minus;
    }
    int i = signBit;
    if (snanBit == 1) {
        ascii[i] = ascii_s;
        i += 1;
    }
    ascii[i] = ascii_N; i += 1;
    ascii[i] = ascii_a; i += 1;
    ascii[i] = ascii_N; i += 1;

    u128ToASCII(digitLen, nanPayload, ascii, i);
    return totalLen;
}

static int toFiniteString(bool sign, int qExp, U128 u128, int formatStyle, uint8_t *ascii) {
    int digitLen = digitLen_int_128(u128.dw0, u128.dw1);
    int eExp = qExp + ((digitLen == 0) ? 0 : digitLen - 1);
    if (formatStyle == FORMAT_COEFFICIENT_QEXP) {
        return toCoefficientQExpString(sign, qExp, u128, digitLen, ascii);
    }
    if (formatStyle != FORMAT_EXPONENTIAL) {
        if (qExp == 0) {
            return toIntegerString(sign, u128, ascii);
        }
        if (qExp < 0 && eExp >= MIN_PLAIN_EXPONENT) {
            return toDecimalPointString(sign, qExp, u128, digitLen, ascii);
        }
        if (formatStyle == FORMAT_ENGINEERING) {
            return toEngineeringString(sign, eExp, u128, digitLen, ascii);
        }
    }
    return toExponentialString(sign, eExp, u128, digitLen, ascii);
}

static int toIntegerString(bool sign, U128 u128, uint8_t *ascii) {
    int64_t signBit = (sign) ? 1 : 0;
    if (cmp_int_128x128(u128.dw0, u128.dw1, SMALL_INTEGER_MAXX, 0) < 0) {
        int64_t raw = (int64_t)((uint64_t)signBit << SMALL_INTEGER_MAXX_POW2) + u128.dw0;
        int i = (int)(raw & (int64_t)SMALL_INTEGER_BCE);
        return copyLiteral(ascii, SMALL_INTEGER_STRINGS[i]);
    }
    int digitLen = digitLen_int_128(u128.dw0, u128.dw1);
    int signLen = (int)signBit;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    u128ToASCII(digitLen, u128, ascii, signLen);
    return signLen + digitLen;
}

static int toDecimalPointString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii) {
    int digitsRightOfDecimal = -qExp;
    int leadingZeroCount = imax(1 + digitsRightOfDecimal - digitLen, 0);
    int signLen = (sign) ? 1 : 0;
    int decimalPointLen = 1;
    int totalLen = signLen + leadingZeroCount + decimalPointLen + digitLen;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    
    if (leadingZeroCount > 0) {
        ascii[signLen] = ascii_0;
        ascii[signLen + 1] = ascii_dot;
        int idx = signLen + 2;
        while (idx < signLen + leadingZeroCount + 1) {
            ascii[idx] = ascii_0;
            idx += 1;
        }
        u128ToASCII(digitLen, u128, ascii, signLen + leadingZeroCount + 1);
        return totalLen;
    }
    
    u128ToASCII(digitLen, u128, ascii, signLen);
    int iDot = totalLen - digitsRightOfDecimal - 1;
    int i = totalLen - 1;
    while (i > iDot) {
        ascii[i] = ascii[i - 1];
        i -= 1;
    }
    ascii[iDot] = ascii_dot;
    return totalLen;
}

static int toExponentialString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii) {
    int eExpMask = eExp >> 31;
    int eExpAbs = (eExp ^ eExpMask) - eExpMask;
    int signLen = (sign) ? 1 : 0;
    int decimalPointLen = (digitLen > 1) ? 1 : 0;
    int printedDigitLen = imax(digitLen, 1);
    int expELen = 1;
    int expSignLen = 1;
    uint8_t expSignByte = (eExp < 0) ? ascii_minus : ascii_plus;
    int expDigitLen = imax(digitLen_int_32(eExpAbs), 1);
    int totalLen = signLen + decimalPointLen + printedDigitLen + expELen + expSignLen + expDigitLen;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    u128ToASCII(printedDigitLen, u128, ascii, signLen + decimalPointLen);
    if (decimalPointLen > 0) {
        ascii[signLen] = ascii[signLen + 1];
        ascii[signLen + 1] = ascii_dot;
    }
    int iE = signLen + decimalPointLen + printedDigitLen;
    ascii[iE] = ascii_E;
    ascii[iE + 1] = expSignByte;
    renderTailDigitsBeforeIndex(expDigitLen, (int64_t)eExpAbs, ascii, totalLen);
    return totalLen;
}

static int toEngineeringString(bool sign, int eExp, U128 u128, int digitLen,
                               uint8_t *ascii) {
    int signLen = (sign) ? 1 : 0;
    bool isZero = digitLen == 0;
    int zerExpAdjustment = 0;
    int fnzExpAdjustment = 0;
    if (isZero) {
        zerExpAdjustment = (3 - ((eExp % 3) + 3) % 3) % 3;
    } else {
        fnzExpAdjustment = ((eExp >= 0) ? eExp : ((eExp % 3) + 3)) % 3;
    }
    int adjustedExp = eExp + zerExpAdjustment - fnzExpAdjustment;
    int adjustedExpMask = adjustedExp >> 31;
    int adjustedExpAbs = (adjustedExp ^ adjustedExpMask) - adjustedExpMask;
    uint8_t expSign = (adjustedExp < 0) ? ascii_minus : ascii_plus;
    int expSignLen = 1;
    int expDigitLen = imax(digitLen_int_32(adjustedExpAbs), 1);
    int i;
    if (isZero) {
        i = signLen + 1 + ((zerExpAdjustment == 0) ? 0 : 1 + zerExpAdjustment);
    } else {
        int leftOfRadixPointCount = 1 + fnzExpAdjustment;
        int decimalPointLen = (digitLen > leftOfRadixPointCount) ? 1 : 0;
        int expAlignZeroCount = imin(imax(0, 1 + fnzExpAdjustment - digitLen), 2);
        i = signLen + decimalPointLen + digitLen + expAlignZeroCount;
    }

    int totalLen = i + ((adjustedExp == 0) ? 0 : 1 + expSignLen + expDigitLen);

    if (sign) {
        ascii[0] = ascii_minus;
    }
    if (isZero) {
        ascii[signLen] = ascii_0;
        if (zerExpAdjustment > 0) {
            ascii[signLen + 1] = ascii_dot;
            ascii[signLen + 2] = ascii_0;
            if (zerExpAdjustment > 1) {
                ascii[signLen + 3] = ascii_0;
            }
        }
    } else {
        int leftOfRadixPointCount = 1 + fnzExpAdjustment;
        int decimalPointLen = (digitLen > leftOfRadixPointCount) ? 1 : 0;
        int expAlignZeroCount = imin(imax(0, 1 + fnzExpAdjustment - digitLen), 2);

        u128ToASCII(digitLen, u128, ascii, signLen + decimalPointLen);

        if (expAlignZeroCount >= 1) {
            int startZeroIdx = signLen + decimalPointLen + digitLen;
            if (expAlignZeroCount > 1) {
                ascii[startZeroIdx] = ascii_0;
                ascii[startZeroIdx + 1] = ascii_0;
            } else {
                ascii[startZeroIdx] = ascii_0;
            }
        } else if (digitLen > leftOfRadixPointCount) {
            int j = 0;
            while (j < leftOfRadixPointCount) {
                ascii[signLen + j] = ascii[signLen + j + 1];
                j += 1;
            }
            ascii[signLen + leftOfRadixPointCount] = ascii_dot;
        }
    }

    if (adjustedExp != 0) {
        ascii[i] = ascii_E;
        ascii[i + 1] = expSign;
        uIntToASCII(expDigitLen, adjustedExpAbs, ascii, i + 1 + expSignLen);
    }
    return totalLen;
}

static int toCoefficientQExpString(bool sign, int qExp, U128 u128, int digitLen, uint8_t *ascii) {
    int signLen = (sign) ? 1 : 0;
    int qExpAbs = (qExp < 0) ? -qExp : qExp;
    int printedDigitLen = imax(digitLen, 1);
    int expELen = 1;
    int expSignLen = 1;
    uint8_t expSignByte = (qExp < 0) ? ascii_minus : ascii_plus;
    int expDigitLen = imax(digitLen_int_32(qExpAbs), 1);
    int totalLen = signLen + printedDigitLen + expELen + expSignLen + expDigitLen;
    if (sign) {
        ascii[0] = ascii_minus;
    }
    int i = signLen;
    u128ToASCII(printedDigitLen, u128, ascii, signLen);
    i += printedDigitLen;
    ascii[i] = ascii_E;
    i += 1;
    ascii[i] = expSignByte;
    i += expSignLen;
    u64ToASCII(expDigitLen, (int64_t)qExpAbs, ascii, i);
    i += expDigitLen;
    verify("", i == totalLen);
    return totalLen;
}
