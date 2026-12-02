// SPDX-License-Identifier: MIT
#include "D128Parse.h"

#include <stddef.h> // NULL
#include <stdint.h>

#include "D128Constants.h" // ascii_*
#include "D48.h"           // D48, d48_fromSignQExp_160 (d48_parse)
#include "U320Mul.h"       // mulPow10_320 (d48_parse)
#include "Finalize.h"      // finalize_128_ctxnull
#include "ParseStatus.h"   // PARSE_STATUS_*
#include "Residue.h"       // residueFromDecimalDigit, residueMerge
#include "Tier0.h"         // ushr_64_64
#include "U128Arith.h"     // mul_128_128x128, add_128_128x128
#include "MulPow10.h"      // mulPow10_128_128
#include "Round05Up.h"

// MARK: - Parse result packets
//

// Top-level parse outcome. value is a quiet NaN whenever status != SUCCESS.
typedef struct {
    ParseStatus status;
    D128 value;
} D128ParseResult;

// Shared finite-value outcome, decomposed but not yet finalized/packed.
typedef struct {
    ParseStatus status;
    bool sign;
    int qExp;
    U128 coeff;
    Residue residue;
} FiniteParseResult;

static D128ParseResult D128ParseResult_success(D128 value) {
    D128ParseResult r = {.status = PARSE_STATUS_SUCCESS, .value = value};
    return r;
}

static D128ParseResult D128ParseResult_failure(ParseStatus status) {
    D128ParseResult r = {.status = status, .value = D128_QNAN0};
    return r;
}

static FiniteParseResult FiniteParseResult_failure(ParseStatus status) {
    U128 zero = {.dw0 = 0, .dw1 = 0};
    FiniteParseResult r = {.status = status, .sign = false, .qExp = 0,
                           .coeff = zero, .residue = RESIDUE_EXACT};
    return r;
}

static int imax(int a, int b) { return (a > b) ? a : b; }

// MARK: - Byte cursor

// A forward cursor over a NUL-terminated string; reads return 0 at the end (and
// stay there), matching the Swift iterator's nil -> 0 behavior.
typedef struct {
    const char *p;
} Txt;

static D128ParseResult parseDec34_ctxnull(Txt *txt, Context *ctxnull);
static D128ParseResult parseInfinityText(bool sign, uint8_t chFirst, Txt *txt);
static D128ParseResult parseNanText(bool sign, uint8_t chFirst, Txt *txt);
static FiniteParseResult parseFiniteValueText(bool sign, uint8_t chFirst, Txt *txt,
                                              int maxDigitLen);

static uint8_t txt_nextChar(Txt *t) {
    uint8_t c = (uint8_t)*(t->p);
    if (c != 0) { t->p += 1; }
    return c;
}

static uint8_t txt_nextCharLowercase(Txt *t) {
    uint8_t c = (uint8_t)*(t->p);
    if (c != 0) {
        t->p += 1;
        return (uint8_t)(c | 0x20);
    }
    return 0;
}

// MARK: - Infinity / NaN parsers

// Packed lowercase bytes of "infinity", byte 0 = 'i' in the low 8 bits.
static const int64_t infinityBytes =
    (int64_t)ascii_i | ((int64_t)ascii_n << 8) | ((int64_t)ascii_f << 16) | ((int64_t)ascii_i << 24)
    | ((int64_t)ascii_n << 32) | ((int64_t)ascii_i << 40) | ((int64_t)ascii_t << 48)
    | ((int64_t)ascii_y << 56);

// MARK: - Boundary API

bool d128_parse_ctxnull(const char *s, Context *ctxnull, D128 *out) {
    Txt txt = {.p = s};
    D128ParseResult r = parseDec34_ctxnull(&txt, ctxnull);
    if (r.status == PARSE_STATUS_SUCCESS) {
        *out = r.value;
        return true;
    }
    verify("", d128_isNAN(r.value));
    (void)ctxSignalInvalidOperation_ctxnull(ctxnull, INVALID_CAUSE_PARSE_MALFORMED, D128_QNAN0);
    return false;
}

bool d128_parse(const char *s, D128 *out) {
    return d128_parse_ctxnull(s, NULL, out);
}

bool d128_parse_ctx(const char *s, Context *ctx, D128 *out) {
    return d128_parse_ctxnull(s, ctx, out);
}

D128 d128_parseOrNaN(const char *s) {
    D128 out;
    if (d128_parse(s, &out)) {
        return out;
    }
    return D128_QNAN0;
}

// MARK: - D48 parse (exact <= 48-digit coefficient form)

