// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Smoke test: build, link, decode, add, encode. It declares the library's symbol
// itself, so it also links against Intel's libbid.a (configuration 000).
#include <stdint.h>
#include <stdio.h>

typedef struct __attribute__((aligned(16))) {
    uint64_t w[2];
} BID_UINT128;
#include "bid_word_order.h"

BID_UINT128 __bid128_add(BID_UINT128, BID_UINT128, unsigned int, unsigned int *);

#define E0 0x3040000000000000u  // exponent 0
#define SIGN 0x8000000000000000u
#define ONE {{1, E0}}
#define TINY {{1, 0}}           // 1E-6176
// 1 written with 34 digits, plus d in the last one
#define ONE34(d) {{0x38c15b0a00000000u + (d), 0x2ffe314dc6448d93u}}
#define NMAX {{0x378d8e63ffffffffu, 0x5fffed09bead87c0u}}
#define INF {{0, 0x7800000000000000u}}
#define NINF {{0, 0xf800000000000000u}}
#define QNAN {{0, 0x7c00000000000000u}}

static const struct {
    const char *name;
    BID_UINT128 x, y;
    unsigned int rnd, flagsIn, flagsOut;
    BID_UINT128 r;
} T[] = {
    {"1+2", ONE, {{2, E0}}, 0, 0, 0, {{3, E0}}},
    {"1.0+1 keeps exponent -1", {{10, 0x303e000000000000u}}, ONE, 0, 0, 0, {{20, 0x303e000000000000u}}},
    {"1 + a zero far below is exact", ONE, {{0, 0x2f78000000000000u}}, 0, 0, 0, ONE34(0)},
    {"flags accumulate", ONE, {{2, E0}}, 0, 0x04, 0x04, {{3, E0}}},
    {"1+tiny to nearest", ONE, TINY, 0, 0, 0x20, ONE34(0)},
    {"1+tiny down", ONE, TINY, 1, 0, 0x20, ONE34(0)},
    {"1+tiny up", ONE, TINY, 2, 0, 0x20, ONE34(1)},
    {"1+tiny to zero", ONE, TINY, 3, 0, 0x20, ONE34(0)},
    {"1+tiny ties away", ONE, TINY, 4, 0, 0x20, ONE34(0)},
    {"max+max overflow", NMAX, NMAX, 0, 0, 0x28, INF},
    {"max+max to zero", NMAX, NMAX, 3, 0, 0x28, NMAX},
    {"-1+1 down is -0", {{1, SIGN | E0}}, ONE, 1, 0, 0, {{0, SIGN | E0}}},
    {"inf-inf", INF, NINF, 0, 0, 0x01, QNAN},
};

int main(void) {
    int fails = 0;
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        BID_UINT128 want = T[i].r;
        unsigned int f = T[i].flagsIn;
        BID_UINT128 r = bidWordOrder(__bid128_add(bidWordOrder(T[i].x), bidWordOrder(T[i].y), T[i].rnd, &f));
        if (r.w[0] != want.w[0] || r.w[1] != want.w[1] || f != T[i].flagsOut) {
            printf("FAIL %s: %016llx%016llx flags %02x\n", T[i].name,
                   (unsigned long long)r.w[1], (unsigned long long)r.w[0], f);
            fails++;
        }
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
