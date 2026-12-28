// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_TEXT_H
#define DECIMAL128C_ROSETTA_TEXT_H

#include <stdbool.h>
#include <stddef.h>

// Rosetta -- the text primitives (Rosetta.md §5/§13 support).
//
// Every string/token operation the parsers and dialect need is named here, so
// the host string idioms live in ONE file. The parser bodies call only these
// named primitives; this is the single file a port reimplements (the rest of
// the harness transliterates unchanged). An absent index is the -1 sentinel
// (the C convention).

#define RT_MAX_TOKENS 16
#define RT_TOKBUF 512

// A tokenization result: a private mutable copy of the input split in place,
// with pointers into it. Fixed capacity (test code, no heap); excess tokens
// past RT_MAX_TOKENS are dropped (n caps at RT_MAX_TOKENS).
typedef struct {
    char buf[RT_TOKBUF];
    char *tok[RT_MAX_TOKENS];
    int n;
} RtTokens;

// Tokenize on runs of space/tab, dropping empty tokens.
void rt_splitWhitespace(const char *s, RtTokens *out);

// Index of the first token equal to target, or -1 if absent.
int rt_indexOf(const RtTokens *t, const char *target);

// True iff s starts with prefix.
bool rt_hasPrefix(const char *s, const char *prefix);

// Copy s with leading/trailing space and tab removed into out (NUL-terminated,
// truncated to outSize).
void rt_trim(const char *s, char *out, size_t outSize);

// True iff every character of s is one of `allowed`. Vacuously true for the
// empty string (callers that need non-empty guard it themselves).
bool rt_allCharsIn(const char *s, const char *allowed);

// Copy s with every occurrence of ch removed into out (NUL-terminated,
// truncated to outSize).
void rt_removingChar(const char *s, char ch, char *out, size_t outSize);

#endif