// Parse a `D48` exactly: an optional sign, digits with at most one '.', an
// optional exponent; at most 48 significant digits. Traps on malformed or
// inexact input. A zero parses to D48_ZERO (no -0).
D48 d48_parse(const char *s) {
    const char *p = s;
    bool sign = false;
    if ((*p == '+') || (*p == '-')) {
        sign = *p == '-';
        p += 1;
    }
    U320 coeff = u320_fromDw0(0);
    int sigDigits = 0;
    bool anyDigit = false;
    int fracDigits = 0;
    bool hasDot = false;
    while (*p != '\0') {
        char ch = *p;
        if ((ch >= '0') && (ch <= '9')) {
            anyDigit = true;
            if (hasDot) { fracDigits += 1; }
            if (!isZero_bool_320(coeff) || (ch != '0')) { sigDigits += 1; }
            if (sigDigits > 48) { impossible("D48 parse: more than 48 significant digits"); }
            coeff = add_320_320x64(mulPow10_320(coeff, 1), (int64_t)(ch - '0'));
        } else if ((ch == '.') && !hasDot) {
            hasDot = true;
        } else {
            break;
        }
        p += 1;
    }
    if (!anyDigit) { impossible("D48 parse error"); }
    int exp = 0;
    if ((*p == 'e') || (*p == 'E')) {
        p += 1;
        bool expSign = false;
        if ((*p == '+') || (*p == '-')) {
            expSign = *p == '-';
            p += 1;
        }
        const char *start = p;
        while ((*p >= '0') && (*p <= '9')) {
            exp = exp * 10 + (*p - '0');
            if (exp > 1000000000) { impossible("D48 parse: exponent out of range"); }
            p += 1;
        }
        if (p == start) { impossible("D48 parse error"); }
        if (expSign) { exp = -exp; }
    }
    if (*p != '\0') { impossible("D48 parse error"); }
    if (isZero_bool_320(coeff)) { return D48_ZERO; } // the internal domain has no -0
    return d48_fromSignQExp_160(sign, exp - fracDigits, u320_toU192(coeff));
}

static D128ParseResult parseDec34_ctxnull(Txt *txt, Context *ctxnull) {
    uint8_t chFirst = txt_nextChar(txt);
    uint8_t ch = chFirst;
    bool sign = ch == ascii_minus;
    if (ch == ascii_plus || ch == ascii_minus) {
        ch = txt_nextChar(txt);
    }
    if ((ch >= ascii_0 && ch <= ascii_9) || ch == ascii_dot) {
        FiniteParseResult r = parseFiniteValueText(sign, ch, txt, 34);
        if (r.status == PARSE_STATUS_SUCCESS) {
            Round rounding = (ctxnull != NULL) ? ctxnull->round : ROUND_TIES_TO_EVEN;
            D128 value;
            if (rounding == ROUND_05_UP) {
                // Cold route: toward zero, then fix the last digit (Round05Up.h).
                Flags local = flags_make();
                Context tz = context_make(ROUND_TOWARD_ZERO, &local);
                D128 t = finalize_128_ctxnull(r.sign, r.qExp, r.coeff, r.residue, ROUND_TOWARD_ZERO, &tz);
                value = round05Up_finish_ctxnull(t, &local, ctxnull);
            } else {
                value = finalize_128_ctxnull(r.sign, r.qExp, r.coeff, r.residue, rounding, ctxnull);
            }
            return D128ParseResult_success(value);
        }
        return D128ParseResult_failure(r.status);
    }
    uint8_t chLower = (uint8_t)(ch | 0x20);
    if (chLower == ascii_i) {
        return parseInfinityText(sign, ch, txt);
    }
    if (chLower == ascii_n || chLower == ascii_s || chLower == ascii_q) {
        return parseNanText(sign, ch, txt);
    }
    if (chFirst == 0) {
        return D128ParseResult_failure(PARSE_STATUS_EMPTY_STRING);
    }
    return D128ParseResult_failure(PARSE_STATUS_INVALID_FORMAT);
}

static D128ParseResult parseInfinityText(bool sign, uint8_t chFirst, Txt *txt) {
    uint8_t ch = (uint8_t)(chFirst | 0x20);
    uint8_t chPrev = 0;
    int i = 0;
    while (i < 8) {
        uint8_t target = (uint8_t)(ushr_64_64(infinityBytes, i << 3) & 0x7F);
        if (ch != target) {
            if (ch == 0) {
                break;
            } else {
                return D128ParseResult_failure(PARSE_STATUS_FAILURE_PARSING_INFINITY);
            }
        }
        chPrev = ch;
        ch = txt_nextCharLowercase(txt);
        i += 1;
    }
    if (ch != 0 || (chPrev != ascii_f && chPrev != ascii_y)) {
        return D128ParseResult_failure(PARSE_STATUS_FAILURE_PARSING_INFINITY);
    }
    return D128ParseResult_success(d128_infinity(sign));
}

