// SPDX-License-Identifier: MIT
// lgamma, tgamma, erf, erfc and trig functions in BN-word binary floating point: simple and slow, for what
// the fast paths do not decide. Included by bid_wide.c once for each BN.
// A number is (-1)^neg * 0.w * 2^e, with the top bit of w set, or zero, with w all 0.
// Each operation is right to a few last bits; BSAFE leaves 80 bits for all of them.

#define BSAFE (64 * BN - 80)
#define CAT2(a, b) a##_##b
#define CAT(a, b) CAT2(a, b)
#define X(name) CAT(name, BN)
#define bf X(bf)

typedef struct {
    uint64_t w[BN];
    int e;
    bool neg;
} bf;

static bool X(zero)(const bf *a) { return a->w[BN - 1] == 0; }

static bf X(norm)(uint64_t *w, int n, int e, bool neg) { // n words, at least BN + 1
    bf r = {{0}, 0, false};
    int top = n - 1;
    while ((top >= 0) && (w[top] == 0)) top--;
    if (top < 0) return r;
    int sh = 64 - bitLen_u64(w[top]);
    for (int i = 0; i < BN; i++) {
        uint64_t hi = (top - i >= 0) ? w[top - i] : 0, lo = (top - i - 1 >= 0) ? w[top - i - 1] : 0;
        r.w[BN - 1 - i] = (sh == 0) ? hi : ((hi << sh) | (lo >> (64 - sh)));
    }
    r.e = e - 64 * (n - 1 - top) - sh;
    r.neg = neg;
    return r;
}

static bf X(of)(int64_t v) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (uint64_t)((v < 0) ? -v : v);
    return X(norm)(w, BN + 1, 64, v < 0);
}

static bf X(of128)(u128 c) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (uint64_t)(c >> 64);
    w[BN - 1] = (uint64_t)c;
    return X(norm)(w, BN + 1, 128, false);
}

static bf X(load)(const uint64_t *c, int e) { // of 12 words
    bf r = {{0}, e, false};
    for (int i = 0; i < BN; i++) r.w[i] = c[12 - BN + i];
    return r;
}

static bf X(mul)(bf a, bf b) {
    uint64_t p[2 * BN];
    words_mul(p, a.w, BN, b.w, BN);
    return X(norm)(p, 2 * BN, a.e + b.e, a.neg != b.neg);
}

static bf X(mulw)(bf a, uint64_t m) {
    uint64_t p[BN + 1];
    words_mul(p, &m, 1, a.w, BN);
    return X(norm)(p, BN + 1, a.e + 64, a.neg);
}

static bf X(divw)(bf a, uint64_t d) {
    uint64_t q[BN + 2];
    u128 r = 0;
    for (int i = BN + 1; i >= 0; i--) {
        r = (r << 64) | ((i >= 2) ? a.w[i - 2] : 0);
        q[i] = (uint64_t)(r / d);
        r %= d;
    }
    return X(norm)(q, BN + 2, a.e, a.neg);
}

static bf X(neg)(bf a) {
    a.neg = !a.neg;
    return a;
}

static bf X(scale)(bf a, int n) {
    a.e += n;
    return a;
}

static bf X(add)(bf a, bf b) {
    if (X(zero)(&a)) return b;
    if (X(zero)(&b)) return a;
    if (a.e < b.e) {
        bf t = a;
        a = b;
        b = t;
    }
    if (a.e - b.e > 64 * (BN + 1)) return a;
    uint64_t x[BN + 2] = {0}, y[BN + 2] = {0}, z[BN + 2], c = 0;
    for (int i = 0; i < BN; i++) {
        x[i + 1] = a.w[i];
        y[i + 1] = b.w[i];
    }
    words_shr(z, BN + 2, y, BN + 2, a.e - b.e);
    if (a.neg == b.neg) {
        for (int i = 0; i < BN + 2; i++) c = addCarry64(c, x[i], z[i], &x[i]);
        return X(norm)(x, BN + 2, a.e + 64, a.neg);
    }
    for (int i = 0; i < BN + 2; i++) c = subBorrow64(c, x[i], z[i], &x[i]);
    if (c != 0) words_negate(x, BN + 2);
    return X(norm)(x, BN + 2, a.e + 64, a.neg != (c != 0));
}

