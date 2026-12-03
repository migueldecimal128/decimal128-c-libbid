// Derived from LIBRARY/src/bid64_to_bid128.c, bid32_to_bid128.c and bid_internal.h of
// Intel's IntelRDFPMathLib20U4, rewritten for this library. Their license follows.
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

// Conversions between decimal128 and decimal32, decimal64 and DPD, and the operations
// that mix decimal64 and decimal128.

#include "bid_kernel.h"

#include "bid_dpd_table.h"

typedef unsigned long long BID_UINT64;
typedef unsigned int BID_UINT32;
typedef unsigned __int128 u128;

enum { TO_NEAREST = 0, DOWN = 1, UP = 2, TO_ZERO = 3, TIES_AWAY = 4 };
enum { INVALID = 0x01, OVERFLOW = 0x08, UNDERFLOW = 0x10, INEXACT = 0x20 };
enum { BIAS_128 = 6176 };

#define SIGN_BIT 0x8000000000000000u
#define TEN18 1000000000000000000u
#define TEN9 1000000000u

static BID_UINT128 pack(uint64_t sign, int expon, u128 coeff) {
    BID_UINT128 res = {{(uint64_t)coeff, sign | ((uint64_t)expon << 49) | (uint64_t)(coeff >> 64)}};
    return res;
}

// To decimal128. A NaN's payload is moved to the top digits, and a signaling NaN
// becomes quiet and raises invalid.

