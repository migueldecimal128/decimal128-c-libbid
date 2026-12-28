// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// What readtest does not check: the exact text from to_string, and the odd cases of
// from_string listed in LIBBID_QUIRKS.md. Also links against Intel's libbid.a.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct __attribute__((aligned(16))) {
    uint64_t w[2];
} BID_UINT128;

BID_UINT128 __bid128_from_string(char *, unsigned int, unsigned int *);
void __bid128_to_string(char *, BID_UINT128, unsigned int *);

// Text in, incoming flags, rounding, text of the result, flags after.
static const struct {
    const char *in;
    unsigned int flagsIn, rnd;
    const char *out;
    unsigned int flagsOut;
} T[] = {
    {"0", 0, 0, "+0E+0", 0},
    {"-0.00", 0, 0, "-0E-2", 0},
    {"100", 0, 0, "+100E+0", 0},
    {"100000000000000000", 0, 0, "+100000000000000000E+0", 0},
    {"9999999999999999999999999999999999e6111", 0, 0, "+9999999999999999999999999999999999E+6111", 0},
    {"1e-6176", 0, 0, "+1E-6176", 0},
    {"-inf", 0, 0, "-Inf", 0},
    {"-nan", 0, 0, "-NaN", 0},
    {"-snan", 0, 0, "-SNaN", 0},
    // Q1: malformed text raises no flag
    {"abc", 0, 0, "+NaN", 0},
    // Q2: text after the exponent is ignored
    {"1e5xyz", 0, 0, "+1E+5", 0},
    // Q3: the sign is lost when text after the digits is malformed
    {"-1x", 0, 0, "+NaN", 0},
    {"-x", 0, 0, "-NaN", 0},
    // Q4: anything may follow snan, and one digit or point may come before it
    {"snanxyz", 0, 0, "+SNaN", 0},
    {"5snan", 0, 0, "+SNaN", 0},
    // Q5: zero with a far-too-small exponent is flagged, and may become nonzero
    {"0e-7000", 0, 0, "+0E-6176", 0x30},
    {"0e-7000", 0, 2, "+1E-6176", 0x30},
    // Q6: an inexact flag already set makes an exact tiny result underflow
    {"10e-6177", 0, 0, "+1E-6176", 0},
    {"10e-6177", 0x20, 0, "+1E-6176", 0x30},
    // Q7: a point with no digits is zero
    {".", 0, 0, "+0E+0", 0},
};

int main(void) {
    int fails = 0;
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        char in[100], out[100];
        strcpy(in, T[i].in);
        unsigned int f = T[i].flagsIn, g = 0;
        BID_UINT128 x = __bid128_from_string(in, T[i].rnd, &f);
        __bid128_to_string(out, x, &g);
        if (strcmp(out, T[i].out) != 0 || f != T[i].flagsOut || g != 0) {
            printf("FAIL %s rnd %u: %s flags %02x\n", in, T[i].rnd, out, f);
            fails++;
        }
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