static bf X(sub)(bf a, bf b) { return X(add)(a, X(neg)(b)); }

static double X(dbl)(bf a) { // for |exponent| below 1000
    double d = ldexp((double)a.w[BN - 1] + (double)a.w[BN - 2] * 0x1p-64, a.e - 64);
    return a.neg ? -d : d;
}

static bf X(ofd)(double d) {
    int e;
    double m = frexp(d, &e);
    return X(scale)(X(of)((int64_t)ldexp(m, 53)), e - 53);
}

static bf X(inv)(bf a) {
    int e = a.e;
    a.e = 0;
    bf r = X(ofd)(1 / X(dbl)(a));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        r = X(add)(r, X(mul)(r, X(sub)(X(of)(1), X(mul)(a, r))));
    }
    return X(scale)(r, -e);
}

static bf X(div)(bf a, bf b) { return X(mul)(a, X(inv)(b)); }

// a * 10^j
static bf X(pow10)(bf a, int j) {
    int n = (j < 0) ? -j : j;
    if (n <= 76) {
        for (; n > 0; n -= 19) {
            uint64_t t = p10lo((n < 19) ? n : 19);
            a = (j < 0) ? X(divw)(a, t) : X(mulw)(a, t);
        }
        return a;
    }
    bf r = X(of)(1), p = X(of)(10);
    for (; n > 0; n >>= 1) {
        if ((n & 1) != 0) r = X(mul)(r, p);
        p = X(mul)(p, p);
    }
    return (j < 0) ? X(div)(a, r) : X(mul)(a, r);
}

static bf X(exp)(bf a) { // |a| below 2^20
    if (X(zero)(&a) || (a.e < -64 * BN)) return X(add)(X(of)(1), a);
    int k = (int)floor(X(dbl)(a.e < -900 ? X(of)(0) : a) * 1.4426950408889634 + 0.5);
    bf r = X(sub)(a, X(scale)(X(mulw)(X(load)(WIDE_LN2, 0), (uint64_t)((k < 0) ? -k : k)), 0));
    if (k < 0) r = X(add)(a, X(mulw)(X(load)(WIDE_LN2, 0), (uint64_t)-k));
    r.e -= 12;
    bf s = X(of)(1);
    int n = 64 * BN / 12;
    for (; n >= 1; n--) s = X(add)(X(of)(1), X(divw)(X(mul)(s, r), (uint64_t)n));
    for (int i = 0; i < 12; i++) s = X(mul)(s, s);
    return X(scale)(s, k);
}

static bf X(ln)(bf a) { // a > 0
    int k = a.e;
    a.e = 0;
    if (X(dbl)(a) < 0.7) {
        a.e = 1;
        k--;
    }
    bf y = X(ofd)(log(X(dbl)(a)));
    bf t = X(sub)(X(mul)(a, X(exp)(X(neg)(y))), X(of)(1)), s = X(of)(0);
    if (!X(zero)(&t)) {
        for (int n = 64 * BN / -t.e + 2; n >= 1; n--) {
            s = X(sub)(X(divw)(X(of)(1), (uint64_t)n), X(mul)(t, s));
        }
        s = X(mul)(s, t);
    }
    bf l = X(mulw)(X(load)(WIDE_LN2, 0), (uint64_t)((k < 0) ? -k : k));
    l.neg = k < 0;
    // Near 1, where they would cancel, k is 0.
    return X(add)(l, X(add)(y, s));
}

// 0 <= a <= pi/2
static bf X(sin)(bf a) {
    bf q = X(mul)(a, a), s = X(of)(1);
    int n = 12 * BN + 12;
    for (; n >= 1; n--) s = X(sub)(X(of)(1), X(divw)(X(mul)(q, s), (uint64_t)(2 * n * (2 * n + 1))));
    return X(mul)(a, s);
}

// sin(pi f) for 0 < f <= 1/2
static bf X(sinpi)(bf f) { return X(sin)(X(mul)(X(load)(WIDE_PI, 2), f)); }