BID_UINT128 d128bid_from_bid64(BID_UINT64 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_from_bid32(BID_UINT32 x, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_from_bid64(BID_UINT64 x, _IDEC_flags *pfpsf) {
    if ((x & 0x7800000000000000u) == 0x7800000000000000u) {
        bool isNaN = (x & 0x7c00000000000000u) == 0x7c00000000000000u;
        if ((x & 0x7e00000000000000u) == 0x7e00000000000000u) {
            *pfpsf |= INVALID;
        }
        uint64_t payload = x & 0x0003ffffffffffffu;
        if (!isNaN || payload >= 1000000000000000u) {
            payload = 0;
        }
        BID_UINT128 res = pack(0, 0, (u128)payload * TEN18);
        res.w[1] |= x & ((isNaN) ? 0xfc00000000000000u : 0xf800000000000000u);
        return res;
    }
    int expon = (int)(x >> 53) & 0x3ff;
    uint64_t coeff = x & 0x001fffffffffffffu;
    if ((x & 0x6000000000000000u) == 0x6000000000000000u) {
        expon = (int)(x >> 51) & 0x3ff;
        coeff = (x & 0x0007ffffffffffffu) | 0x0020000000000000u;
        coeff = (coeff > 9999999999999999u) ? 0 : coeff;
    }
    return pack(x & SIGN_BIT, expon - 398 + BIAS_128, coeff);
}

BID_UINT128 d128bid_from_bid32(BID_UINT32 x, _IDEC_flags *pfpsf) {
    uint64_t wide = (uint64_t)x << 32;
    if ((x & 0x78000000u) == 0x78000000u) {
        bool isNaN = (x & 0x7c000000u) == 0x7c000000u;
        if ((x & 0x7e000000u) == 0x7e000000u) {
            *pfpsf |= INVALID;
        }
        uint32_t payload = x & 0x000fffffu;
        if (!isNaN || payload >= 1000000u) {
            payload = 0;
        }
        BID_UINT128 res = pack(0, 0, (u128)payload * TEN18 * TEN9);
        res.w[1] |= wide & ((isNaN) ? 0xfc00000000000000u : 0xf800000000000000u);
        return res;
    }
    int expon = (int)(x >> 23) & 0xff;
    uint32_t coeff = x & 0x007fffffu;
    if ((x & 0x60000000u) == 0x60000000u) {
        expon = (int)(x >> 21) & 0xff;
        coeff = (x & 0x001fffffu) | 0x00800000u;
        coeff = (coeff > 9999999u) ? 0 : coeff;
    }
    return pack(wide & SIGN_BIT, expon - 101 + BIAS_128, coeff);
}

// From decimal128.

typedef struct {
    int digits, bias, maxExpon;
} Format;

typedef struct {
    int expon;
    uint64_t coeff;
    bool infinite;
} Narrow;

static u128 pow10_128(int n) {
    u128 p = 1;
    while (n-- > 0) {
        p *= 10;
    }
    return p;
}

// Divides by 10^n and rounds a magnitude.
static u128 roundOff(u128 coeff, int n, bool sign, _IDEC_round rnd, bool *exact) {
    u128 ten = pow10_128(n);
    u128 q, rem;
    if ((n >= 1) && (n <= 34)) {
        uint64_t q0, q1, r0, r1;
        divRemPow10_recip128((uint64_t)coeff, (uint64_t)(coeff >> 64), n, &q0, &q1, &r0, &r1);
        q = ((u128)q1 << 64) | q0;
        rem = ((u128)r1 << 64) | r0;
    } else {
        q = coeff / ten;
        rem = coeff % ten;
    }
    *exact = (rem == 0);
    switch (rnd) {
    case TO_NEAREST:
        return q + ((rem > ten / 2) || (rem == ten / 2 && n > 0 && (q & 1) != 0));
    case DOWN:
        return q + (sign && rem != 0);
    case UP:
        return q + (!sign && rem != 0);
    case TIES_AWAY:
        return q + (n > 0 && rem >= ten / 2);
    default:
        return q;
    }
}

// Rounds a finite nonzero value to the format, as libbid.
static Narrow narrow(u128 coeff, int expon, bool sign, Format fmt, _IDEC_round rnd, _IDEC_flags *pfpsf) {
    Narrow r = {expon, 0, false};
    bool exact;
    const uint64_t most = (uint64_t)pow10_128(fmt.digits) - 1;
    if (coeff > most) {
        int extra = bid_digits(coeff) - fmt.digits;
        r.expon += extra;
        bool tiny = r.expon < 0;
        if (tiny && r.expon - extra + 35 >= 0) {
            extra -= r.expon;
            r.expon = 0;
        }
        // Further below, only the sign matters, and the last step decides.
        coeff = roundOff(coeff, extra, sign, rnd, &exact);
        if (!exact) {
            *pfpsf |= INEXACT | ((tiny) ? UNDERFLOW : 0);
        }
    }
    r.coeff = (uint64_t)coeff;
    if (r.coeff > most) {
        r.expon++;
        r.coeff = (most + 1) / 10;
    }
    if (r.expon < 0) {
        bool away = (sign) ? (rnd == DOWN) : (rnd == UP);
        if (r.expon + fmt.digits < 0) {
            *pfpsf |= UNDERFLOW | INEXACT;
            r.coeff = away;
        } else {
            r.coeff = (uint64_t)roundOff(r.coeff, -r.expon, sign, rnd, &exact);
            // An inexact flag the caller already had counts as inexact here.
            if ((*pfpsf & INEXACT) != 0) {
                *pfpsf |= UNDERFLOW;
            } else if (!exact) {
                *pfpsf |= UNDERFLOW | INEXACT;
            }
        }
        r.expon = 0;
        return r;
    }
    while (r.coeff <= most / 10 && r.expon > fmt.maxExpon) {
        r.coeff *= 10;
        r.expon--;
    }
    if (r.expon > fmt.maxExpon) {
        *pfpsf |= OVERFLOW | INEXACT;
        r.expon = fmt.maxExpon;
        r.coeff = most;
        r.infinite = !(rnd == TO_ZERO || ((sign) ? (rnd == UP) : (rnd == DOWN)));
    }
    return r;
}

static int clampExpon(int expon, int max) { return (expon < 0) ? 0 : (expon > max) ? max : expon; }

BID_UINT64 d128bid_to_bid64(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT32 d128bid_to_bid32(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT64 d128bid_to_bid64(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const Format fmt = {16, 398, 767};
    // Usually it fits as it is. Such an exponent rules out special values.
    unsigned e = (unsigned)((x.w[1] >> 49) & 0x3fff) - (unsigned)(BIAS_128 - fmt.bias);
    if (((x.w[1] & BID_HI49) == 0) && (x.w[0] < 10000000000000000u) && (e <= (unsigned)fmt.maxExpon)) {
        uint64_t s = x.w[1] & SIGN_BIT;
        return (x.w[0] < 0x0020000000000000u) ? s | ((uint64_t)e << 53) | x.w[0]
                                              : s | 0x6000000000000000u | ((uint64_t)e << 51) | (x.w[0] & 0x0007ffffffffffffu);
    }
    // Or it is rounded to 16 digits, and stays in range.
    if (bid_admit(x) && (rnd_mode < 5)) {
        u128 c = bid_coeff(x);
        int extra = bid_digits(c) - 16;
        unsigned e2 = e + (unsigned)extra;
        if ((extra > 0) && (e2 < (unsigned)fmt.maxExpon)) {
            uint64_t s = x.w[1] & SIGN_BIT;
            bool inexact;
            uint64_t q = (uint64_t)bid_dropDigits(c, extra, s != 0, shim_round(rnd_mode), &inexact);
            *pfpsf |= inexact ? INEXACT : 0;
            if (q == 10000000000000000u) {
                q = 1000000000000000u;
                e2++;
            }
            return (q < 0x0020000000000000u) ? s | ((uint64_t)e2 << 53) | q
                                             : s | 0x6000000000000000u | ((uint64_t)e2 << 51) | (q & 0x0007ffffffffffffu);
        }
    }
    x = bid_canonical(x);
    uint64_t sign = x.w[1] & SIGN_BIT;
    if (!bid_isFinite(x)) {
        u128 payload = ((u128)(x.w[1] & 0x00003fffffffffffu) << 64) | x.w[0];
        *pfpsf |= bid_isSNaN(x) ? INVALID : 0;
        return (x.w[1] & 0xfc00000000000000u) | (uint64_t)(payload / TEN18);
    }
    int expon = bid_qExp(x) + fmt.bias;
    if (bid_coeff(x) == 0) {
        return sign | ((uint64_t)clampExpon(expon, fmt.maxExpon) << 53);
    }
    u128 coeff = ((u128)(x.w[1] & 0x0001ffffffffffffu) << 64) | x.w[0];
    Narrow r = narrow(coeff, expon, sign != 0, fmt, rnd_mode, pfpsf);
    if (r.infinite) {
        return sign | 0x7800000000000000u;
    }
    if (r.coeff < 0x0020000000000000u) {
        return sign | ((uint64_t)r.expon << 53) | r.coeff;
    }
    return sign | 0x6000000000000000u | ((uint64_t)r.expon << 51) | (r.coeff & 0x0007ffffffffffffu);
}

BID_UINT32 d128bid_to_bid32(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const Format fmt = {7, 101, 191};
    x = bid_canonical(x);
    uint32_t sign = (uint32_t)(x.w[1] >> 32) & 0x80000000u;
    if (!bid_isFinite(x)) {
        u128 payload = ((u128)(x.w[1] & 0x00003fffffffffffu) << 64) | x.w[0];
        *pfpsf |= bid_isSNaN(x) ? INVALID : 0;
        return ((uint32_t)(x.w[1] >> 32) & 0xfc000000u) | (uint32_t)(payload / ((u128)TEN18 * TEN9));
    }
    int expon = bid_qExp(x) + fmt.bias;
    if (bid_coeff(x) == 0) {
        return sign | ((uint32_t)clampExpon(expon, fmt.maxExpon) << 23);
    }
    u128 coeff = ((u128)(x.w[1] & 0x0001ffffffffffffu) << 64) | x.w[0];
    Narrow r = narrow(coeff, expon, sign != 0, fmt, rnd_mode, pfpsf);
    if (r.infinite) {
        return sign | 0x78000000u;
    }
    if (r.coeff < 0x00800000u) {
        return sign | ((uint32_t)r.expon << 23) | (uint32_t)r.coeff;
    }
    return sign | 0x60000000u | ((uint32_t)r.expon << 21) | ((uint32_t)r.coeff & 0x001fffffu);
}

// DPD.

BID_UINT128 d128bid_to_dpd(BID_UINT128 x);
BID_UINT128 d128bid_from_dpd(BID_UINT128 x);

// Encode 0..999 into a 10-bit IEEE-754 DPD declet.
static int64_t dpdEncodeDeclet(int64_t n) {

    if (n == 0) { return 0; }

    int64_t q10 = (n * 205 >> 11);  // n / 10
    int64_t q100 = (n * 41 >> 12);   // n / 100

    int64_t d2 = q100;
    int64_t d1 = q10 - (q100 * 10);
    int64_t d0 = n - (q10 * 10);

    int64_t a = (d2 >> 3) & 1;
    int64_t b = (d2 >> 2) & 1;
    int64_t c = (d2 >> 1) & 1;
    int64_t d = d2 & 1;

    int64_t e = (d1 >> 3) & 1;
    int64_t f = (d1 >> 2) & 1;
    int64_t g = (d1 >> 1) & 1;
    int64_t h = d1 & 1;

    int64_t i = (d0 >> 3) & 1;
    int64_t j = (d0 >> 2) & 1;
    int64_t k = (d0 >> 1) & 1;
    int64_t m = d0 & 1;

    int64_t na = a ^ 1;
    int64_t ne = e ^ 1;
    int64_t ni = i ^ 1;

    int64_t p = b | ((a & j) | ((a & f) & i));
    int64_t q = c | ((a & k) | ((a & g) & i));
    int64_t r = d;
    int64_t s = (f & (na | ni)) | ((na & (e & j)) | (e & i));
    int64_t t = g | ((na & (e & k)) | (a & i));
    int64_t u = h;
    int64_t v = a | (e | i);
    int64_t w = a | ((e & i) | (ne & j));
    int64_t x = e | ((a & i) | (na & k));
    int64_t y = m;

    return (p << 9) | (q << 8) | (r << 7) | (s << 6)
        | (t << 5) | (u << 4) | (v << 3) | (w << 2)
        | (x << 1) | y;
}

// Below 10^18, as six groups of three digits.
static uint64_t declets(uint64_t n) {
    uint64_t r = 0;
    for (int shift = 0; n != 0; shift += 10) {
        uint64_t q = n / 1000;
        r |= (uint64_t)dpdEncodeDeclet((int64_t)(n - q * 1000)) << shift;
        n = q;
    }
    return r;
}

// Five groups of three digits, and a leading digit or group above them.
PRIM_ALWAYS_INLINE uint64_t fromDeclets(uint64_t d) {
    uint64_t low = DPD_VALUE[d & 0x3ff] + (uint64_t)DPD_VALUE[(d >> 10) & 0x3ff] * 1000;
    uint64_t mid = DPD_VALUE[(d >> 20) & 0x3ff] + (uint64_t)DPD_VALUE[(d >> 30) & 0x3ff] * 1000;
    uint64_t top = DPD_VALUE[(d >> 40) & 0x3ff] + (uint64_t)DPD_VALUE[(d >> 50) & 0x3ff] * 1000;
    return low + mid * 1000000 + top * 1000000000000u;
}

BID_UINT128 d128bid_to_dpd(BID_UINT128 x) {
    x = bid_canonical(x);
    uint64_t sign = x.w[1] & SIGN_BIT;
    if (bid_isInf(x)) {
        return x;
    }
    bool isNaN = bid_isNaN(x);
    u128 coeff = isNaN ? ((u128)(x.w[1] & 0x00003fffffffffffu) << 64) | x.w[0] : bid_coeff(x);
    uint64_t high = (uint64_t)(coeff / TEN18), low = (uint64_t)(coeff % TEN18);
    uint64_t lead = high / 1000000000000000u;
    uint64_t d = declets(high - lead * 1000000000000000u);
    BID_UINT128 res = {{(d << 60) | declets(low), sign | (d >> 4)}};
    if (isNaN) {
        res.w[1] |= x.w[1] & BID_SNAN_HI;
        return res;
    }
    uint64_t expon = (uint64_t)bid_biased(x.w[1]);
    // The top two exponent bits and the leading digit share five bits.
    uint64_t top = (lead < 8) ? ((expon >> 12) << 3) | lead : 0x18 | ((expon >> 12) << 1) | (lead & 1);
    res.w[1] |= (top << 58) | ((expon & 0xfff) << 46);
    return res;
}

BID_UINT128 d128bid_from_dpd(BID_UINT128 x) {
    uint64_t sign = x.w[1] & SIGN_BIT;
    if (bid_isInf(x)) {
        return pack(sign | BID_INF_HI, 0, 0);
    }
    bool isNaN = bid_isNaN(x);
    uint64_t top = (x.w[1] >> 58) & 0x1f, lead = top & 7, expon = top >> 3;
    if (isNaN) {
        lead = 0;
    } else if (expon == 3) {
        lead = 8 | (top & 1);
        expon = (top >> 1) & 3;
    }
    uint64_t high = fromDeclets((lead << 50) | ((x.w[1] & 0x00003fffffffffffu) << 4) | (x.w[0] >> 60));
    u128 coeff = (u128)high * TEN18 + fromDeclets(x.w[0] & 0x0fffffffffffffffu);
    if (isNaN) {
        return pack(sign | (x.w[1] & BID_SNAN_HI), 0, coeff);
    }
    return pack(sign, (int)((expon << 12) | ((x.w[1] >> 46) & 0xfff)), coeff);
}

// Mixed operations: each decimal64 operand (d) is widened first.

BID_UINT128 d128bid_fma(BID_UINT128 x, BID_UINT128 y, BID_UINT128 z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_sqrt(BID_UINT128 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

#define Td BID_UINT64
#define Tq BID_UINT128
#define Wd(v) d128bid_from_bid64(v, pfpsf)
#define Wq(v) (v)

#define MIXED2(a, b, op)                                                                                        \
    BID_UINT128 d128bid_##op(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);           \
    BID_UINT128 d128bid_##a##b##_##op(T##a x, T##b y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);                \
    BID_UINT128 d128bid_##a##b##_##op(T##a x, T##b y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {               \
        return d128bid_##op(W##a(x), W##b(y), rnd_mode, pfpsf);                                                 \
    }

#define MIXED3(a, b, c)                                                                                         \
    BID_UINT128 d128bid_##a##b##c##_fma(T##a x, T##b y, T##c z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);      \
    BID_UINT128 d128bid_##a##b##c##_fma(T##a x, T##b y, T##c z, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {     \
        return d128bid_fma(W##a(x), W##b(y), W##c(z), rnd_mode, pfpsf);                                         \
    }

MIXED2(d, d, add)
MIXED2(d, q, add)
MIXED2(q, d, add)
MIXED2(d, d, sub)
MIXED2(d, q, sub)
MIXED2(q, d, sub)
MIXED2(d, d, mul)
MIXED2(d, q, mul)
MIXED2(q, d, mul)
MIXED2(d, d, div)
MIXED2(d, q, div)
MIXED2(q, d, div)
MIXED3(d, d, d)
MIXED3(d, d, q)
MIXED3(d, q, d)
MIXED3(d, q, q)
MIXED3(q, d, d)
MIXED3(q, d, q)
MIXED3(q, q, d)

BID_UINT128 d128bid_d_sqrt(BID_UINT64 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_d_sqrt(BID_UINT64 x, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return d128bid_sqrt(d128bid_from_bid64(x, pfpsf), rnd_mode, pfpsf);
}
