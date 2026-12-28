// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "decimal.h"

#include <string.h>
#include <strings.h>

typedef unsigned __int128 U128;

enum { MAX_DIGITS = 34, Q_MIN = -6176, Q_MAX = 6111, BIAS = 6176 };
static const uint64_t NEGATIVE = 1ull << 63;
static const uint64_t INFINITY_HIGH = 0x7800000000000000;
static const uint64_t QNAN_HIGH = 0x7c00000000000000, SNAN_HIGH = 0x7e00000000000000;

int flags_exceptionLetters(const Flags *f, char *out) {
    static const struct { char letter; Exception754 e; } all[] = {
        {'x', EXC754_INEXACT}, {'u', EXC754_UNDERFLOW}, {'o', EXC754_OVERFLOW},
        {'z', EXC754_DIVISION_BY_ZERO}, {'i', EXC754_INVALID_OPERATION}};
    int n = 0;
    for (int i = 0; i < 5; i++)
        if (flags_isSet(f, all[i].e)) out[n++] = all[i].letter;
    out[n] = 0;
    return n;
}

static D128 bits(uint64_t high, U128 low) {
    D128 d;
    d.w[BID_HIGH_128W] = high | (uint64_t)(low >> 64);
    d.w[BID_LOW_128W] = (uint64_t)low;
    return d;
}

static uint64_t high(D128 x) { return x.w[BID_HIGH_128W]; }

D128 dec_nan(bool signaling) { return bits(signaling ? SNAN_HIGH : QNAN_HIGH, 0); }

static U128 value_of(const char *digits, int n) {
    U128 v = 0;
    for (int i = 0; i < n; i++) v = v * 10 + (digits[i] - '0');
    return v;
}

// digits * 10^q, rounded once. `digits` has no leading zeros; none at all is zero.
static D128 finish(bool negative, const char *digits, int n, long q, Context *ctx) {
    uint64_t sign = negative ? NEGATIVE : 0;
    if (n == 0) {
        q = q < Q_MIN ? Q_MIN : q > Q_MAX ? Q_MAX : q;
        return bits(sign | (uint64_t)(q + BIAS) << 49, 0);
    }
    bool tiny = q + n - 1 < Q_MIN + MAX_DIGITS - 1;
    long drop = n > MAX_DIGITS ? n - MAX_DIGITS : 0;
    if (q + drop < Q_MIN) drop = Q_MIN - q;
    U128 c;
    if (drop > 0) {
        c = drop < n ? value_of(digits, (int)(n - drop)) : 0;
        int first = drop <= n ? digits[n - drop] - '0' : 0; // the first dropped digit
        bool rest = drop > n;
        for (long i = drop <= n ? n - drop + 1 : n; i < n; i++) rest |= digits[i] != '0';
        bool inexact = first != 0 || rest, up = false;
        switch (ctx->round) {
        case ROUND_TIES_TO_EVEN: up = first > 5 || (first == 5 && (rest || (c & 1))); break;
        case ROUND_TIES_TO_AWAY: up = first >= 5; break;
        case ROUND_TOWARD_POSITIVE: up = inexact && !negative; break;
        case ROUND_TOWARD_NEGATIVE: up = inexact && negative; break;
        default: break;
        }
        c += up;
        q += drop;
        if (inexact) {
            flags_set(ctx->flags, EXC754_INEXACT);
            if (tiny) flags_set(ctx->flags, EXC754_UNDERFLOW);
        }
        if (c == value_of("10000000000000000000000000000000000", 35)) {
            c /= 10;
            q++;
        }
    } else {
        c = value_of(digits, n);
    }
    U128 limit = value_of("10000000000000000000000000000000000", 35);
    if (c == 0) {
        if (q > Q_MAX) q = Q_MAX;
        return bits(sign | (uint64_t)(q + BIAS) << 49, 0);
    }
    while (q > Q_MAX && c * 10 < limit) {
        c *= 10;
        q--;
    }
    if (q > Q_MAX) {
        flags_set(ctx->flags, EXC754_OVERFLOW);
        flags_set(ctx->flags, EXC754_INEXACT);
        if (ctx->round == ROUND_TOWARD_ZERO || (ctx->round == ROUND_TOWARD_POSITIVE && negative) ||
            (ctx->round == ROUND_TOWARD_NEGATIVE && !negative))
            return bits(sign | (uint64_t)(Q_MAX + BIAS) << 49, limit - 1);
        return bits(sign | INFINITY_HIGH, 0);
    }
    return bits(sign | (uint64_t)(q + BIAS) << 49, c);
}

bool dec_parse(const char *s, Context *ctx, D128 *out) {
    bool negative = *s == '-';
    if (*s == '-' || *s == '+') s++;
    uint64_t sign = negative ? NEGATIVE : 0;
    if (strcasecmp(s, "inf") == 0 || strcasecmp(s, "infinity") == 0) {
        *out = bits(sign | INFINITY_HIGH, 0);
        return true;
    }
    bool signaling = *s == 's' || *s == 'S';
    const char *nan = s + signaling;
    if (strncasecmp(nan, "nan", 3) == 0) {
        nan += 3;
        while (*nan == '0') nan++;
        int n = (int)strspn(nan, "0123456789");
        if (nan[n] || n > MAX_DIGITS - 1) return false;
        *out = bits(sign | (signaling ? SNAN_HIGH : QNAN_HIGH), value_of(nan, n));
        return true;
    }
    char digits[512];
    int n = 0;
    long q = 0;
    bool point = false, any = false;
    for (; (*s >= '0' && *s <= '9') || (*s == '.' && !point); s++) {
        if (*s == '.') {
            point = true;
            continue;
        }
        any = true;
        if (point) q--;
        if (n == 0 && *s == '0') continue;
        demand("too many digits", n < (int)sizeof digits);
        digits[n++] = *s;
    }
    if (!any) return false;
    if (*s == 'e' || *s == 'E') {
        char *end;
        if (s[1] == 0 || strchr("+-0123456789", s[1]) == NULL) return false;
        long e = strtol(s + 1, &end, 10);
        if (end == s + 1) return false;
        if (e > 1000000000) e = 1000000000;
        if (e < -1000000000) e = -1000000000;
        q += e;
        s = end;
    }
    if (*s) return false;
    *out = finish(negative, digits, n, q, ctx);
    return true;
}

