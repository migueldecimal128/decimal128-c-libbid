// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Base2Float256, Base2Float384 and Base2Float768: radix-2 floating point whose significand
// is 4, 6 or 12 64-bit words (BN); the number is the significand width in bits. A value is
// (-1)^neg * 0.w * 2^e, with the top bit of w set, or zero, with w all 0; e is an int with no
// fixed range, and there are no subnormals, infinities or NaNs. Not an IEEE 754 format.
// The operations: add, multiply, divide, square root and times a power of ten, each right to a
// few last bits. Included once for each width by bid_base2_float_kernel_body.h (384 and 768) and
// by the fixed-point paths' 256-bit series (bid_fixed_hyperbolic.c, bid_fixed_trig.c), which
// #define BASE2_FLOAT_BIT_COUNT first; Base2Float is the number type of that width, and W(name)
// is name_base2Float<bits>, as in decimal128-c's Base2FloatBody.h. The including file #undefs
// BN, the BASE2_FLOAT_CAT and BASE2_FLOAT_TYPE macros, W and Base2Float.

#if BASE2_FLOAT_BIT_COUNT == 256
#define BN 4
#elif BASE2_FLOAT_BIT_COUNT == 384
#define BN 6
#elif BASE2_FLOAT_BIT_COUNT == 768
#define BN 12
#else
#error "BASE2_FLOAT_BIT_COUNT must be 256, 384 or 768"
#endif

#define BASE2_FLOAT_CAT2(a, b) a##_base2Float##b
#define BASE2_FLOAT_CAT(a, b) BASE2_FLOAT_CAT2(a, b)
#define W(name) BASE2_FLOAT_CAT(name, BASE2_FLOAT_BIT_COUNT)
#define BASE2_FLOAT_TYPE2(b) Base2Float##b
#define BASE2_FLOAT_TYPE(b) BASE2_FLOAT_TYPE2(b)
#define Base2Float BASE2_FLOAT_TYPE(BASE2_FLOAT_BIT_COUNT)

typedef struct {
    uint64_t w[BN];
    int e;
    bool neg;
} Base2Float;

static inline bool W(isZero)(const Base2Float *a) { return a->w[BN - 1] == 0; }

static inline Base2Float W(norm)(uint64_t *w, int n, int e, bool neg) { // n words, at least BN + 1
    Base2Float r = {{0}, 0, false};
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

static inline Base2Float W(of)(int64_t v) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (uint64_t)((v < 0) ? -v : v);
    return W(norm)(w, BN + 1, 64, v < 0);
}

static inline Base2Float W(of128)(u128 c) {
    uint64_t w[BN + 1] = {0};
    w[BN] = (uint64_t)(c >> 64);
    w[BN - 1] = (uint64_t)c;
    return W(norm)(w, BN + 1, 128, false);
}

static inline Base2Float W(load)(const uint64_t *c, int e) { // of 12 words
    Base2Float r = {{0}, e, false};
    for (int i = 0; i < BN; i++) r.w[i] = c[12 - BN + i];
    return r;
}

static inline Base2Float W(mul)(Base2Float a, Base2Float b) {
    uint64_t p[2 * BN];
    wordsMultiply(p, a.w, BN, b.w, BN);
    return W(norm)(p, 2 * BN, a.e + b.e, a.neg != b.neg);
}

// a^2, the same as W(mul)(a, a): the exact square, normalized.
static inline Base2Float W(sqr)(Base2Float a) {
    uint64_t p[2 * BN];
    wordsSquare(p, a.w, BN);
    return W(norm)(p, 2 * BN, 2 * a.e, false);
}

static inline Base2Float W(mulw)(Base2Float a, uint64_t m) {
    uint64_t p[BN + 1];
    wordsMultiply(p, &m, 1, a.w, BN);
    return W(norm)(p, BN + 1, a.e + 64, a.neg);
}

// a / 10^k, k from 0 to 19: W(divw) by 10^k with reciprocal multiplies, no divide
static inline Base2Float W(divPow10w)(Base2Float a, int k) {
    uint64_t q[BN + 2], r = 0;
    for (int i = BN + 1; i >= 0; i--) q[i] = udiv128_pow10(r, (i >= 2) ? a.w[i - 2] : 0, k, &r);
    return W(norm)(q, BN + 2, a.e, a.neg);
}

