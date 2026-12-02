// SPDX-License-Identifier: MIT
#include "Flags.h"

int flags_exceptionLetters(const Flags *flags, char *out) {
    int n = 0;
    if (flags_isSet(flags, EXC754_INEXACT)) { out[n] = 'x'; n += 1; }
    if (flags_isSet(flags, EXC754_UNDERFLOW)) { out[n] = 'u'; n += 1; }
    if (flags_isSet(flags, EXC754_OVERFLOW)) { out[n] = 'o'; n += 1; }
    if (flags_isSet(flags, EXC754_DIVISION_BY_ZERO)) { out[n] = 'z'; n += 1; }
    if (flags_isSet(flags, EXC754_INVALID_OPERATION)) { out[n] = 'i'; n += 1; }
    out[n] = '\0';
    return n;
}
