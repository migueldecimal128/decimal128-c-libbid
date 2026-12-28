// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Times one library: libbid's, or this one, or with -DRAW decimal128-c alone (fewer
// cases). run.py builds and runs all three. Prints one line for each case: its group,
// its name, and nanoseconds per call, the least of fifteen passes over the data.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { MAX = 65536, N = 4096, PASSES = 15 };

#ifdef RAW
#include "decimal128.h"

#include "D128ToIntegral.h"

typedef D128 Value;
static Flags flags;
static Context ctx;

static void init(void) {
    flags = flags_make();
    ctx = context_make(ROUND_TIES_TO_EVEN, &flags);
}

static Value parse(char *s) {
    Value v;
    if (!d128_parse(s, &v)) {
        puts("bad number");
        exit(1);
    }
    return v;
}

#define ADD(x, y) d128_add_ctx(x, y, &ctx)
#define SUB(x, y) d128_subtract_ctx(x, y, &ctx)
#define MUL(x, y) d128_multiply_ctx(x, y, &ctx)
#define DIV(x, y) d128_divide_ctx(x, y, &ctx)
#define FMA(x, y, z) d128_fma_ctx(x, y, z, &ctx)
#define SQRT(x) d128_sqrt_ctx(x, &ctx)
#define LESS(x, y) d128_isLess_ctx(x, y, &ctx)
#define EXP(x) d128_exp_ctx(x, &ctx)
#define LOG(x) d128_log_ctx(x, &ctx)
#define TO_INT64(x) d128_toInt64TiesToEven_ctxnull(x, &ctx)
#else
#include "bid_conf.h"

#include "bid_functions.h"

typedef BID_UINT128 Value;
static unsigned int flags;

static void init(void) {}
static Value parse(char *s) { return bid128_from_string(s, 0, &flags); }

#define ADD(x, y) bid128_add(x, y, 0, &flags)
#define SUB(x, y) bid128_sub(x, y, 0, &flags)
#define MUL(x, y) bid128_mul(x, y, 0, &flags)
#define DIV(x, y) bid128_div(x, y, 0, &flags)
#define FMA(x, y, z) bid128_fma(x, y, z, 0, &flags)
#define SQRT(x) bid128_sqrt(x, 0, &flags)
#define LESS(x, y) bid128_quiet_less(x, y, &flags)
#define EXP(x) bid128_exp(x, 0, &flags)
#define LOG(x) bid128_log(x, 0, &flags)
#define TO_INT64(x) bid128_to_int64_rnint(x, &flags)
#endif

static Value a[MAX], b[MAX], c[MAX];
static char text[MAX][200];
static int n;
static const char *root;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

// Adds a file of the swept corpus to the inputs.
static void append(const char *profile, const char *band) {
    char path[1000], line[700], s1[200], s2[200], s3[200];
    snprintf(path, sizeof path, "%s/%s/%s.txt", root, profile, band);
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        exit(1);
    }
    while (n < MAX && fgets(line, sizeof line, f) != NULL) {
        int fields = (line[0] == '#') ? 0 : sscanf(line, "%199s %199s %199s", s1, s2, s3);
        if (fields < 2) {
            continue;
        }
        strcpy(text[n], s1);
        a[n] = parse(s1);
        b[n] = parse(s2);
        if (fields == 3) {
            c[n] = parse(s3);
        }
        n++;
    }
    fclose(f);
}

static void load(const char *profile, const char *band) {
    n = 0;
    append(profile, band);
}

