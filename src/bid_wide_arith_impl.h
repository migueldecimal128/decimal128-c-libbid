// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Binary floating point of BN 64-bit words: add, multiply, divide, square root and times a power of
// ten, each right to a few last bits. Included, with BN defined, by bid_wide_impl.h (6 and 12) and by
// the fixed-point paths' 4-word series (bid_fixed_hyperbolic.c, bid_fixed_trig.c); X(name) is
// name_wBN, and bf the number type. The including file #undefs CAT2, CAT, X and bf.
// A number is (-1)^neg * 0.w * 2^e, with the top bit of w set, or zero, with w all 0.

#define CAT2(a, b) a##_w##b
#define CAT(a, b) CAT2(a, b)
#define X(name) CAT(name, BN)
#define bf X(bf)

typedef struct {
    uint64_t w[BN];
    int e;
    bool neg;
} bf;

static inline bool X(zero)(const bf *a) { return a->w[BN - 1] == 0; }

static inline bf X(norm)(uint64_t *w, int n, int e, bool neg) { // n words, at least BN + 1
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

static inline bf X(of)(int64_t v) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (uint64_t)((v < 0) ? -v : v);
    return X(norm)(w, BN + 1, 64, v < 0);
}

static inline bf X(of128)(u128 c) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (uint64_t)(c >> 64);
    w[BN - 1] = (uint64_t)c;
    return X(norm)(w, BN + 1, 128, false);
}

static inline bf X(load)(const uint64_t *c, int e) { // of 12 words
    bf r = {{0}, e, false};
    for (int i = 0; i < BN; i++) r.w[i] = c[12 - BN + i];
    return r;
}

static inline bf X(mul)(bf a, bf b) {
    uint64_t p[2 * BN];
    words_mul(p, a.w, BN, b.w, BN);
    return X(norm)(p, 2 * BN, a.e + b.e, a.neg != b.neg);
}

// a^2, the same as X(mul)(a, a): the exact square, normalized.
static inline bf X(sqr)(bf a) {
    uint64_t p[2 * BN];
    words_sqr(p, a.w, BN);
    return X(norm)(p, 2 * BN, 2 * a.e, false);
}

static inline bf X(mulw)(bf a, uint64_t m) {
    uint64_t p[BN + 1];
    words_mul(p, &m, 1, a.w, BN);
    return X(norm)(p, BN + 1, a.e + 64, a.neg);
}

// a / 10^k, k from 0 to 19: X(divw) by 10^k with reciprocal multiplies, no divide
static inline bf X(divPow10w)(bf a, int k) {
    uint64_t q[BN + 2], r = 0;
    for (int i = BN + 1; i >= 0; i--) q[i] = udiv128_pow10(r, (i >= 2) ? a.w[i - 2] : 0, k, &r);
    return X(norm)(q, BN + 2, a.e, a.neg);
}

static inline bf X(divw)(bf a, uint64_t d) {
    uint64_t q[BN + 2];
    u128 r = 0;
    for (int i = BN + 1; i >= 0; i--) {
        r = (r << 64) | ((i >= 2) ? a.w[i - 2] : 0);
        q[i] = (uint64_t)(r / d);
        r %= d;
    }
    return X(norm)(q, BN + 2, a.e, a.neg);
}

static inline bf X(neg)(bf a) {
    a.neg = !a.neg;
    return a;
}

static inline bf X(scale)(bf a, int n) {
    a.e += n;
    return a;
}

static inline bf X(add)(bf a, bf b) {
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

static inline bf X(sub)(bf a, bf b) { return X(add)(a, X(neg)(b)); }

static inline double X(dbl)(bf a) { // for |exponent| below 1000
    double d = ldexp((double)a.w[BN - 1] + (double)a.w[BN - 2] * 0x1p-64, a.e - 64);
    return a.neg ? -d : d;
}

static inline bf X(ofd)(double d) {
    int e;
    double m = frexp(d, &e);
    return X(scale)(X(of)((int64_t)ldexp(m, 53)), e - 53);
}

static inline bf X(inv)(bf a) {
    int e = a.e;
    a.e = 0;
    bf r = X(ofd)(1 / X(dbl)(a));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        r = X(add)(r, X(mul)(r, X(sub)(X(of)(1), X(mul)(a, r))));
    }
    return X(scale)(r, -e);
}

static inline bf X(div)(bf a, bf b) { return X(mul)(a, X(inv)(b)); }

// a * 10^j
static inline bf X(pow10)(bf a, int j) {
    int n = (j < 0) ? -j : j;
    if (n <= 76) {
        for (; n > 0; n -= 19) {
            int t = (n < 19) ? n : 19;
            a = (j < 0) ? X(divPow10w)(a, t) : X(mulw)(a, p10lo(t));
        }
        return a;
    }
    bf r = X(of)(1), p = X(of)(10);
    for (; n > 0; n >>= 1) {
        if ((n & 1) != 0) r = X(mul)(r, p);
        p = X(sqr)(p);
    }
    return (j < 0) ? X(div)(a, r) : X(mul)(a, r);
}

static inline bf X(sqrt)(bf a) { // a >= 0
    if (X(zero)(&a)) return a;
    int half = a.e >> 1;
    a.e &= 1;
    bf r = X(ofd)(1 / sqrt(X(dbl)(a)));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        bf t = X(sub)(X(of)(1), X(mul)(a, X(sqr)(r)));
        r = X(add)(r, X(scale)(X(mul)(r, t), -1));
    }
    return X(scale)(X(mul)(a, r), half);
}
