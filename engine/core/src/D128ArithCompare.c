// SPDX-License-Identifier: MIT
#include "D128ArithCompare.h"

#include <stddef.h> // NULL
#include <stdint.h>

#include "BExpMinMax.h"
#include "CalcBitLenDigitLen.h"
#include "MulPow10.h"
#include "U128Arith.h" // cmp_int_128x128, fromLoHi
#include "Verify.h"

// MARK: - Tri-state cores

static int compareBExpMagnitudeFnzFnz(int xQExp, int xBitLen, int xDigitLen,
                                      int yQExp, int yBitLen, int yDigitLen);
static int eExpFnz(int qExp, int digitLen);
static Comparison754 compareFinFin(D128 x, D128 y);
static Comparison754 compareNonFinite(D128 x, D128 y);

Comparison754 comparePartialQuiet754(D128 x, D128 y) {
    // Tri-state cores. Quiet: signals only on sNaN; signaling: on any NaN. The non-ctx
    // forms discard flags; the _ctx forms accumulate invalidOperation.
    if (bothFinite(x, y)) { return compareFinFin(x, y); }
    if (d128_isNAN(x) || d128_isNAN(y)) { return CMP754_UNORDERED; }
    return compareNonFinite(x, y);
}

Comparison754 comparePartialSignaling754(D128 x, D128 y) {
    if (bothFinite(x, y)) { return compareFinFin(x, y); }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        signalInvalidCompare_quiet();
        return CMP754_UNORDERED;
    }
    return compareNonFinite(x, y);
}

// MARK: - Public Int boundary

int d128_comparePartial(D128 x, D128 y) { return comparePartialQuiet754(x, y); }
int d128_comparePartialSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y); }

int cmpMagFnzFnz(D128 x, D128 y) {
    verify("", d128_isFNZ(x) && d128_isFNZ(y));
    int qDelta = d128_qExp(x) - d128_qExp(y);
    if (qDelta >= 34) { return 1; }
    if (qDelta <= -34) { return -1; }
    U128 xCoeff = d128_u128(x);
    U128 yCoeff = d128_u128(y);
    int xBitLen = bitLen_int_128(xCoeff.dw0, xCoeff.dw1);
    int yBitLen = bitLen_int_128(yCoeff.dw0, yCoeff.dw1);
    int xDigitLen = digitLen_int_128_withBitLen(xCoeff.dw0, xCoeff.dw1, xBitLen);
    int yDigitLen = digitLen_int_128_withBitLen(yCoeff.dw0, yCoeff.dw1, yBitLen);
    int cmpBExp = compareBExpMagnitudeFnzFnz(d128_qExp(x), xBitLen, xDigitLen,
                                             d128_qExp(y), yBitLen, yDigitLen);
    if (cmpBExp != 0) {
        return cmpBExp;
    }
    U128 xAligned = xCoeff;
    U128 yAligned = yCoeff;
    // |qDelta| is bounded by digitLen_max (34 for decimal128) because sciExps
    // match, so qDelta = digitLen_y - digitLen_x. The binary-bracket pre-check
    // makes typical qDelta small but doesn't tighten this worst-case bound.
    if (qDelta > 0) {
        xAligned = mulPow10_128_128(xAligned.dw0, xAligned.dw1, qDelta);
    } else if (qDelta < 0) {
        yAligned = mulPow10_128_128(yAligned.dw0, yAligned.dw1, -qDelta);
    }
    return cmp_int_128x128(xAligned.dw0, xAligned.dw1, yAligned.dw0, yAligned.dw1);
}

static int compareBExpMagnitudeFnzFnz(int xQExp, int xBitLen, int xDigitLen,
                                      int yQExp, int yBitLen, int yDigitLen) {
    int xE = eExpFnz(xQExp, xDigitLen);
    int yE = eExpFnz(yQExp, yDigitLen);
    if (xE != yE) {
        return (int)(((int64_t)(xE - yE) >> 63) | 1); // -1 or 1
    }
    if (calcBExpMin(xBitLen, xQExp) > calcBExpMax(yBitLen, yQExp)) {
        return 1;
    }
    if (calcBExpMax(xBitLen, xQExp) < calcBExpMin(yBitLen, yQExp)) {
        return -1;
    }
    return 0;
}

static int eExpFnz(int qExp, int digitLen) {
    verify("", digitLen > 0);
    return qExp + digitLen - 1;
}
// MARK: - Quiet Boolean predicates (no ctx)

bool d128_isEqual(D128 x, D128 y) { return comparePartialQuiet754(x, y) == CMP754_EQ; }
bool d128_isNotEqual(D128 x, D128 y) { return comparePartialQuiet754(x, y) != CMP754_EQ; }
bool d128_isLess(D128 x, D128 y) { return comparePartialQuiet754(x, y) == CMP754_LT; }
bool d128_isLessEqual(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754(x, y);
    return r == CMP754_LT || r == CMP754_EQ;
}
bool d128_isGreater(D128 x, D128 y) { return comparePartialQuiet754(x, y) == CMP754_GT; }
bool d128_isGreaterEqual(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754(x, y);
    return r == CMP754_GT || r == CMP754_EQ;
}
bool d128_isUnordered(D128 x, D128 y) { return comparePartialQuiet754(x, y) == CMP754_UNORDERED; }
bool d128_isOrdered(D128 x, D128 y) { return comparePartialQuiet754(x, y) != CMP754_UNORDERED; }
bool d128_isNotGreater(D128 x, D128 y) { return comparePartialQuiet754(x, y) != CMP754_GT; }
bool d128_isNotLess(D128 x, D128 y) { return comparePartialQuiet754(x, y) != CMP754_LT; }
bool d128_isGreaterUnordered(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754(x, y);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}
bool d128_isLessUnordered(D128 x, D128 y) {
    Comparison754 r = comparePartialQuiet754(x, y);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

bool d128_isEqualSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) == CMP754_EQ; }