// The same random numbers on every run.
static uint64_t seed = 88172645463325252ULL;
static uint64_t next_random(void) {
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

static void swap(Value *x, Value *y) {
    Value t = *x;
    *x = *y;
    *y = t;
}

static void shuffle(void) {
    for (int i = n - 1; i > 0; i--) {
        int j = (int)(next_random() % (uint64_t)(i + 1));
        swap(&a[i], &a[j]);
        swap(&b[i], &b[j]);
        swap(&c[i], &c[j]);
    }
}

// A 34-digit number in [low, high): the 16 digits of a double, and 18 more.
static Value random_value(double low, double high) {
    char s[100], out[200];
    double d = low + (high - low) * ((double)(next_random() >> 11) / 9007199254740992.0);
    snprintf(s, sizeof s, "%.15e", d);
    char *e = strchr(s, 'e');
    snprintf(out, sizeof out, "%.*s%018llu%s", (int)(e - s), s,
             (unsigned long long)(next_random() % 1000000000000000000ULL), e);
    return parse(out);
}

static void fill(double low, double high, double low2, double high2) {
    n = N;
    for (int i = 0; i < n; i++) {
        a[i] = random_value(low, high);
        b[i] = random_value(low2, high2);
    }
}

// Runs the inputs until a pass takes at least 5 ms, then times fifteen such passes.
#define PASS(reps, statement)                                                              \
    ({                                                                                     \
        double start = now();                                                              \
        for (long rep = 0; rep < (reps); rep++) {                                          \
            for (int i = 0; i < n; i++) {                                                  \
                statement;                                                                 \
            }                                                                              \
        }                                                                                  \
        now() - start;                                                                     \
    })
#define TIME_STATEMENT(group, name, statement)                                             \
    do {                                                                                   \
        long reps = 1;                                                                     \
        while (PASS(reps, statement) < 5e6) {                                              \
            reps *= 2;                                                                     \
        }                                                                                  \
        double best = 1e18;                                                                \
        for (int pass = 0; pass < PASSES; pass++) {                                        \
            double each = PASS(reps, statement) / ((double)reps * n);                      \
            best = (each < best) ? each : best;                                            \
        }                                                                                  \
        printf("%s\t%s\t%.4f\n", group, name, best);                                       \
    } while (0)
// The asm keeps the compiler from dropping the call.
#define TIME(group, name, expr)                                                            \
    TIME_STATEMENT(group, name, __typeof__(expr) v = (expr);                               \
                   __asm__ volatile("" : : "r"(&v) : "memory"))

#ifndef RAW
// Each call takes in the result of the one before it (xor with 0), so it has to wait.
static uint64_t zero;
#define CHAIN(group, name, expr)                                                           \
    do {                                                                                   \
        uint64_t z = zero;                                                                 \
        __asm__ volatile("" : "+r"(z));                                                    \
        Value last = a[0];                                                                 \
        TIME_STATEMENT(group, name, Value x = a[i]; x.w[BID_LOW_128W] ^= last.w[BID_LOW_128W] & z; last = (expr)); \
        __asm__ volatile("" : : "r"(&last) : "memory");                                    \
    } while (0)
#define B2(op, rounding) bid128_##op(a[i], b[i], rounding, &flags)
#define F2(op) bid128_##op(a[i], b[i], &flags)
#define F1(op) bid128_##op(a[i], &flags)
#define U1(op) bid128_##op(a[i], 0, &flags)

static const char *const modes[] = {"ties to even", "down", "up", "to zero", "ties away"};
#define MODES(op, expr)                                                                    \
    for (int r = 1; r < 5; r++) {                                                          \
        char label[100];                                                                   \
        snprintf(label, sizeof label, "%s, %s", op, modes[r]);                             \
        TIME("Other rounding modes", label, expr);                                         \
    }

static void comparisons(void) {
    const char *g = "Comparisons and simple functions";
    load("P-gen", "OQ_ss");
#define CASE(T, name, expr) TIME(g, name, (T)(expr))
    CASE(int, "quiet_equal", F2(quiet_equal));
    CASE(int, "quiet_less", F2(quiet_less));
    CASE(int, "quiet_greater_equal", F2(quiet_greater_equal));
    CASE(int, "quiet_unordered", F2(quiet_unordered));
    CASE(int, "signaling_less", F2(signaling_less));
    CASE(int, "totalOrder", bid128_totalOrder(a[i], b[i]));
    CASE(int, "sameQuantum", bid128_sameQuantum(a[i], b[i]));
    CASE(int, "isNaN", bid128_isNaN(a[i]));
    CASE(int, "isZero", bid128_isZero(a[i]));
    CASE(int, "isNormal", bid128_isNormal(a[i]));
    CASE(int, "class", bid128_class(a[i]));
    TIME(g, "minnum", F2(minnum));
    TIME(g, "maxnum", F2(maxnum));
    TIME(g, "maxnum_mag", F2(maxnum_mag));
    TIME(g, "negate", bid128_negate(a[i]));
    TIME(g, "abs", bid128_abs(a[i]));
    TIME(g, "copySign", bid128_copySign(a[i], b[i]));
}

static void integers(void) {
    const char *g = "Integers";
    load("P-fin", "MIX");
    TIME(g, "to_int32_rnint", F1(to_int32_rnint));
    TIME(g, "to_int32_xint", F1(to_int32_xint));
    TIME(g, "to_int64_int", F1(to_int64_int));
    TIME(g, "to_int64_xfloor", F1(to_int64_xfloor));
    TIME(g, "to_uint32_int", F1(to_uint32_int));
    TIME(g, "to_uint64_int", F1(to_uint64_int));
    TIME(g, "llrint", U1(llrint));
    TIME(g, "llround", F1(llround));
    TIME(g, "from_int32", bid128_from_int32((int)a[i].w[BID_LOW_128W]));
    TIME(g, "from_int64", bid128_from_int64((BID_SINT64)a[i].w[BID_LOW_128W]));
    TIME(g, "from_uint64", bid128_from_uint64(a[i].w[BID_LOW_128W]));
    TIME(g, "round_integral_exact", U1(round_integral_exact));
    TIME(g, "round_integral_nearest_even", F1(round_integral_nearest_even));
    TIME(g, "round_integral_nearest_away", F1(round_integral_nearest_away));
    TIME(g, "round_integral_negative", F1(round_integral_negative));
    TIME(g, "round_integral_zero", F1(round_integral_zero));
    TIME(g, "nearbyint", U1(nearbyint));
}

static void exponents(void) {
    const char *g = "Exponents and remainders";
    char cents[] = "0.01", thousandth[] = "1E-3";
    load("P-fin", "MIX");
    Value q = parse(cents);
    TIME(g, "quantize, money", bid128_quantize(a[i], q, 0, &flags));
    MODES("quantize", bid128_quantize(a[i], q, r, &flags));
    TIME(g, "rem, money", F2(rem));
    TIME(g, "fmod, money", F2(fmod));
    TIME(g, "fdim, money", B2(fdim, 0));
    TIME(g, "modf", ({ Value w; Value f = bid128_modf(a[i], &w, &flags);
                       __asm__ volatile("" : : "r"(&w) : "memory"); f; }));
    TIME(g, "frexp", ({ int e; Value f = bid128_frexp(a[i], &e);
                        __asm__ volatile("" : : "r"(&e) : "memory"); f; }));
    TIME(g, "scalbn", bid128_scalbn(a[i], (i & 15) - 8, 0, &flags));
    TIME(g, "ldexp", bid128_ldexp(a[i], (i & 15) - 8, 0, &flags));
    TIME(g, "ilogb", F1(ilogb));
    TIME(g, "logb", F1(logb));
    TIME(g, "quantexp", bid128_quantexp(a[i], &flags));
    TIME(g, "quantum", bid128_quantum(a[i], &flags));
    TIME(g, "nextup", F1(nextup));
    TIME(g, "nextafter", F2(nextafter));
    load("P-gen", "XP");
    q = parse(thousandth);
    TIME(g, "quantize, 30 digits", bid128_quantize(a[i], q, 0, &flags));
    TIME(g, "rem, 30 digits", F2(rem));
    TIME(g, "fmod, 30 digits", F2(fmod));
}

static void formats(void) {
    const char *g = "Text and other formats";
    static char out[100];
    const char *profile[] = {"P-fin", "P-gen"}, *band[] = {"MIX", "XP"}, *kind[] = {"money", "30 digits"};
    for (int k = 0; k < 2; k++) {
        char label[100];
        load(profile[k], band[k]);
        snprintf(label, sizeof label, "to_string, %s", kind[k]);
        TIME_STATEMENT(g, label, bid128_to_string(out, a[i], &flags); __asm__ volatile("" : : "r"(out) : "memory"));
        snprintf(label, sizeof label, "from_string, %s", kind[k]);
        TIME(g, label, bid128_from_string(text[i], 0, &flags));
        snprintf(label, sizeof label, "strtod128, %s", kind[k]);
        TIME(g, label, bid_strtod128(text[i], NULL));
    }
    static BID_UINT64 d64[N];
    static double d[N];
    static float f[N];
    TIME(g, "to_dpd128", bid_to_dpd128(a[i]));
    for (int i = 0; i < n; i++) {
        b[i] = bid_to_dpd128(a[i]);
    }
    TIME(g, "dpd_to_bid128", bid_dpd_to_bid128(b[i]));
    load("P-fin", "MIX");
    for (int i = 0; i < n; i++) {
        d64[i] = bid128_to_bid64(a[i], 0, &flags);
    }
    TIME(g, "to_bid64", bid128_to_bid64(a[i], 0, &flags));
    TIME(g, "bid64_to_bid128", bid64_to_bid128(d64[i], &flags));
    TIME(g, "bid128dd_add", bid128dd_add(d64[i], d64[(i + 1) % N], 0, &flags));
    TIME(g, "bid128dd_mul", bid128dd_mul(d64[i], d64[(i + 1) % N], 0, &flags));
    for (int k = 0; k < 2; k++) {
        char label[100];
        if (k == 1) {
            fill(-1000, 1000, 0, 1);
        }
        snprintf(label, sizeof label, "to_binary64, %s", (k == 0) ? "money" : "34 digits");
        TIME(g, label, U1(to_binary64));
        snprintf(label, sizeof label, "to_binary32, %s", (k == 0) ? "money" : "34 digits");
        TIME(g, label, U1(to_binary32));
    }
    for (int i = 0; i < n; i++) {
        d[i] = bid128_to_binary64(a[i], 0, &flags);
        f[i] = bid128_to_binary32(a[i], 0, &flags);
    }
    TIME(g, "binary64_to_bid128", binary64_to_bid128(d[i], 0, &flags));
    TIME(g, "binary32_to_bid128", binary32_to_bid128(f[i], 0, &flags));
}

// 34-digit inputs, unless the name says otherwise.
static void math(void) {
    const char *g = "exp, log and pow";
    char s[100];
#define MATH(op, low, high)                                                                \
    fill(low, high, 0, 1);                                                                 \
    TIME(g, #op ", " #low " to " #high, U1(op))
    MATH(exp, -20, 20);
    MATH(exp, -0.01, 0.01);
    MATH(exp2, -60, 60);
    MATH(exp10, -10, 10);
    MATH(expm1, -2, 2);
    MATH(expm1, -0.01, 0.01);
    MATH(log, 0.01, 1000);
    MATH(log, 1, 1.01);
    MATH(log2, 0.01, 1000);
    MATH(log10, 0.01, 1000);
    MATH(log1p, -0.5, 2);
    MATH(log1p, -0.01, 0.01);
    n = N;
    for (int i = 0; i < n; i++) {
        snprintf(s, sizeof s, "%d.%02d", (int)(next_random() % 20), (int)(next_random() % 100));
        a[i] = parse(s);
    }
    TIME(g, "exp, numbers like 12.34", U1(exp));
    TIME(g, "exp10, numbers like 12.34", U1(exp10));
    for (int i = 0; i < n; i++) {
        snprintf(s, sizeof s, "%d.%02d", (int)(next_random() % 900 + 1), (int)(next_random() % 100));
        a[i] = parse(s);
    }
    TIME(g, "log, numbers like 123.45", U1(log));
    TIME(g, "log10, numbers like 123.45", U1(log10));
    TIME("Roots", "sqrt, numbers like 123.45", U1(sqrt));
    TIME("Roots", "cbrt, numbers like 123.45", U1(cbrt));
    fill(0.01, 100, -10, 10);
    TIME(g, "pow, power not whole", B2(pow, 0));
    const char *powers[] = {"2", "3", "10", "100", "365", "10950"};
    for (int k = 0; k < 6; k++) {
        fill(1, 1.1, 0, 1);
        snprintf(s, sizeof s, "%s", powers[k]);
        Value y = parse(s);
        snprintf(s, sizeof s, "pow, power %s", powers[k]);
        TIME(g, s, bid128_pow(a[i], y, 0, &flags));
    }
    for (int i = 0; i < n; i++) {
        snprintf(s, sizeof s, "1.%04d", i % 2400 + 1);
        a[i] = parse(s);
    }
    snprintf(s, sizeof s, "30");
    Value thirty = parse(s);
    TIME(g, "pow, numbers like 1.0525, power 30", bid128_pow(a[i], thirty, 0, &flags));

    g = "Roots";
    MATH(cbrt, 0.01, 1000);
    fill(0.01, 1000, 0.01, 1000);
    TIME(g, "hypot, 0.01 to 1000", B2(hypot, 0));

    g = "Trigonometry";
    MATH(sin, -3, 3);
    MATH(cos, -3, 3);
    MATH(tan, -3, 3);
    MATH(sin, 100, 1000);
    MATH(sin, 1e20, 1e21);
    MATH(asin, -1, 1);
    MATH(acos, -1, 1);
    MATH(atan, -10, 10);
    fill(-10, 10, -10, 10);
    TIME(g, "atan2, -10 to 10", B2(atan2, 0));
    MATH(sinh, -5, 5);
    MATH(cosh, -5, 5);
    MATH(tanh, -5, 5);
    MATH(asinh, -100, 100);
    MATH(acosh, 1, 100);
    MATH(atanh, -0.99, 0.99);

    g = "erf and gamma";
    MATH(erf, 0, 1);
    MATH(erf, 1, 3);
    MATH(erf, 3, 8);
    MATH(erfc, 0, 1);
    MATH(erfc, 1, 3);
    MATH(erfc, 3, 8);
    MATH(erfc, 8, 100);
    MATH(tgamma, 1, 3);
    MATH(tgamma, 3, 40);
    MATH(tgamma, 40, 2000);
    MATH(tgamma, -20, 0);
    MATH(lgamma, 1, 3);
    MATH(lgamma, 3, 40);
    MATH(lgamma, 40, 20000);
    MATH(lgamma, -20, 0);
}
#endif

int main(int argc, char **argv) {
    if (argc != 2) {
        puts("usage: bench <swept corpus>");
        return 1;
    }
    root = argv[1];
    init();
    for (double start = now(); now() - start < 3e8;) {} // let the CPU speed up

    const char *adds[] = {"SQ_ss", "SQ_os", "NQ_ss", "NQ_os", "MQ_ss", "MQ_os", "OQ_ss", "OQ_os", "FQ_ss", "FQ_os"};
    const char *muls[] = {"CP", "WP", "XP"};
    const char *divs[] = {"CD", "WD", "XD", "ET", "PT"};
    char label[100];
    const char *g = "Add and subtract";
    for (int k = 0; k < 10; k++) {
        load("P-gen", adds[k]);
        snprintf(label, sizeof label, "add %s", adds[k]);
        TIME(g, label, ADD(a[i], b[i]));
        snprintf(label, sizeof label, "sub %s", adds[k]);
        TIME(g, label, SUB(a[i], b[i]));
    }
    load("P-fin", "MIX");
    TIME(g, "add money", ADD(a[i], b[i]));
    TIME(g, "sub money", SUB(a[i], b[i]));
    g = "Multiply, divide and FMA";
    for (int k = 0; k < 3; k++) {
        load("P-gen", muls[k]);
        snprintf(label, sizeof label, "mul %s", muls[k]);
        TIME(g, label, MUL(a[i], b[i]));
    }
    for (int k = 0; k < 5; k++) {
        load("P-gen", divs[k]);
        snprintf(label, sizeof label, "div %s", divs[k]);
        TIME(g, label, DIV(a[i], b[i]));
    }
    load("FMA", "FN");
    TIME(g, "fma FN", FMA(b[i], c[i], a[i]));
    load("FMA", "FF");
    TIME(g, "fma FF", FMA(b[i], c[i], a[i]));

    // All the files of an operation, shuffled: too many for the CPU to learn the branches.
    const char *mixed = "Mixed inputs";
    n = 0;
    for (int k = 0; k < 10; k++) {
        append("P-gen", adds[k]);
    }
    shuffle();
    TIME(mixed, "add", ADD(a[i], b[i]));
    TIME(mixed, "sub", SUB(a[i], b[i]));
    TIME(mixed, "quiet_less", LESS(a[i], b[i]));
#ifndef RAW
    const char *chained = "Chained";
    CHAIN(chained, "add", bid128_add(x, b[i], 0, &flags));
    MODES("add", B2(add, r));
#endif
    n = 0;
    for (int k = 0; k < 3; k++) {
        append("P-gen", muls[k]);
    }
    shuffle();
    TIME(mixed, "mul", MUL(a[i], b[i]));
#ifndef RAW
    CHAIN(chained, "mul", bid128_mul(x, b[i], 0, &flags));
    MODES("mul", B2(mul, r));
#endif
    n = 0;
    for (int k = 0; k < 5; k++) {
        append("P-gen", divs[k]);
    }
    shuffle();
    TIME(mixed, "div", DIV(a[i], b[i]));
#ifndef RAW
    CHAIN(chained, "div", bid128_div(x, b[i], 0, &flags));
    MODES("div", B2(div, r));
#endif
    n = 0;
    append("FMA", "FN");
    append("FMA", "FF");
    shuffle();
    TIME(mixed, "fma", FMA(b[i], c[i], a[i]));
#ifndef RAW
    CHAIN(chained, "fma", bid128_fma(b[i], c[i], x, 0, &flags));
    MODES("fma", bid128_fma(b[i], c[i], a[i], r, &flags));
#endif

    load("P-fin", "MIX");
    TIME("Integers", "to_int64_rnint", TO_INT64(a[i]));
    load("P-gen", "XP");
    for (int i = 0; i < n; i++) {
        a[i] = parse(text[i] + (text[i][0] == '-'));
    }
    TIME("Roots", "sqrt, 30 digits", SQRT(a[i]));
#ifndef RAW
    CHAIN(chained, "sqrt", bid128_sqrt(x, 0, &flags));
    MODES("sqrt", bid128_sqrt(a[i], r, &flags));
#endif
    TIME("exp, log and pow", "log, 30 digits, wide range", LOG(a[i]));
    for (int i = 0; i < n; i++) {
        snprintf(text[i], sizeof text[i], "%d.%07d", i % 40, i * 2441 % 10000000);
        a[i] = parse(text[i]);
    }
    TIME("exp, log and pow", "exp, numbers like 12.3456789", EXP(a[i]));
#ifndef RAW
    comparisons();
    integers();
    exponents();
    formats();
    math();
#endif
    return 0;
}
