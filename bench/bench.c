// SPDX-License-Identifier: MIT
// Times one library: libbid's, or this one, or with -DRAW the decimal128-c engine
// alone. run.py builds and runs all three. Prints nanoseconds per call, the least of
// fifteen passes over the data.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { N = 4096, PASSES = 15 };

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
#define LOG(x) d128_ln_ctx(x, &ctx)
#define TO_INT64(x) d128_toInt64TiesToEven_ctxnull(x, &ctx)
#else
typedef struct __attribute__((aligned(16))) {
    uint64_t w[2];
} Value;
static unsigned int flags;

Value __bid128_add(Value, Value, unsigned int, unsigned int *);
Value __bid128_sub(Value, Value, unsigned int, unsigned int *);
Value __bid128_mul(Value, Value, unsigned int, unsigned int *);
Value __bid128_div(Value, Value, unsigned int, unsigned int *);
Value __bid128_fma(Value, Value, Value, unsigned int, unsigned int *);
Value __bid128_sqrt(Value, unsigned int, unsigned int *);
int __bid128_quiet_less(Value, Value, unsigned int *);
Value __bid128_exp(Value, unsigned int, unsigned int *);
Value __bid128_log(Value, unsigned int, unsigned int *);
long long __bid128_to_int64_rnint(Value, unsigned int *);
Value __bid128_from_string(char *, unsigned int, unsigned int *);
void __bid128_to_string(char *, Value, unsigned int *);

static void init(void) {}
static Value parse(char *s) { return __bid128_from_string(s, 0, &flags); }

#define ADD(x, y) __bid128_add(x, y, 0, &flags)
#define SUB(x, y) __bid128_sub(x, y, 0, &flags)
#define MUL(x, y) __bid128_mul(x, y, 0, &flags)
#define DIV(x, y) __bid128_div(x, y, 0, &flags)
#define FMA(x, y, z) __bid128_fma(x, y, z, 0, &flags)
#define SQRT(x) __bid128_sqrt(x, 0, &flags)
#define LESS(x, y) __bid128_quiet_less(x, y, &flags)
#define EXP(x) __bid128_exp(x, 0, &flags)
#define LOG(x) __bid128_log(x, 0, &flags)
#define TO_INT64(x) __bid128_to_int64_rnint(x, &flags)
#endif

static Value a[N], b[N], c[N];
static char text[N][200];
static int n;
static const char *root;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}

static void load(const char *profile, const char *band) {
    char path[1000], line[700], s1[200], s2[200], s3[200];
    snprintf(path, sizeof path, "%s/%s/%s.txt", root, profile, band);
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        printf("cannot open %s\n", path);
        exit(1);
    }
    for (n = 0; n < N && fgets(line, sizeof line, f) != NULL;) {
        if (line[0] == '#') {
            continue;
        }
        int fields = sscanf(line, "%199s %199s %199s", s1, s2, s3);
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

#define TIME(reps, statement, ...)                                                         \
    do {                                                                                   \
        double best = 1e18;                                                                \
        for (int pass = 0; pass < PASSES; pass++) {                                        \
            double start = now();                                                          \
            for (int rep = 0; rep < (reps); rep++) {                                       \
                for (int i = 0; i < n; i++) {                                              \
                    statement;                                                             \
                }                                                                          \
            }                                                                              \
            double each = (now() - start) / ((double)(reps) * n);                          \
            best = (each < best) ? each : best;                                            \
        }                                                                                  \
        printf(__VA_ARGS__);                                                               \
        printf(" %.2f\n", best);                                                           \
    } while (0)

// Keeps the compiler from dropping the call.
#define KEEP(expr)                                                                         \
    __typeof__(expr) v = (expr);                                                           \
    __asm__ volatile("" : : "r"(&v) : "memory")

int main(int argc, char **argv) {
    if (argc != 2) {
        puts("usage: bench <swept corpus>");
        return 1;
    }
    root = argv[1];
    init();
    for (double start = now(); now() - start < 3e8;) {} // let the CPU speed up

    const char *adds[] = {"SQ_ss", "NQ_ss", "MQ_ss", "OQ_ss", "FQ_ss"};
    for (int k = 0; k < 5; k++) {
        load("P-gen", adds[k]);
        TIME(60, KEEP(ADD(a[i], b[i])), "add_%s", adds[k]);
        TIME(60, KEEP(SUB(a[i], b[i])), "sub_%s", adds[k]);
        if (k == 3) {
            TIME(60, KEEP(LESS(a[i], b[i])), "less");
        }
    }
    const char *muls[] = {"CP", "WP", "XP"};
    for (int k = 0; k < 3; k++) {
        load("P-gen", muls[k]);
        TIME(60, KEEP(MUL(a[i], b[i])), "mul_%s", muls[k]);
    }
    const char *divs[] = {"CD", "WD", "XD", "ET", "PT"};
    for (int k = 0; k < 5; k++) {
        load("P-gen", divs[k]);
        TIME(30, KEEP(DIV(a[i], b[i])), "div_%s", divs[k]);
    }
    const char *fmas[] = {"FN", "FF"};
    for (int k = 0; k < 2; k++) {
        load("FMA", fmas[k]);
        TIME(30, KEEP(FMA(b[i], c[i], a[i])), "fma_%s", fmas[k]);
    }
    load("P-fin", "MIX");
    TIME(60, KEEP(ADD(a[i], b[i])), "add_money");
    TIME(60, KEEP(SUB(a[i], b[i])), "sub_money");
    TIME(60, KEEP(TO_INT64(a[i])), "to_int64");

    load("P-gen", "XP");
#ifndef RAW
    char out[100];
    TIME(20, __bid128_to_string(out, a[i], &flags); __asm__ volatile("" : : "r"(out) : "memory"), "to_string");
    TIME(20, KEEP(__bid128_from_string(text[i], 0, &flags)), "from_string");
#endif
    for (int i = 0; i < n; i++) {
        a[i] = parse(text[i] + (text[i][0] == '-'));
    }
    TIME(20, KEEP(SQRT(a[i])), "sqrt");
    TIME(2, KEEP(LOG(a[i])), "log");
    for (int i = 0; i < n; i++) {
        snprintf(text[i], sizeof text[i], "%d.%07d", i % 40, i * 2441 % 10000000);
        a[i] = parse(text[i]);
    }
    TIME(2, KEEP(EXP(a[i])), "exp");
    return 0;
}