bool d128_isNotEqualSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) != CMP754_EQ; }

bool d128_isLessSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) == CMP754_LT; }

bool d128_isLessEqualSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754(x, y);
    return r == CMP754_LT || r == CMP754_EQ;
}

bool d128_isGreaterSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) == CMP754_GT; }

bool d128_isGreaterEqualSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754(x, y);
    return r == CMP754_GT || r == CMP754_EQ;
}

bool d128_isUnorderedSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) == CMP754_UNORDERED; }

bool d128_isOrderedSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) != CMP754_UNORDERED; }

bool d128_isNotGreaterSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) != CMP754_GT; }

bool d128_isNotLessSignaling(D128 x, D128 y) { return comparePartialSignaling754(x, y) != CMP754_LT; }

bool d128_isGreaterUnorderedSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754(x, y);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}

bool d128_isLessUnorderedSignaling(D128 x, D128 y) {
    Comparison754 r = comparePartialSignaling754(x, y);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

static Comparison754 compareFinFin(D128 x, D128 y) {
    verify("", bothFinite(x, y));
    if (d128_isZER(x)) {
        if (d128_isZER(y)) { return CMP754_EQ; }
        return (d128_signFlag(y)) ? CMP754_GT : CMP754_LT;
    }
    if (d128_isZER(y)) {
        return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT;
    }
    bool xSignFlag = d128_signFlag(x);
    if (xSignFlag != d128_signFlag(y)) {
        return (xSignFlag) ? CMP754_LT : CMP754_GT;
    }
    int cmpMag = cmpMagFnzFnz(x, y);
    if (cmpMag == 0) { return CMP754_EQ; }
    int signed_ = (xSignFlag) ? -cmpMag : cmpMag;
    return comparison754_fromSignum(signed_);
}

static Comparison754 compareNonFinite(D128 x, D128 y) {
    verify("", !d128_isNAN(x) && !d128_isNAN(y));
    verify("", d128_isINF(x) || d128_isINF(y));
    if (d128_isINF(x) && d128_isINF(y)) {
        if (d128_signFlag(x) == d128_signFlag(y)) { return CMP754_EQ; }
        return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT;
    }
    if (d128_isINF(x)) { return (d128_signFlag(x)) ? CMP754_LT : CMP754_GT; }
    return (d128_signFlag(y)) ? CMP754_GT : CMP754_LT;
}

Comparison754 comparePartialQuiet754_ctx(D128 x, D128 y, Context *ctx) {
    if (bothFinite(x, y)) { return compareFinFin(x, y); }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        if (d128_isSNAN(x) || d128_isSNAN(y)) {
            (void)ctxSignalInvalidOperation_ctxnull(ctx, INVALID_CAUSE_SNAN_OPERAND, D128_QNAN0);
        }
        return CMP754_UNORDERED;
    }
    return compareNonFinite(x, y);
}

Comparison754 comparePartialSignaling754_ctx(D128 x, D128 y, Context *ctx) {
    if (bothFinite(x, y)) { return compareFinFin(x, y); }
    if (d128_isNAN(x) || d128_isNAN(y)) {
        InvalidCause cause = (d128_isSNAN(x) || d128_isSNAN(y))
                                 ? INVALID_CAUSE_SNAN_OPERAND
                                 : INVALID_CAUSE_NAN_OPERAND;
        (void)ctxSignalInvalidOperation_ctxnull(ctx, cause, D128_QNAN0);
        return CMP754_UNORDERED;
    }
    return compareNonFinite(x, y);
}

int d128_comparePartial_ctx(D128 x, D128 y, Context *ctx) { return comparePartialQuiet754_ctx(x, y, ctx); }

int d128_comparePartialSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx);
}

// MARK: - Quiet Boolean predicates (ctx)

bool d128_isEqual_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_EQ;
}
bool d128_isNotEqual_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_EQ;
}
bool d128_isLess_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_LT;
}
bool d128_isLessEqual_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_EQ;
}
bool d128_isGreater_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_GT;
}
bool d128_isGreaterEqual_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_EQ;
}
bool d128_isUnordered_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) == CMP754_UNORDERED;
}
bool d128_isOrdered_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_UNORDERED;
}
bool d128_isNotGreater_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_GT;
}
bool d128_isNotLess_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialQuiet754_ctx(x, y, ctx) != CMP754_LT;
}
bool d128_isGreaterUnordered_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}
bool d128_isLessUnordered_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialQuiet754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}

// MARK: - Signaling Boolean predicates (ctx)

bool d128_isEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_EQ;
}
bool d128_isNotEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_EQ;
}
bool d128_isLessSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_LT;
}
bool d128_isLessEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_EQ;
}
bool d128_isGreaterSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_GT;
}
bool d128_isGreaterEqualSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_EQ;
}
bool d128_isUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) == CMP754_UNORDERED;
}
bool d128_isOrderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_UNORDERED;
}
bool d128_isNotGreaterSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_GT;
}
bool d128_isNotLessSignaling_ctx(D128 x, D128 y, Context *ctx) {
    return comparePartialSignaling754_ctx(x, y, ctx) != CMP754_LT;
}
bool d128_isGreaterUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_GT || r == CMP754_UNORDERED;
}
bool d128_isLessUnorderedSignaling_ctx(D128 x, D128 y, Context *ctx) {
    Comparison754 r = comparePartialSignaling754_ctx(x, y, ctx);
    return r == CMP754_LT || r == CMP754_UNORDERED;
}
