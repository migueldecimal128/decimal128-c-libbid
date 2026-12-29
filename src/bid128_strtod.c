// Derived from LIBRARY/src/bid_strtod.h of Intel's IntelRDFPMathLib20U4, rewritten for
// this library. Their license follows.
/*
Copyright (c) 2007-2025, Intel Corp.

All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

   * Redistributions of source code must retain the above copyright notice, this
     list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above copyright notice,
     this list of conditions and the following disclaimer in the documentation
     and/or other materials provided with the distribution.
   * Neither the name of Intel Corporation nor the names of its contributors
     may be used to endorse or promote products derived from this software
     without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED.
IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>
#include <wchar.h>
#include <wctype.h>

#include "bid128_internal.h"

BID_UINT128 d128bid_from_string(char *ps, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_strtod(const char *ps_in, char **endptr, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);
BID_UINT128 d128bid_wcstod(const wchar_t *ps_in, wchar_t **endptr, _IDEC_round rnd_mode, _IDEC_flags *pfpsf);

// The text, of either character type.
typedef struct {
    const char *narrow;
    const wchar_t *wide; // used if narrow is NULL
} Text;

static wchar_t at(Text t, size_t i) {
    return (t.narrow != NULL) ? (wchar_t)(unsigned char)t.narrow[i] : t.wide[i];
}

static bool digitAt(Text t, size_t i) { return at(t, i) >= L'0' && at(t, i) <= L'9'; }

// Whether the lower-case word is at position i, ignoring case.
static bool wordAt(Text t, size_t i, const char *word) {
    for (; *word != 0; i++, word++) {
        wchar_t c = at(t, i);
        c = (c >= L'A' && c <= L'Z') ? c - L'A' + L'a' : c;
        if (c != (wchar_t)*word) {
            return false;
        }
    }
    return true;
}

// The length of the number at the start of the text, or 0 if there is none. Odd cases
// are as in libbid (LIBBID_QUIRKS.md).
static size_t scan(bool *isNaN, Text t) {
    size_t i = (at(t, 0) == L'+' || at(t, 0) == L'-') ? 1 : 0;
    *isNaN = false;
    if (wordAt(t, i, "inf")) {
        return i + ((wordAt(t, i, "infinity")) ? 8 : 3);
    }
    if (wordAt(t, i, "nan")) {
        *isNaN = true;
        for (i += 3; digitAt(t, i); i++) {}
        return i;
    }
    if (!digitAt(t, i) && at(t, i) != L'.') {
        return 0;
    }
    while (digitAt(t, i)) {
        i++;
    }
    if (at(t, i) == L'.') {
        // A lone point is not a number, but one after a sign is.
        if (i == 0 && !digitAt(t, 1)) {
            return 0;
        }
        for (i++; digitAt(t, i); i++) {}
    }
    if (wordAt(t, i, "e") && (at(t, i + 1) == L'+' || at(t, i + 1) == L'-' || digitAt(t, i + 1))) {
        // No digit is required after the exponent's sign.
        for (i += 2; digitAt(t, i); i++) {}
    }
    return i;
}

static BID_UINT128 convert(size_t *length, Text t, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 res = BID128_INIT_LOW_HIGH(0, 0x3040000000000000u);
    bool isNaN;
    *length = scan(&isNaN, t);
    if (*length == 0) {
        return res;
    }
    if (isNaN) {
        res.w[BID_HIGH_128W] = (at(t, 0) == L'-') ? 0xfc00000000000000u : 0x7c00000000000000u;
        return res;
    }
    char *copy = malloc(*length + 1);
    if (copy == NULL) {
        *length = 0;
        return res;
    }
    for (size_t i = 0; i < *length; i++) {
        copy[i] = (char)at(t, i);
    }
    copy[*length] = 0;
    res = d128bid_from_string(copy, rnd_mode, pfpsf);
    free(copy);
    return res;
}

BID_UINT128 d128bid_strtod(const char *ps_in, char **endptr, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 res = BID128_INIT_LOW_HIGH(0, 0x3040000000000000u);
    size_t length = 0;
    if (ps_in != NULL) {
        while (isspace((unsigned char)*ps_in)) {
            ps_in++;
        }
        Text t = {ps_in, NULL};
        res = convert(&length, t, rnd_mode, pfpsf);
        ps_in += length;
    }
    if (endptr != NULL) {
        *endptr = (char *)ps_in;
    }
    return res;
}

BID_UINT128 d128bid_wcstod(const wchar_t *ps_in, wchar_t **endptr, _IDEC_round rnd_mode, _IDEC_flags *pfpsf) {
    BID_UINT128 res = BID128_INIT_LOW_HIGH(0, 0x3040000000000000u);
    size_t length = 0;
    if (ps_in != NULL) {
        while (iswspace((wint_t)*ps_in)) {
            ps_in++;
        }
        Text t = {NULL, ps_in};
        res = convert(&length, t, rnd_mode, pfpsf);
        ps_in += length;
    }
    if (endptr != NULL) {
        *endptr = (wchar_t *)ps_in;
    }
    return res;
}
