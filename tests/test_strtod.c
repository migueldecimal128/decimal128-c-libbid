// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Where the number ends, and the odd cases Q12 to Q14 in LIBBID_QUIRKS.md. readtest
// checks only the value. Also links against Intel's libbid.a.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

typedef struct __attribute__((aligned(16))) {
    uint64_t w[2];
} BID_UINT128;
#include "bid_word_order.h"

BID_UINT128 __bid_strtod128(const char *, char **);
BID_UINT128 __bid_wcstod128(const wchar_t *, wchar_t **);

static const struct {
    const char *text;
    int end;
    uint64_t hi, lo;
} T[] = {
    {"12abc", 2, 0x3040000000000000u, 12},
    {" \t\n-1.5e2 ", 9, 0xb042000000000000u, 15},
    {"1e", 1, 0x3040000000000000u, 1},
    {"1ex", 1, 0x3040000000000000u, 1},
    {".5.", 2, 0x303e000000000000u, 5},
    {"5.", 2, 0x3040000000000000u, 5},
    {"infinite", 3, 0x7800000000000000u, 0},
    {"-INFINITYx", 9, 0xf800000000000000u, 0},
    {"-nan123x", 7, 0xfc00000000000000u, 0},
    {"snan", 0, 0x3040000000000000u, 0},
    {".", 0, 0x3040000000000000u, 0},
    {"", 0, 0x3040000000000000u, 0},
    // Q12: the exponent's sign without digits is taken as part of the number
    {"1e+", 3, 0x7c00000000000000u, 0},
    // Q13: with no number, the end is after the spaces
    {"  x", 2, 0x3040000000000000u, 0},
    // Q14: a sign and a point are a zero
    {"-.", 2, 0xb040000000000000u, 0},
};

int main(void) {
    int fails = 0;
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        wchar_t wide[64];
        for (size_t j = 0; j <= strlen(T[i].text); j++) {
            wide[j] = (wchar_t)(unsigned char)T[i].text[j];
        }
        char *end;
        wchar_t *wideEnd;
        BID_UINT128 a = bidWordOrder(__bid_strtod128(T[i].text, &end));
        BID_UINT128 b = bidWordOrder(__bid_wcstod128(wide, &wideEnd));
        if (a.w[0] != T[i].lo || a.w[1] != T[i].hi || end - T[i].text != T[i].end) {
            printf("FAIL strtod '%s': %016llx%016llx end %d\n", T[i].text, (unsigned long long)a.w[1],
                   (unsigned long long)a.w[0], (int)(end - T[i].text));
            fails++;
        }
        if (b.w[0] != a.w[0] || b.w[1] != a.w[1] || wideEnd - wide != end - T[i].text) {
            printf("FAIL wcstod '%s'\n", T[i].text);
            fails++;
        }
    }
    char *end = (char *)"";
    BID_UINT128 n = bidWordOrder(__bid_strtod128(NULL, &end));
    BID_UINT128 m = bidWordOrder(__bid_strtod128("7", NULL));
    if (end != NULL || n.w[0] != 0 || n.w[1] != 0x3040000000000000u || m.w[0] != 7) {
        printf("FAIL NULL\n");
        fails++;
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