static inline Base2Float W(divw)(Base2Float a, uint64_t d) {
    uint64_t q[BN + 2];
    u128 r = 0;
    for (int i = BN + 1; i >= 0; i--) {
        r = (r << 64) | ((i >= 2) ? a.w[i - 2] : 0);
        q[i] = (uint64_t)(r / d);
        r %= d;
    }
    return W(norm)(q, BN + 2, a.e, a.neg);
}

static inline Base2Float W(negate)(Base2Float a) {
    a.neg = !a.neg;
    return a;
}

static inline Base2Float W(scale)(Base2Float a, int n) {
    a.e += n;
    return a;
}

static inline Base2Float W(add)(Base2Float a, Base2Float b) {
    if (W(isZero)(&a)) return b;
    if (W(isZero)(&b)) return a;
    if (a.e < b.e) {
        Base2Float t = a;
        a = b;
        b = t;
    }
    if (a.e - b.e > 64 * (BN + 1)) return a;
    uint64_t x[BN + 2] = {0}, y[BN + 2] = {0}, z[BN + 2], c = 0;
    for (int i = 0; i < BN; i++) {
        x[i + 1] = a.w[i];
        y[i + 1] = b.w[i];
    }
    wordsShiftRight(z, BN + 2, y, BN + 2, a.e - b.e);
    if (a.neg == b.neg) {
        for (int i = 0; i < BN + 2; i++) c = addCarry64(c, x[i], z[i], &x[i]);
        return W(norm)(x, BN + 2, a.e + 64, a.neg);
    }
    for (int i = 0; i < BN + 2; i++) c = subBorrow64(c, x[i], z[i], &x[i]);
    if (c != 0) wordsNegate(x, BN + 2);
    return W(norm)(x, BN + 2, a.e + 64, a.neg != (c != 0));
}

static inline Base2Float W(sub)(Base2Float a, Base2Float b) { return W(add)(a, W(negate)(b)); }

static inline double W(toDouble)(Base2Float a) { // for |exponent| below 1000
    double d = ldexp((double)a.w[BN - 1] + (double)a.w[BN - 2] * 0x1p-64, a.e - 64);
    return a.neg ? -d : d;
}

static inline Base2Float W(ofDouble)(double d) {
    int e;
    double m = frexp(d, &e);
    return W(scale)(W(of)((int64_t)ldexp(m, 53)), e - 53);
}

static inline Base2Float W(inv)(Base2Float a) {
    int e = a.e;
    a.e = 0;
    Base2Float r = W(ofDouble)(1 / W(toDouble)(a));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        r = W(add)(r, W(mul)(r, W(sub)(W(of)(1), W(mul)(a, r))));
    }
    return W(scale)(r, -e);
}

static inline Base2Float W(div)(Base2Float a, Base2Float b) { return W(mul)(a, W(inv)(b)); }

// a * 10^j
static inline Base2Float W(pow10)(Base2Float a, int j) {
    int n = (j < 0) ? -j : j;
    if (n <= 76) {
        for (; n > 0; n -= 19) {
            int t = (n < 19) ? n : 19;
            a = (j < 0) ? W(divPow10w)(a, t) : W(mulw)(a, p10lo(t));
        }
        return a;
    }
    Base2Float r = W(of)(1), p = W(of)(10);
    for (; n > 0; n >>= 1) {
        if ((n & 1) != 0) r = W(mul)(r, p);
        p = W(sqr)(p);
    }
    return (j < 0) ? W(div)(a, r) : W(mul)(a, r);
}

static inline Base2Float W(sqrt)(Base2Float a) { // a >= 0
    if (W(isZero)(&a)) return a;
    int half = a.e >> 1;
    a.e &= 1;
    Base2Float r = W(ofDouble)(1 / sqrt(W(toDouble)(a)));
    for (int bits = 50; bits < 64 * BN; bits *= 2) {
        Base2Float t = W(sub)(W(of)(1), W(mul)(a, W(sqr)(r)));
        r = W(add)(r, W(scale)(W(mul)(r, t), -1));
    }
    return W(scale)(W(mul)(a, r), half);
}