// ln Gamma(x + m) and x (x + 1) ... (x + m - 1), for x > 0 and some m.
static bf X(stirling)(bf x, bf *product) {
    const int NEED = 10 * BN, TERMS = 10 * BN + 10;
    bf p = X(of)(1);
    if ((x.e < 0) || ((x.e < 20) && (X(dbl)(x) < NEED))) {
        int m = NEED - ((x.e < 0) ? 0 : (int)X(dbl)(x));
        for (int i = 0; i < m; i++) p = X(mul)(p, X(add)(x, X(of)(i)));
        x = X(add)(x, X(of)(m));
    }
    *product = p;
    // B(2k) = (-1)^(k-1) 2k T(k) / (4^k (4^k - 1)), T being the tangent numbers
    bf t[10 * 12 + 12];
    t[1] = X(of)(1);
    for (int k = 2; k <= TERMS; k++) t[k] = X(mulw)(t[k - 1], (uint64_t)(k - 1));
    for (int k = 2; k <= TERMS; k++) {
        for (int j = k; j <= TERMS; j++) {
            bf u = X(mulw)(t[j], (uint64_t)(j - k + 2));
            t[j] = (j == k) ? u : X(add)(X(mulw)(t[j - 1], (uint64_t)(j - k)), u);
        }
    }
    bf ix = X(inv)(x), ix2 = X(mul)(ix, ix), s = X(of)(0);
    for (int k = TERMS; k >= 1; k--) {
        // B(2k) / (2k (2k - 1)) = +- T / ((2k - 1) 4^k (4^k - 1))
        bf d = X(sub)(X(scale)(X(of)(1), 2 * k), X(of)(1));
        bf c = X(scale)(X(divw)(X(div)(t[k], d), (uint64_t)(2 * k - 1)), -2 * k);
        c.neg = (k & 1) == 0;
        s = X(add)(c, X(mul)(ix2, s));
    }
    s = X(mul)(s, ix);
    bf l = X(ln)(x);
    bf r = X(mul)(X(sub)(x, X(scale)(X(of)(1), -1)), l);
    r = X(add)(X(sub)(r, x), X(load)(WIDE_HALF_LN_2PI, 0));
    return X(add)(r, s);
}

// Rounds v, whose error is below 2^(v.e - safe). False when undecided.
static bool X(round)(bf v, int safe, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    if (X(zero)(&v) || ((safe < 130) && (BN != 12))) return false;
    bool neg = v.neg;
    v.neg = false;
    int d = (int)floor(((double)v.e - 1) * 0.30102999566398120);
    for (int tries = 0; tries < 4; tries++) {
        bf y = X(pow10)(v, 33 - d);
        if ((y.e < 100) || (y.e > 127)) return false; // y is near 10^33 to 10^34
        uint64_t o[BN + 2];
        uint64_t a[BN + 2] = {0};
        for (int i = 0; i < BN; i++) a[i] = y.w[i];
        // the value is a / 2^(64 BN - y.e): the integer, and the 256 bits below it
        words_shr(o, 6, a, BN, 64 * BN - y.e - 256 < 0 ? 0 : 64 * BN - y.e - 256);
        u128 z = u128_of(o[5], o[4]);
        if (z >= 10 * ten33()) {
            d++;
            continue;
        }
        if (z < ten33()) {
            d--;
            continue;
        }
        uint64_t f[4] = {o[0] << 1, (o[1] << 1) | (o[0] >> 63), (o[2] << 1) | (o[1] >> 63), (o[3] << 1) | (o[2] >> 63)};
        int window = safe - y.e;
        if (window > 250) window = 250;
        uint64_t ones = ~UINT64_C(0), all0 = 0, all1 = ones;
        for (int left = window - 1, i = 3; (left > 0) && (i >= 0); left -= 64, i--) {
            uint64_t mask = (left >= 64) ? ones : ~(ones >> left);
            all0 |= f[i] & mask;
            all1 &= f[i] | ~mask;
        }
        if (((window < 8) || (all0 == 0) || (all1 == ones)) && (BN != 12)) return false; // 12: as it is
        *res = d128bid_wide_result(neg, z, d - 33, (o[3] >> 63) ? RESIDUE_GT_HALF : RESIDUE_LT_HALF, rnd_mode, pfpsf);
        return true;
    }
    return false;
}

