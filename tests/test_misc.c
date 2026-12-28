// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Small things readtest does not check, including Q9, Q15 to Q20 and D7 in LIBBID_QUIRKS.md. Also
// links against Intel's libbid.a, where the D7 checks fail.
#include <stdint.h>
#include <stdio.h>

typedef struct __attribute__((aligned(16))) {
    uint64_t w[2];
} BID_UINT128;
#include "bid_word_order.h"

BID_UINT128 __bid128_scalbn(BID_UINT128, int, unsigned int, unsigned int *);
BID_UINT128 __bid128_ldexp(BID_UINT128, int, unsigned int, unsigned int *);
BID_UINT128 __bid128_scalbln(BID_UINT128, long, unsigned int, unsigned int *);
BID_UINT128 __bid128_nan(const char *);
BID_UINT128 __bid64_to_bid128(unsigned long long, unsigned int *);
unsigned long long __bid128_to_bid64(BID_UINT128, unsigned int, unsigned int *);
unsigned int __bid128_to_bid32(BID_UINT128, unsigned int, unsigned int *);
BID_UINT128 __bid128_exp10(BID_UINT128, unsigned int, unsigned int *);
BID_UINT128 __bid128_cbrt(BID_UINT128, unsigned int, unsigned int *);
BID_UINT128 __bid128_log1p(BID_UINT128, unsigned int, unsigned int *);
BID_UINT128 __bid128_pow(BID_UINT128, BID_UINT128, unsigned int, unsigned int *);
int __bid_is754(void);
int __bid_is754R(void);

static int fails;

static void check(const char *name, BID_UINT128 r, uint64_t hi, uint64_t lo, unsigned int f, unsigned int wantFlags) {
    if (r.w[1] != hi || r.w[0] != lo || f != wantFlags) {
        printf("FAIL %s: %016llx%016llx flags %02x\n", name, (unsigned long long)r.w[1], (unsigned long long)r.w[0], f);
        fails++;
    }
}

static void checkScalb(const char *name, BID_UINT128 x, int n, unsigned int flagsIn, uint64_t hi, uint64_t lo, unsigned int flagsOut) {
    BID_UINT128 r;
    unsigned int f = flagsIn;
    r = bidWordOrder(__bid128_scalbn(bidWordOrder(x), n, 0, &f));
    check(name, r, hi, lo, f, flagsOut);
    f = flagsIn;
    r = bidWordOrder(__bid128_ldexp(bidWordOrder(x), n, 0, &f));
    check(name, r, hi, lo, f, flagsOut);
    f = flagsIn;
    r = bidWordOrder(__bid128_scalbln(bidWordOrder(x), n, 0, &f));
    check(name, r, hi, lo, f, flagsOut);
}

