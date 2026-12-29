// Derived from LIBRARY/src/bid128_string.c and bid_internal.h of Intel's
// IntelRDFPMathLib20U4, rewritten for this library. Their license follows.
/*
Copyright (c) 2007-2025, Intel Corp.

All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

   * Redistributions of source code must retain the above copyright notice, this
     list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above copyright notice,
     this list of conditions and the following disclaimer in the documentation
     and/or other materials provided with the distribution.
   * Neither the name of Intel Corporation nor the names of its contributors
     may be used to endorse or promote products derived from this software
     without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED.
IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

// libbid's accepted grammar and its rounding, odd cases included (LIBBID_QUIRKS.md).

#include <stdbool.h>
#include <stddef.h>

#include "bid128_internal.h"
#include "bid_kernel.h" // divRemPow10_recip128, udiv128_pow10

BID_UINT128 d128bid_from_string(char *ps, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

enum { TO_NEAREST = 0, DOWN = 1, UP = 2, TO_ZERO = 3, TIES_AWAY = 4 };
enum { OVERFLOW = 0x08, UNDERFLOW = 0x10, INEXACT = 0x20 };
enum { BIAS = 6176, MAX_EXPON = 12287, DIGITS = 34, BUFFER = 100 };

#define SIGN_BIT 0x8000000000000000u
#define INF 0x7800000000000000u
#define QNAN 0x7c00000000000000u
#define SNAN 0x7e00000000000000u
#define TEN17 100000000000000000u

typedef unsigned __int128 u128;

static BID_UINT128 pack(uint64_t hi, uint64_t lo) {
    BID_UINT128 res = BID128_INIT_LOW_HIGH(lo, hi);
    return res;
}

static BID_UINT128 packCoeff(uint64_t sign, int expon, u128 coeff) {
    return pack(sign | ((uint64_t)expon << 49) | (uint64_t)(coeff >> 64), (uint64_t)coeff);
}

static u128 pow10_128(int n) {
    u128 p = 1;
    while (n-- > 0) {
        p *= 10;
    }
    return p;
}

// Whether s starts with the lower-case word, ignoring case.
static bool startsWith(const char *s, const char *word) {
    for (; *word != 0; s++, word++) {
        char c = (*s >= 'A' && *s <= 'Z') ? (char)(*s - 'A' + 'a') : *s;
        if (c != *word) {
            return false;
        }
    }
    return true;
}

static bool isInfinity(const char *s) {
    return startsWith(s, "inf") && (s[3] == 0 || (startsWith(s + 3, "inity") && s[8] == 0));
}

static bool isDigit(char c) { return c >= '0' && c <= '9'; }

// handle_UF_128: a biased exponent below 0.
static BID_UINT128 underflow(uint64_t sign, int expon, u128 coeff, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    bool up = (sign != 0) ? (rnd == DOWN) : (rnd == UP);
    if (expon + DIGITS < 0) {
        // Also raised for a zero coefficient, which is not inexact.
        *pfpsf |= UNDERFLOW | INEXACT;
        return pack(sign, up);
    }
    u128 ten = pow10_128(-expon);
    uint64_t q0, q1, r0, r1; // -expon from 1 to 34, coeff below 10^35: the quotient is below 2^120
    divRemPow10_recip128(&q0, &q1, &r0, &r1, (uint64_t)coeff, (uint64_t)(coeff >> 64), -expon);
    u128 rem = ((u128)r1 << 64) | r0;
    u128 q = ((u128)q1 << 64) | q0;
    if (up) {
        q += (rem != 0);
    } else if (rnd == TO_NEAREST) {
        q += (rem > ten / 2) || (rem == ten / 2 && (q & 1) != 0);
    } else if (rnd == TIES_AWAY) {
        q += (rem >= ten / 2);
    }
    // An inexact flag the caller already had counts as inexact here.
    if ((*pfpsf & INEXACT) != 0) {
        *pfpsf |= UNDERFLOW;
    } else if (rem != 0) {
        *pfpsf |= UNDERFLOW | INEXACT;
    }
    return packCoeff(sign, 0, q);
}

// bid_get_BID128: coeff <= 10^34, biased exponent in any range.
BID_UINT128 d128bid_getBid128(uint64_t sign, int expon, u128 coeff, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    const u128 ten33 = (u128)TEN17 * (TEN17 / 10);
    if (coeff == ten33 * 10) {
        expon++;
        coeff = ten33;
    }
    if (expon < 0) {
        return underflow(sign, expon, coeff, rnd, pfpsf);
    }
    if (expon > MAX_EXPON) {
        if (expon - DIGITS <= MAX_EXPON) {
            while (coeff < ten33 && expon > MAX_EXPON) {
                coeff *= 10;
                expon--;
            }
        }
        if (expon > MAX_EXPON) {
            if (coeff == 0) {
                return packCoeff(sign, MAX_EXPON, 0);
            }
            *pfpsf |= OVERFLOW | INEXACT;
            if (rnd == TO_ZERO || ((sign != 0) ? (rnd == UP) : (rnd == DOWN))) {
                return packCoeff(sign, MAX_EXPON, ten33 * 10 - 1);
            }
            return pack(sign | INF, 0);
        }
    }
    return packCoeff(sign, expon, coeff);
}

BID_UINT128 d128bid_from_string(char *ps, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (ps == NULL) {
        return pack(QNAN, 0);
    }
    while (*ps == ' ' || *ps == '\t') {
        ps++;
    }
    char c = *ps;
    if (c != '.' && c != '-' && c != '+' && !isDigit(c)) {
        if (isInfinity(ps)) {
            return pack(INF, 0);
        }
        return pack(startsWith(ps, "snan") ? SNAN : QNAN, 0);
    }
    // One character, of any kind allowed above, before the word.
    if (isInfinity(ps + 1)) {
        return pack((c == '+') ? INF : (c == '-') ? (SIGN_BIT | INF) : QNAN, 0);
    }
    uint64_t sign = (c == '-') ? SIGN_BIT : 0;
    if (startsWith(ps + 1, "snan")) {
        return pack(sign | SNAN, 0);
    }
    if (c == '-' || c == '+') {
        ps++;
    }
    if (*ps != '.' && !isDigit(*ps)) {
        return pack(sign | QNAN, 0);
    }
    bool point = false;
    if (*ps == '.') {
        point = true;
        ps++;
    }

    // Leading zeros; those after the point are counted.
    uint64_t pointZeros = 0;
    while (*ps == '0') {
        ps++;
        pointZeros += point;
        if (*ps == '.') {
            if (point) {
                return pack(sign | QNAN, 0);
            }
            point = true;
            if (ps[1] == 0) {
                return packCoeff(sign, BIAS, 0);
            }
            ps++;
        } else if (*ps == 0) {
            return packCoeff(sign, BIAS - (int)((pointZeros > BIAS) ? BIAS : pointZeros), 0);
        }
    }

    // Digits: 100 are kept, and nonzero ones past the 34th make the result inexact.
    char buffer[BUFFER];
    int before = 0, total = 0;
    bool inexact = false, sticky = false;
    for (;;) {
        char d = *ps;
        while (isDigit(d) && total < DIGITS) {
            buffer[total++] = d;
            d = *++ps;
        }
        while (isDigit(d)) {
            if (total < BUFFER) {
                buffer[total] = d;
            }
            if (d > '0') {
                inexact = true;
                sticky |= (total >= BUFFER);
            }
            total++;
            d = *++ps;
        }
        if (d != '.' || point) {
            break;
        }
        point = true;
        before = total;
        ps++;
    }
    if (!point) {
        before = total;
    }

    int expon = 0;
    if (*ps != 0) {
        if (*ps != 'e' && *ps != 'E') {
            return pack(QNAN, 0);
        }
        ps++;
        if (!isDigit(*ps) && ((*ps != '+' && *ps != '-') || !isDigit(ps[1]))) {
            return pack(QNAN, 0);
        }
        bool negative = (*ps == '-');
        if (*ps == '-' || *ps == '+') {
            ps++;
        }
        expon = *ps++ - '0';
        if (expon == 0) {
            while (*ps == '0') {
                ps++;
            }
        }
        // At most seven digits are read; whatever follows is ignored.
        for (int i = 1; isDigit(*ps) && i < 7; i++, ps++) {
            expon = expon * 10 + (*ps - '0');
        }
        if (negative) {
            expon = -expon;
        }
    }

    int kept = (total < DIGITS) ? total : DIGITS;
    // In two halves of at most 17 digits, so that most of it is 64-bit arithmetic.
    int first = (kept > 17) ? kept - 17 : kept;
    uint64_t high = 0, low = 0;
    for (int i = 0; i < first; i++) {
        high = high * 10 + (unsigned)(buffer[i] - '0');
    }
    for (int i = first; i < kept; i++) {
        low = low * 10 + (unsigned)(buffer[i] - '0');
    }
    u128 coeff = (kept > 17) ? (u128)high * TEN17 + low : high;
    if (total <= DIGITS) {
        expon += BIAS - (total - before) - (int)pointZeros;
        return d128bid_getBid128(sign, expon, coeff, rnd_mode, pfpsf);
    }

    expon += before + BIAS - DIGITS - (int)pointZeros;
    int stop = (total < BUFFER) ? total : BUFFER;
    bool any = sticky;       // a nonzero digit after the 34th
    bool anyMore = sticky;   // a nonzero digit after the 35th
    for (int i = DIGITS; i < stop; i++) {
        any |= (buffer[i] > '0');
        anyMore |= (buffer[i] > '0' && i > DIGITS);
    }
    char next = buffer[DIGITS];
    bool carry = false;
    switch (rnd_mode) {
    case TO_NEAREST:
        carry = (next > '4');
        if (expon < 0) {
            carry = any;
        } else if (next == '5' && (coeff & 1) == 0 && !sticky) {
            carry = anyMore;
        }
        break;
    case DOWN:
        carry = (sign != 0) && any;
        break;
    case UP:
        carry = (sign == 0) && any;
        break;
    case TIES_AWAY:
        carry = (expon < 0) ? any : (next > '4');
        break;
    default:
        break;
    }
    if (expon < 0) {
        // One more digit is kept, so that the carry only marks the result inexact.
        uint64_t rem17, high = udiv128_pow10(&rem17, (uint64_t)(coeff >> 64), (uint64_t)coeff, 17);
        if (expon > -DIGITS) {
            coeff *= 10;
            expon--;
        }
        if (expon == -DIGITS && high > TEN17 / 2) {
            carry = false;
        }
    }
    coeff += carry;
    if (inexact) {
        *pfpsf |= INEXACT;
    }
    return d128bid_getBid128(sign, expon, coeff, rnd_mode, pfpsf);
}