// x = c * 10^q, not 0 or a pole. frac is its distance to the nearest integer, n.
static bool X(gamma)(bool log, bool xneg, u128 c, int q, u128 fracC, int fracQ, bool odd, _IDEC_round rnd_mode,
                     _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bf x = X(pow10)(X(of128)(c), q), p, sine = X(of)(1);
    bf a = x;
    if (xneg) { // Gamma(x) = -pi / (|x| sin(pi |x|) Gamma(|x|)), and Gamma(|x|) = e^l / p
        sine = X(sinpi)(X(pow10)(X(of128)(fracC), fracQ));
    }
    bf l = X(stirling)(a, &p);
    bf f = X(div)(X(mul)(x, sine), X(load)(WIDE_PI, 2));
    if (!log) {
        bf v = xneg ? X(div)(p, X(mul)(f, X(exp)(l))) : X(div)(X(exp)(l), p);
        // the sign is that of -1 / sin(pi |x|), and odd says floor |x| is
        v.neg = xneg && !odd;
        return X(round)(v, BSAFE, rnd_mode, pfpsf, res);
    }
    bf lp = X(ln)(xneg ? X(div)(p, f) : X(inv)(p)), v;
    v = xneg ? X(sub)(lp, l) : X(add)(l, lp);
    int big = (lp.e > l.e) ? lp.e : l.e;
    if (big < 10) big = 10;
    return !X(zero)(&v) && X(round)(v, BSAFE - (big - v.e), rnd_mode, pfpsf, res);
}

// |x| < 120
static bool X(erfs)(bool complement, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                    BID_UINT128 *res) {
    bf x = X(pow10)(X(of128)(c), q), x2 = X(mul)(x, x), one = X(of)(1), v;
    bf ex = (x2.e < -64 * BN) ? one : X(exp)(X(neg)(x2));
    bf g = X(mul)(ex, X(load)(WIDE_INV_SQRT_PI, 0)); // e^-x^2 / sqrt(pi)
    int safe = BSAFE;
    bool tail = complement && !xneg && (x.e > 0) && (X(dbl)(x) > 9);
    if (tail) {
        double dx = X(dbl)(x);
        int n = (int)(44.4 * BN * 44.4 * BN / (8 * dx * dx)) + 30;
        bf f = x;
        for (int k = n; k >= 1; k--) f = X(add)(x, X(div)(X(scale)(X(of)(k), -1), f));
        v = X(div)(g, f);
    } else {
        // erf = 2 g x (1 + 2x^2/3 (1 + 2x^2/5 (1 + ...)))
        bf s = one, y = X(scale)(x2, 1);
        double d2 = (x2.e > -900) ? X(dbl)(x2) : 0;
        int n = (int)(3 * d2) + 64 * BN / 2;
        if (x2.e < 0) n = 64 * BN / (1 - x2.e) + 8;
        for (; n >= 1; n--) s = X(add)(one, X(divw)(X(mul)(y, s), (uint64_t)(2 * n + 1)));
        v = X(scale)(X(mul)(X(mul)(g, x), s), 1);
        v.neg = xneg;
        if (complement) {
            v = X(sub)(one, v);
            safe = BSAFE + v.e - 1;
        }
    }
    return X(round)(v, safe, rnd_mode, pfpsf, res);
}

// x / pi, plus 1/2 if asked, is k + f. Returns f's distance to the nearest integer, whether
// k is odd, whether f is above 1/2, and 1/2 less that distance. |x| = c * 10^q >= 10^-21.
// The 7 words beyond BN cover 126 bits that a distance can lose, 70 for a small x, and c's 113.
static bf X(turns)(u128 c, int q, bool plusHalf, bool *odd, bool *above, bf *toHalf) {
    uint64_t w[WIDE_INV_PI_WORDS + 2], cw[2] = {(uint64_t)c, (uint64_t)(c >> 64)};
    int n = BN + 7 + ((q > 0) ? q * 10 / 192 + 1 : 0); // log2(10) / 64 is below 10 / 192
    words_mul(w, WIDE_INV_PI + WIDE_INV_PI_WORDS - n, n, cw, 2);
    for (; q < 0; q += 19) {
        uint64_t t = p10lo((q > -19) ? -q : 19);
        u128 r = 0;
        for (int i = n + 1; i >= 0; i--) {
            r = (r << 64) | w[i];
            w[i] = (uint64_t)(r / t);
            r %= t;
        }
        if (q > -19) break;
    }
    for (; q > 0; q -= 19) { // only the lowest word of the integer is kept
        uint64_t t = p10lo((q < 19) ? q : 19), carry = 0;
        for (int i = 0; i <= n; i++) {
            u128 v = (u128)w[i] * t + carry;
            w[i] = (uint64_t)v;
            carry = (uint64_t)(v >> 64);
        }
    }
    if (plusHalf) w[n] += addCarry64(0, w[n - 1], UINT64_C(1) << 63, &w[n - 1]);
    *odd = (w[n] & 1) != 0;
    *above = (w[n - 1] >> 63) != 0;
    if (*above) words_negate(w, n);
    bf d = X(norm)(w, n, 0, false);
    words_negate(w, n);
    w[n - 1] ^= UINT64_C(1) << 63;
    *toHalf = X(norm)(w, n, 0, false);
    return d;
}