// Parse `NaN`, `qNaN` or `sNaN` (case-insensitive) with an optional decimal
// payload. The payload may be written bare (`NaN123`) or parenthesised
// (`NaN(123)`); the two spellings produce bit-identical values.
//
// The parenthesised form is positional and balanced: the `(` must follow the
// word immediately, at least one digit must appear, and the `)` must be the
// last character of the input. So `NaN()`, `NaN(1`, `NaN(1]`, `NaN(1)2(3)`
// and `NaN (1)` are all rejected, and `NaN[1]` / `NaN{1}` are not this form
// at all. The payload alphabet stays decimal digits -- this is a
// paren-tolerant spelling of our own payload syntax, not C `strtod`'s
// `NAN(n-char-sequence)`, which reads letters and underscores too.
//
// Rendering never emits parentheses: `NaN(123)` prints back as `NaN123`.
static D128ParseResult parseNanText(bool sign, uint8_t chFirst, Txt *txt) {
    // strtod also accepts "NAN()" and stops early on "NAN(1"; we do neither, and it never
    // round-trips: printf emits bare "nan". The legacy base skipped brackets ANYWHERE,
    // so it read "NaN(1)2(3)" as payload 123 -- that is not this form and stays
    // rejected.
    uint8_t ch = (uint8_t)(chFirst | 0x20);
    bool hasS = ch == ascii_s;
    bool hasQ = ch == ascii_q;
    if (hasS || hasQ) {
        ch = txt_nextCharLowercase(txt);
    }
    if (ch != ascii_n || txt_nextCharLowercase(txt) != ascii_a || txt_nextCharLowercase(txt) != ascii_n) {
        return D128ParseResult_failure(PARSE_STATUS_FAILURE_PARSING_NAN);
    }
    int64_t accumulator = 0;
    int64_t first19accumulator = 0;
    int remainingDigitCount = 0;
    ch = txt_nextChar(txt);
    bool hasParen = ch == ascii_lParen;
    if (hasParen) {
        ch = txt_nextChar(txt);
    }
    int payloadDigitCount = 0;
    // The loop stops ON the first non-digit rather than failing there, so the
    // terminating character is available to the balance check below.
    while (ch >= ascii_0 && ch <= ascii_9) {
        if (payloadDigitCount < 33) {
            int d = ch - ascii_0;
            if (payloadDigitCount < 19) {
                accumulator = accumulator * 10 + d;
            } else if (payloadDigitCount == 19) {
                first19accumulator = accumulator;
                accumulator = d;
                remainingDigitCount = 1;
            } else {
                accumulator = accumulator * 10 + d;
                remainingDigitCount += 1;
            }
        } else {
            accumulator = 0;
            first19accumulator = 0;
            remainingDigitCount = 0;
        }
        payloadDigitCount += 1;
        ch = txt_nextChar(txt);
    }
    if (hasParen) {
        // at least one digit, and the ')' must be the last character of the input
        if (payloadDigitCount == 0 || ch != ascii_rParen || txt_nextChar(txt) != 0) {
            return D128ParseResult_failure(PARSE_STATUS_FAILURE_PARSING_NAN);
        }
    } else if (ch != 0) {
        // unchanged: a bare payload runs to end of input
        return D128ParseResult_failure(PARSE_STATUS_FAILURE_PARSING_NAN);
    }
    U128 payload = {0};
    if (first19accumulator == 0) {
        payload.dw0 = accumulator;
        payload.dw1 = 0;
    } else {
        payload = mulPow10_128_128(first19accumulator, 0, remainingDigitCount);
        payload = add_128_128x128(payload.dw0, payload.dw1, accumulator, 0);
    }
    return D128ParseResult_success(d128_nan_64x64(sign, hasS, payload.dw0, payload.dw1));
}

