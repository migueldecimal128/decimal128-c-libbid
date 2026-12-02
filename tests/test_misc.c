// SPDX-License-Identifier: MIT
// Small things readtest does not check, including Q8 and Q9 in LIBBID_QUIRKS.md. Also
// links against Intel's libbid.a.
#include <stdint.h>
#include <stdio.h>

typedef struct __attribute__((aligned(16))) {
    uint64_t w[2];
} BID_UINT128;

BID_UINT128 __bid128_scalbn(BID_UINT128, int, unsigned int, unsigned int *);
BID_UINT128 __bid128_ldexp(BID_UINT128, int, unsigned int, unsigned int *);
BID_UINT128 __bid128_scalbln(BID_UINT128, long, unsigned int, unsigned int *);
BID_UINT128 __bid128_nan(const char *);
int __bid_is754(void);
int __bid_is754R(void);

static int fails;

static void check(const char *name, BID_UINT128 r, uint64_t hi, uint64_t lo, unsigned int f, unsigned int wantFlags) {
    if (r.w[1] != hi || r.w[0] != lo || f != wantFlags) {
        printf("FAIL %s: %016llx%016llx flags %02x\n", name, (unsigned long long)r.w[1], (unsigned long long)r.w[0], f);
        fails++;
    }
}

static void scalb(const char *name, BID_UINT128 x, int n, unsigned int flagsIn, uint64_t hi, uint64_t lo, unsigned int flagsOut) {
    BID_UINT128 r;
    unsigned int f = flagsIn;
    r = __bid128_scalbn(x, n, 0, &f);
    check(name, r, hi, lo, f, flagsOut);
    f = flagsIn;
    r = __bid128_ldexp(x, n, 0, &f);
    check(name, r, hi, lo, f, flagsOut);
    f = flagsIn;
    r = __bid128_scalbln(x, n, 0, &f);
    check(name, r, hi, lo, f, flagsOut);
}

int main(void) {
    // Q8: 33 digits just below 10^33 at the top exponent, times 10
    BID_UINT128 below = {{5, 0x5ffe314dc6448d93u}};
    scalb("Q8", below, 1, 0, 0x7800000000000000u, 0, 0x28);
    // a smaller coefficient is padded as it should be
    BID_UINT128 one = {{1, 0x5ffe000000000000u}};
    scalb("padded", one, 1, 0, 0x5ffe000000000000u, 10, 0);
    // Q9: 10E-6176 / 10 is exact
    BID_UINT128 ten = {{10, 0}};
    scalb("exact", ten, -1, 0, 0, 1, 0);
    scalb("Q9", ten, -1, 0x20, 0, 1, 0x30);

    check("nan(NULL)", __bid128_nan(NULL), 0x7c00000000000000u, 0, 0, 0);
    check("nan(12)", __bid128_nan("12"), 0x7c00000000000000u, 12, 0, 0);
    if (__bid_is754() != 0 || __bid_is754R() != 1) {
        printf("FAIL is754\n");
        fails++;
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