static bool X(trig)(WideTrig fn, bool xneg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bool odd, above;
    bf toHalf, v = X(sinpi)(X(turns)(c, q, fn == WIDE_COS, &odd, &above, &toHalf));
    if (fn == WIDE_TAN) v = X(div)(v, X(sinpi)(toHalf));
    v.neg = (fn == WIDE_SIN) ? (xneg != odd) : (fn == WIDE_COS) ? odd : (xneg != above);
    return X(round)(v, BSAFE, rnd_mode, pfpsf, res);
}

static bf X(sqrt)(bf a) { // a >= 0
    if (X(zero)(&a)) return a;
    int half = a.e >> 1;
    a.e &= 1;
    bf r = X(ofd)(1 / sqrt(X(dbl)(a)));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        bf t = X(sub)(X(of)(1), X(mul)(a, X(mul)(r, r)));
        r = X(add)(r, X(scale)(X(mul)(r, t), -1));
    }
    return X(scale)(X(mul)(a, r), half);
}

// atan t, for 0 <= t <= 1: y + atan((t cos y - sin y) / (cos y + t sin y))
static bf X(atan)(bf t) {
    bf y = X(ofd)(atan(X(dbl)(t)));
    if (!X(zero)(&y)) {
        bf sn = X(sin)(y), cs = X(sin)(X(sub)(X(load)(WIDE_PI, 1), y));
        t = X(div)(X(sub)(X(mul)(t, cs), sn), X(add)(cs, X(mul)(t, sn)));
    }
    if (X(zero)(&t)) return y;
    bf q = X(mul)(t, t), s = X(of)(0); // t is below 2^-45
    for (int n = 64 * BN / (-2 * t.e) + 2; n >= 0; n--) {
        s = X(sub)(X(divw)(X(of)(1), (uint64_t)(2 * n + 1)), X(mul)(q, s));
    }
    return X(add)(y, X(mul)(t, s));
}

// The angle of the point (xc 10^xq, yc 10^yq), or with -xc if left. Not both are 0. For asin
// and acos, where one is at most 1, the other is the root of 1 - its square.
static bool X(angle)(WideArc fn, bool neg, bool left, u128 yc, int yq, u128 xc, int xq, _IDEC_round rnd_mode,
                     _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bf y = X(pow10)(X(of128)(yc), yq), x = X(pow10)(X(of128)(xc), xq), one = X(of)(1);
    if (fn != WIDE_ATAN2) {
        bf a = (fn == WIDE_ASIN) ? y : x;
        u128 c = (fn == WIDE_ASIN) ? yc : xc;
        int q = (fn == WIDE_ASIN) ? yq : xq;
        bf less = X(sub)(one, a);
        if ((q <= 0) && (q >= -34)) less = X(pow10)(X(of128)(bid_ten(-q) - c), q); // exact, for a near 1
        bf root = X(sqrt)(X(mul)(less, X(add)(one, a)));
        if (fn == WIDE_ASIN) x = root;
        else y = root;
    }
    bf d = X(sub)(x, y), v;
    if (d.neg) {
        v = X(sub)(X(load)(WIDE_PI, 1), X(atan)(X(div)(x, y)));
    } else {
        v = X(atan)(X(div)(y, x));
    }
    if (left) v = X(sub)(X(load)(WIDE_PI, 2), v);
    v.neg = neg;
    return X(round)(v, BSAFE, rnd_mode, pfpsf, res);
}