static FiniteParseResult parseFiniteValueText(bool sign, uint8_t chFirst, Txt *txt,
                                              int maxDigitLen) {
    Residue residue = RESIDUE_EXACT;
    bool hasCoefficientDigit = false;
    int significantDigitCount = 0;
    bool hasDot = false;
    bool expSign = false;

    uint8_t ch = chFirst;
    verify("", ch != 0);

    uint8_t chPrev = 0; // for underbar checking

    int fractionalDigitCount = 0;
    int exp = 0;
    int64_t accumulator = 0;
    int64_t first19accumulator = 0;
    int remainingDigitCount = 0;

    while ((ch >= ascii_0 && ch <= ascii_9) || ch == ascii_dot || ch == ascii_underbar) {
        if (ch >= ascii_0 && ch <= ascii_9) {
            int d = ch - ascii_0;
            hasCoefficientDigit = true;
            // count while flushing leading zeros
            significantDigitCount += ((significantDigitCount + d) == 0) ? 0 : 1;
            if (significantDigitCount < maxDigitLen + 1) {
                if (significantDigitCount < 20) {
                    accumulator = accumulator * 10 + d;
                } else if (significantDigitCount == 20) {
                    first19accumulator = accumulator;
                    accumulator = d;
                    remainingDigitCount = 1;
                } else {
                    accumulator = accumulator * 10 + d;
                    remainingDigitCount += 1;
                }
            } else if (significantDigitCount == maxDigitLen + 1) {
                residue = residueFromDecimalDigit(d);
            } else {
                residue = residueMerge(residue, residueFromDecimalDigit(d));
            }
            fractionalDigitCount += (hasDot) ? 1 : 0;

        } else if (ch == ascii_dot) {
            if (hasDot) {
                return FiniteParseResult_failure(PARSE_STATUS_DOUBLE_DOT);
            }
            if (chPrev == ascii_underbar) {
                return FiniteParseResult_failure(PARSE_STATUS_INVALID_UNDERSCORE_LOCATION);
            }
            hasDot = true;

        } else if (ch == ascii_underbar) {
            // valid only as a digit separator
            if (chPrev < ascii_0 || chPrev > ascii_9) {
                return FiniteParseResult_failure(PARSE_STATUS_INVALID_UNDERSCORE_LOCATION);
            }

        } else {
            impossible("cannot be here");
        }
        chPrev = ch;
        ch = txt_nextChar(txt);
    }
    // finished with coefficient chars, if any
    if (!hasCoefficientDigit) {
        return FiniteParseResult_failure(PARSE_STATUS_NO_COEFFICIENT_DIGIT);
    }
    if (chPrev == ascii_underbar) {
        return FiniteParseResult_failure(PARSE_STATUS_INVALID_UNDERSCORE_LOCATION);
    }
    // we have at least one coefficient digit
    if ((ch | 0x20) == ascii_e) {
        // 'E' or 'e' found
        if (chPrev == ascii_underbar) { return FiniteParseResult_failure(PARSE_STATUS_INVALID_UNDERSCORE_LOCATION); }
        chPrev = ch;
        ch = txt_nextChar(txt);
        if (ch == ascii_minus || ch == ascii_plus) {
            expSign = ch == ascii_minus;
            ch = txt_nextChar(txt);
        }
        bool hasExpDigit = false;
        int64_t expSignificantDigitCount = 0;
        while ((ch >= ascii_0 && ch <= ascii_9) || ch == ascii_underbar) {
            if (ch >= ascii_0 && ch <= ascii_9) {
                hasExpDigit = true;
                int eDigit = ch - ascii_0;
                expSignificantDigitCount += ((expSignificantDigitCount | (int64_t)eDigit) == 0) ? 0 : 1;
                exp = exp * 10 + (int)(ch - ascii_0);
            } else {
                if (chPrev < ascii_0 || chPrev > ascii_9) {
                    return FiniteParseResult_failure(PARSE_STATUS_INVALID_UNDERSCORE_LOCATION);
                }
            }
            chPrev = ch;
            ch = txt_nextChar(txt);
        }
        if (chPrev == ascii_underbar) { return FiniteParseResult_failure(PARSE_STATUS_INVALID_UNDERSCORE_LOCATION); }
        if (!hasExpDigit) {
            return FiniteParseResult_failure(PARSE_STATUS_NO_EXPONENT_DIGIT);
        }
        // clamp exp to 9999 once after the loop
        if (expSignificantDigitCount > 4) {
            exp = 9999;
        }
    }
    if (ch != 0) {
        return FiniteParseResult_failure(PARSE_STATUS_UNEXPECTED_CHAR);
    }

    int signedExp = (expSign) ? -exp : exp;
    int qExp = signedExp - fractionalDigitCount + imax(0, significantDigitCount - maxDigitLen);

    U128 coeff = {0};
    if (first19accumulator == 0) {
        coeff.dw0 = accumulator;
        coeff.dw1 = 0;
    } else {
        coeff = mulPow10_128_128(first19accumulator, 0, remainingDigitCount);
        coeff = add_128_128x128(coeff.dw0, coeff.dw1, accumulator, 0);
    }

    FiniteParseResult r = {.status = PARSE_STATUS_SUCCESS, .sign = sign, .qExp = qExp,
                           .coeff = coeff, .residue = residue};
    return r;
}