// Three digits from a declet, as in IEEE 754-2019, table 3.3.
static int declet(int d) {
#define B(i) (d >> (i) & 1)
#define TOP (4 * B(9) + 2 * B(8) + B(7))
#define MID (4 * B(6) + 2 * B(5) + B(4))
    int a = TOP, b = MID, c = 4 * B(2) + 2 * B(1) + B(0);
    if (B(3)) switch (2 * B(2) + B(1)) {
    case 0: c = 8 + B(0); break;
    case 1: b = 8 + B(4); c = 4 * B(6) + 2 * B(5) + B(0); break;
    case 2: a = 8 + B(7); c = 4 * B(9) + 2 * B(8) + B(0); break;
    default:
        switch (2 * B(6) + B(5)) {
        case 0: a = 8 + B(7); b = 8 + B(4); c = 4 * B(9) + 2 * B(8) + B(0); break;
        case 1: a = 8 + B(7); b = 4 * B(9) + 2 * B(8) + B(4); c = 8 + B(0); break;
        case 2: b = 8 + B(4); c = 8 + B(0); break;
        default: a = 8 + B(7); b = 8 + B(4); c = 8 + B(0); break;
        }
    }
    return 100 * a + 10 * b + c;
}

bool dec_from_dpd_hex(const char *s, D128 *out) {
    if (strlen(s) != 33 || s[0] != '#' || strspn(s + 1, "0123456789abcdefABCDEF") != 32) return false;
    U128 v = 0;
    for (int i = 1; i < 33; i++) {
        int c = s[i] | 32;
        v = v << 4 | (unsigned)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    uint64_t sign = (uint64_t)(v >> 127) << 63;
    int g = (int)(v >> 122) & 31; // the combination field's first five bits
    U128 c = 0;
    for (int i = 10; i >= 0; i--) c = c * 1000 + (unsigned)declet((int)(v >> (10 * i)) & 1023);
    if (g == 30) {
        *out = bits(sign | INFINITY_HIGH, 0);
        return true;
    }
    if (g == 31) {
        *out = bits(sign | ((v >> 121) & 1 ? SNAN_HIGH : QNAN_HIGH), c);
        return true;
    }
    int top = g < 24 ? g >> 3 : g >> 1 & 3, lead = g < 24 ? g & 7 : 8 + (g & 1);
    c += (U128)lead * value_of("1000000000000000000000000000000000", 34);
    uint64_t e = (uint64_t)top << 12 | ((uint64_t)(v >> 110) & 4095);
    *out = bits(sign | e << 49, c);
    return true;
}

static U128 coefficient(D128 x) {
    return (U128)(high(x) & 0x1ffffffffffff) << 64 | x.w[BID_LOW_128W];
}

bool d128_bitwiseEQ(D128 x, D128 y) { return x.w[0] == y.w[0] && x.w[1] == y.w[1]; }
bool d128_isFinite(D128 x) { return (high(x) & INFINITY_HIGH) != INFINITY_HIGH; }
bool dec_is_nan(D128 x) { return (high(x) & QNAN_HIGH) == QNAN_HIGH; }
bool dec_is_zero(D128 x) { return d128_isFinite(x) && coefficient(x) == 0; }
bool dec_is_negative(D128 x) { return high(x) >> 63; }

static int digits_of(D128 x, char *out) {
    char t[40];
    int n = 0;
    for (U128 c = coefficient(x); c; c /= 10) t[n++] = '0' + (int)(c % 10);
    for (int i = 0; i < n; i++) out[i] = t[n - 1 - i];
    return n;
}

long dec_exponent(D128 x) { return (long)(high(x) >> 49 & 0x3fff) - BIAS; }

bool d128_isNormal(D128 x) {
    char t[40];
    int n = digits_of(x, t);
    return d128_isFinite(x) && n > 0 && dec_exponent(x) + n - 1 >= Q_MIN + MAX_DIGITS - 1;
}

D128 dec_scale(D128 x, int by, Context *ctx) {
    char t[40];
    if (!d128_isFinite(x)) return x;
    int n = digits_of(x, t);
    return finish(dec_is_negative(x), t, n, dec_exponent(x) + by, ctx);
}

bool dec_is_snan(D128 x) { return (high(x) & SNAN_HIGH) == SNAN_HIGH; }
bool dec_is_inf(D128 x) { return !d128_isFinite(x) && !dec_is_nan(x); }

bool dec_same_magnitude(D128 x, D128 y) {
    if (!d128_isFinite(x) || !d128_isFinite(y)) return dec_is_inf(x) && dec_is_inf(y);
    U128 a = coefficient(x), b = coefficient(y);
    long ae = dec_exponent(x), be = dec_exponent(y);
    if (a == 0 || b == 0) return a == b;
    for (; a % 10 == 0; a /= 10) ae++;
    for (; b % 10 == 0; b /= 10) be++;
    return a == b && ae == be;
}
