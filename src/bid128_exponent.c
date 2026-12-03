// SPDX-License-Identifier: MIT
// Functions that read or change the exponent, or step to a neighboring value.
#include "bid_kernel.h"

#include <limits.h>
#include <stddef.h>

int d128bid_quiet_equal(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
int d128bid_quiet_less(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

#define SIGN_BIT 0x8000000000000000u
#define SPECIAL 0x7800000000000000u
#define STEERING 0x6000000000000000u

static int biasedExponent(uint64_t hi) {
    return (int)(((hi & STEERING) == STEERING) ? ((hi >> 47) & 0x3fff) : ((hi >> 49) & 0x3fff));
}

static bool isSpecial(uint64_t hi) { return (hi & SPECIAL) == SPECIAL; }

BID_UINT128 d128bid_quantize(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_scalbn(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_ldexp(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_scalbln(BID_UINT128 x, long n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
int d128bid_ilogb(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_logb(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_frexp(BID_UINT128 x, int *exp);
BID_UINT128 d128bid_nextup(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_nextdown(BID_UINT128 x, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_nextafter(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_nexttoward(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);

BID_UINT128 d128bid_quantize(BID_UINT128 x, BID_UINT128 y, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || !bid_admit(y)) {
        if (bid_isNaN(x) || bid_isNaN(y)) {
            return bid_quiet2(x, y, pfpsf);
        }
        x = bid_canonical(x);
        y = bid_canonical(y);
        if (bid_isInf(x) || bid_isInf(y)) {
            return (bid_isInf(x) && bid_isInf(y)) ? x : bid_invalid(pfpsf);
        }
    }
    uint64_t sign = x.w[1] & SIGN_BIT;
    int target = biasedExponent(y.w[1]);
    int gap = biasedExponent(x.w[1]) - target;
    bid_u128 c = bid_coeff(x);
    if (gap < 0) {
        bool inexact;
        c = bid_dropDigits(c, -gap, sign != 0, shim_round(rnd_mode), &inexact);
        *pfpsf |= inexact ? BID_INEXACT : 0;
    } else if ((gap > 0) && (c != 0)) {
        if ((gap > 33) || (bid_digits(c) + gap > 34)) {
            return bid_invalid(pfpsf);
        }
        c *= bid_ten(gap);
    }
    return bid_pack(sign, target, c);
}

BID_UINT128 d128bid_scalbn(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    const int maxExpon = 12287;
    if (bid_isNaN(x)) {
        return bid_quiet(x, pfpsf);
    }
    x = bid_canonical(x);
    if (bid_isInf(x)) {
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
    return d128bid_getBid128(sign, (int)expon, coeff, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_ldexp(BID_UINT128 x, int n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    return d128bid_scalbn(x, n, rnd_mode, pfpsf);
}

BID_UINT128 d128bid_scalbln(BID_UINT128 x, long n, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    int n1 = (n > INT_MAX) ? INT_MAX : (n < INT_MIN) ? INT_MIN : (int)n;
    return d128bid_scalbn(x, n1, rnd_mode, pfpsf);
}

int d128bid_ilogb(BID_UINT128 x, _IDEC_flags *pfpsf) {
    if (!bid_admit(x) || (bid_coeff(x) == 0)) {
        *pfpsf |= BID_INVALID;
        return bid_isInf(x) ? INT_MAX : INT_MIN;
    }
    return bid_qExp(x) + bid_digits(bid_coeff(x)) - 1;
}

BID_UINT128 d128bid_logb(BID_UINT128 x, _IDEC_flags *pfpsf) {
    BID_UINT128 inf = {{0, BID_INF_HI}};
    if (bid_isNaN(x)) {
        return bid_quiet(x, pfpsf);
    }
    if (bid_isInf(x)) {
        return inf;
    }
    if (bid_isZero(x)) {
        *pfpsf |= 0x04; // divide by zero
        inf.w[1] |= SIGN_BIT;
        return inf;
    }
    int e = bid_qExp(x) + bid_digits(bid_coeff(x)) - 1;
    return bid_pack((e < 0) ? SIGN_BIT : 0, 6176, (bid_u128)((e < 0) ? -e : e));
}

BID_UINT128 d128bid_frexp(BID_UINT128 x, int *exp) {
    uint64_t hi = x.w[1];
    *exp = 0;
    if (isSpecial(hi)) {
        // Returned as it came, except that a signaling NaN is made quiet.
        if ((hi & 0x7e00000000000000u) == 0x7e00000000000000u) {
            x.w[1] = hi & 0xfdffffffffffffffu;
        }
        return x;
    }
    if (bid_isZero(x)) {
        BID_UINT128 res = {{0, (hi & SIGN_BIT) | ((uint64_t)biasedExponent(hi) << 49)}};
        return res;
    }
    int digits = bid_digits(bid_coeff(x));
    *exp = biasedExponent(hi) - 6176 + digits;
    BID_UINT128 res = {{x.w[0], (hi & 0x8001ffffffffffffu) | ((uint64_t)(6176 - digits) << 49)}};
    return res;
}

// The neighbor of a canonical x that is not a NaN.
PRIM_ALWAYS_INLINE BID_UINT128 step(BID_UINT128 x, bool up) {
    uint64_t sign = x.w[1] & SIGN_BIT;
    bool toZero = (sign != 0) == up;
    if (bid_isInf(x)) {
        return (toZero) ? bid_pack(sign, 12287, bid_ten(34) - 1) : x;
    }
    bid_u128 c = bid_coeff(x);
    if (c == 0) {
        return bid_pack((up) ? 0 : SIGN_BIT, 0, 1);
    }
    // At 34 digits, or at the smallest exponent.
    int e = biasedExponent(x.w[1]);
    int room = 34 - bid_digits(c);
    room = (room < e) ? room : e;
    c *= bid_ten(room);
    e -= room;
    if (toZero) {
        if ((c == bid_ten(33)) && (e > 0)) {
            c = bid_ten(34);
            e--;
        }
        return bid_pack(sign, e, c - 1);
    }
    c++;
    if (c == bid_ten(34)) {
        c = bid_ten(33);
        e++;
        if (e > 12287) {
            BID_UINT128 inf = {{0, sign | BID_INF_HI}};
            return inf;
        }
    }
    return bid_pack(sign, e, c);
}

static BID_UINT128 next(BID_UINT128 x, bool up, _IDEC_flags *pfpsf) {
    return bid_isNaN(x) ? bid_quiet(x, pfpsf) : step(bid_canonical(x), up);
}

BID_UINT128 d128bid_nextup(BID_UINT128 x, _IDEC_flags *pfpsf) { return next(x, true, pfpsf); }
BID_UINT128 d128bid_nextdown(BID_UINT128 x, _IDEC_flags *pfpsf) { return next(x, false, pfpsf); }

BID_UINT128 d128bid_nextafter(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    if (bid_isNaN(x) || bid_isNaN(y)) {
        return bid_quiet2(x, y, pfpsf);
    }
    x = bid_canonical(x);
    BID_UINT128 r = x;
    _IDEC_flags none = 0;
    bool equal = d128bid_quiet_equal(x, y, &none);
    if (equal) {
        r.w[1] = (r.w[1] & ~SIGN_BIT) | (y.w[1] & SIGN_BIT);
    } else {
        r = step(x, d128bid_quiet_less(x, y, &none));
    }
    if (!bid_isInf(x) && bid_isInf(r)) {
        *pfpsf |= 0x28; // overflow, inexact
    }
    if (!equal && !bid_isInf(r) && (biasedExponent(r.w[1]) == 0) && (bid_coeff(r) < bid_ten(33))) {
        *pfpsf |= 0x30; // underflow, inexact
    }
    return r;
}

BID_UINT128 d128bid_nexttoward(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {
    return d128bid_nextafter(x, y, pfpsf);
}
