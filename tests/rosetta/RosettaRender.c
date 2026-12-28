// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaRender.h"

#include <string.h>

#include "decimal.h"

const char *rr_roundName(Round r) {
    switch (r) {
    case ROUND_TIES_TO_EVEN: return "TIES_TO_EVEN";
    case ROUND_TIES_TO_AWAY: return "TIES_TO_AWAY";
    case ROUND_TOWARD_ZERO: return "TOWARD_ZERO";
    case ROUND_TOWARD_POSITIVE: return "TOWARD_POSITIVE";
    case ROUND_TOWARD_NEGATIVE: return "TOWARD_NEGATIVE";
    case ROUND_AWAY_FROM_ZERO: return "AWAY_FROM_ZERO";
    case ROUND_05_UP: return "05_UP";
    default: impossible("unmapped Round");
    }
}

Round rr_roundFromName(const char *name) {
    if (strcmp(name, "TIES_TO_EVEN") == 0) { return ROUND_TIES_TO_EVEN; }
    if (strcmp(name, "TIES_TO_AWAY") == 0) { return ROUND_TIES_TO_AWAY; }
    if (strcmp(name, "TOWARD_ZERO") == 0) { return ROUND_TOWARD_ZERO; }
    if (strcmp(name, "TOWARD_POSITIVE") == 0) { return ROUND_TOWARD_POSITIVE; }
    if (strcmp(name, "TOWARD_NEGATIVE") == 0) { return ROUND_TOWARD_NEGATIVE; }
    if (strcmp(name, "AWAY_FROM_ZERO") == 0) { return ROUND_AWAY_FROM_ZERO; }
    if (strcmp(name, "05_UP") == 0) { return ROUND_05_UP; }
    impossible("unknown rounding name");
}

void rr_flagLetters(const char *letters, char *out, size_t outSize) {
    Flags f = flags_make();
    size_t i = 0;
    while (letters[i] != '\0') {
        char ch = letters[i];
        if (ch == 'x') {
            flags_set(&f, EXC754_INEXACT);
        } else if (ch == 'u') {
            flags_set(&f, EXC754_UNDERFLOW);
        } else if (ch == 'o') {
            flags_set(&f, EXC754_OVERFLOW);
        } else if (ch == 'z') {
            flags_set(&f, EXC754_DIVISION_BY_ZERO);
        } else if (ch == 'i') {
            flags_set(&f, EXC754_INVALID_OPERATION);
        } else {
            impossible("unknown exception letter");
        }
        i += 1;
    }
    char buf[8];
    flags_exceptionLetters(&f, buf);
    size_t n = strlen(buf);
    if (n >= outSize) { n = outSize - 1; }
    memcpy(out, buf, n);
    out[n] = '\0';
}