int main(void) {
    // D7: 33 digits just below 10^33 at the top exponent, times 10
    BID_UINT128 below = {{5, 0x5ffe314dc6448d93u}};
    checkScalb("D7", below, 1, 0, 0x5fffed09bead87beu, 0x0000000000000032u, 0);
    BID_UINT128 nines = {{0x38c15b09ffffffffu, 0x5ffe314dc6448d93u}};
    checkScalb("D7, 33 nines", nines, 1, 0, 0x5fffed09bead87c0u, 0x378d8e63fffffff6u, 0);
    checkScalb("33 nines, overflow", nines, 2, 0, 0x7800000000000000u, 0, 0x28);
    // 10^33 has 34 digits, so there is no room
    BID_UINT128 full = {{0x38c15b0a00000000u, 0x5ffe314dc6448d93u}};
    checkScalb("34 digits, overflow", full, 1, 0, 0x7800000000000000u, 0, 0x28);
    // a smaller coefficient is padded as it should be
    BID_UINT128 one = {{1, 0x5ffe000000000000u}};
    checkScalb("padded", one, 1, 0, 0x5ffe000000000000u, 10, 0);
    // Q9: 10E-6176 / 10 is exact
    BID_UINT128 ten = {{10, 0}};
    checkScalb("exact", ten, -1, 0, 0, 1, 0);
    checkScalb("Q9", ten, -1, 0x20, 0, 1, 0x30);

    const uint64_t E0 = 0x3040000000000000u, SIGN = 0x8000000000000000u;
    BID_UINT128 zero = {{0, E0}}, negZero = {{0, SIGN | E0}}, zero3 = {{0, 0x3046000000000000u}};
    BID_UINT128 unit = {{1, E0}}, two = {{2, E0}}, three = {{3, E0}}, negThree = {{3, SIGN | E0}};
    BID_UINT128 negInf = {{0, 0xf800000000000000u}}, snan = {{9, 0x7e00000000000000u}}, r;
    unsigned int f = 0;
    r = bidWordOrder(__bid128_cbrt(bidWordOrder(negZero), 0, &f));
    check("cbrt(-0)", r, SIGN | E0, 0, f, 0);
    r = bidWordOrder(__bid128_cbrt(bidWordOrder(zero3), 0, &f));
    check("cbrt(0E+3)", r, E0 + 0x0002000000000000u, 0, f, 0);
    r = bidWordOrder(__bid128_exp10(bidWordOrder(negInf), 0, &f));
    check("exp10(-Infinity)", r, E0, 0, f, 0);
    r = bidWordOrder(__bid128_log1p(bidWordOrder(zero), 1, &f));
    check("Q16 down", r, SIGN | E0, 0, f, 0);
    r = bidWordOrder(__bid128_log1p(bidWordOrder(zero), 0, &f));
    check("log1p(0)", r, E0, 0, f, 0);
    r = bidWordOrder(__bid128_pow(bidWordOrder(zero3), bidWordOrder(two), 0, &f));
    check("pow(0E+3,2)", r, E0 + 0x000c000000000000u, 0, f, 0);
    r = bidWordOrder(__bid128_pow(bidWordOrder(negZero), bidWordOrder(three), 0, &f));
    check("pow(-0,3)", r, SIGN | E0, 0, f, 0);
    r = bidWordOrder(__bid128_pow(bidWordOrder(negZero), bidWordOrder(negThree), 0, &f));
    check("pow(-0,-3)", r, 0xf800000000000000u, 0, f, 0x04);
    f = 0;
    r = bidWordOrder(__bid128_pow(bidWordOrder(unit), bidWordOrder(snan), 0, &f));
    check("Q18", r, E0, 1, f, 0x01);

    f = 0;
    r = bidWordOrder(__bid64_to_bid128(0x7c00000000000007u, &f));
    check("Q19", r, 0x7c00000000000000u, 7000000000000000000u, f, 0);
    BID_UINT128 nan7 = {{7, 0x7c00000000000000u}};
    r.w[1] = __bid128_to_bid64(bidWordOrder(nan7), 0, &f);
    r.w[0] = 0;
    check("Q19 back", r, 0x7c00000000000000u, 0, f, 0);
    // 10E-399 is exactly 1E-398
    BID_UINT128 tiny = {{10, (uint64_t)(6176 - 399) << 49}};
    r.w[1] = __bid128_to_bid64(bidWordOrder(tiny), 0, &f);
    check("exact", r, 1, 0, f, 0);
    f = 0x20;
    r.w[1] = __bid128_to_bid64(bidWordOrder(tiny), 0, &f);
    check("Q20", r, 1, 0, f, 0x30);
    BID_UINT128 tiny32 = {{10, (uint64_t)(6176 - 102) << 49}};
    f = 0x20;
    r.w[1] = __bid128_to_bid32(bidWordOrder(tiny32), 0, &f);
    check("Q20 bid32", r, 1, 0, f, 0x30);

    check("nan(NULL)", bidWordOrder(__bid128_nan(NULL)), 0x7c00000000000000u, 0, 0, 0);
    check("nan(12)", bidWordOrder(__bid128_nan("12")), 0x7c00000000000000u, 12, 0, 0);
    if (__bid_is754() != 0 || __bid_is754R() != 1) {
        printf("FAIL is754\n");
        fails++;
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