// |x| = c 10^q, below 10^5 for sinh and cosh.
static bool X(hyper)(WideHyper fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bf x = X(pow10)(X(of128)(c), q), one = X(of)(1), v;
    int safe = BSAFE;
    if ((fn == WIDE_SINH) || (fn == WIDE_COSH) || (fn == WIDE_TANH)) {
        bf e = X(exp)(x), i = X(inv)(e), sum = X(add)(e, i), diff = X(sub)(e, i);
        if (fn != WIDE_COSH) safe -= e.e - diff.e; // for a small x
        v = (fn == WIDE_TANH) ? X(div)(diff, sum) : X(scale)((fn == WIDE_SINH) ? diff : sum, -1);
    } else {
        u128 unit = ((q <= 0) && (q >= -34)) ? bid_ten(-q) : 0; // for |x - 1| exactly, for x near 1
        bf less = (unit != 0) ? X(pow10)(X(of128)((c > unit) ? c - unit : unit - c), q) : X(sub)(x, one);
        less.neg = false;
        if (fn == WIDE_ATANH) {
            v = X(scale)(X(ln)(X(div)(X(add)(one, x), less)), -1);
        } else {
            bf sq = (fn == WIDE_ACOSH) ? X(mul)(less, X(add)(x, one)) : X(add)(X(mul)(x, x), one);
            v = X(ln)(X(add)(x, X(sqrt)(sq)));
        }
        if (v.e < 0) safe += v.e - 1; // the logarithm of a value near 1
    }
    v.neg = neg;
    return X(round)(v, safe, rnd_mode, pfpsf, res);
}

// e^x, 2^x, 10^x or e^x - 1 for |x| = c 10^q below 10^5, and for e^x - 1 not below 2^-16
static bool X(power)(FixedFn fn, bool neg, u128 c, int q, _IDEC_round rnd_mode, _IDEC_flags *pfpsf, BID_UINT128 *res) {
    bf u = X(pow10)(X(of128)(c), q);
    if (fn == FIXED_EXP2) u = X(mul)(u, X(load)(WIDE_LN2, 0));
    if (fn == FIXED_EXP10) u = X(mul)(u, X(ln)(X(of)(10)));
    u.neg = neg;
    bf v = X(exp)(u);
    int safe = BSAFE - ((u.e > 0) ? u.e : 0);
    if (fn == FIXED_EXPM1) {
        int e = (v.e > 1) ? v.e : 1;
        v = X(sub)(v, X(of)(1));
        safe -= e - v.e;
    }
    return X(round)(v, safe, rnd_mode, pfpsf, res);
}

// x^y for x = c 10^q other than 1, with |y ln x| below 2^15
static bool X(pow)(bool resultNeg, u128 c, int q, bool yneg, u128 yc, int yq, _IDEC_round rnd_mode, _IDEC_flags *pfpsf,
                   BID_UINT128 *res) {
    bf l;
    u128 unit = ((q <= 0) && (q >= -34)) ? bid_ten(-q) : 0, d = (c > unit) ? c - unit : unit - c;
    if ((unit != 0) && (d < (unit >> 16))) { // ln(1 + t)
        bf t = X(pow10)(X(of128)(d), q), s = X(of)(0);
        t.neg = c < unit;
        for (int n = 64 * BN / -t.e + 2; n >= 1; n--) {
            s = X(sub)(X(divw)(X(of)(1), (uint64_t)n), X(mul)(t, s));
        }
        l = X(mul)(s, t);
    } else {
        l = X(ln)(X(pow10)(X(of128)(c), q));
    }
    bf u = X(pow10)(X(mul)(l, X(of128)(yc)), yq);
    u.neg = u.neg != yneg;
    bf v = X(exp)(u);
    v.neg = resultNeg;
    // ln x can have lost 20 bits outside of the series
    return X(round)(v, BSAFE - 20 - ((u.e > 0) ? u.e : 0), rnd_mode, pfpsf, res);
}

#undef BSAFE
#undef CAT2
#undef CAT
#undef X
#undef bf
