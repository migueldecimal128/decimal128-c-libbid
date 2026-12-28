// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaText.h"

#include <string.h>

static bool isWs(char c) { return c == ' ' || c == '\t'; }

void rt_splitWhitespace(const char *s, RtTokens *out) {
    // Copy into the private buffer (truncate to capacity), then split in place.
    size_t len = strlen(s);
    if (len >= RT_TOKBUF) { len = RT_TOKBUF - 1; }
    memcpy(out->buf, s, len);
    out->buf[len] = '\0';
    out->n = 0;

    size_t i = 0;
    while (i < len) {
        while (i < len && isWs(out->buf[i])) { i += 1; }
        if (i >= len) { break; }
        if (out->n < RT_MAX_TOKENS) {
            out->tok[out->n] = &out->buf[i];
            out->n += 1;
        }
        while (i < len && !isWs(out->buf[i])) { i += 1; }
        out->buf[i] = '\0'; // safe: i <= len, buf[len] already '\0'
        i += 1;
    }
}

int rt_indexOf(const RtTokens *t, const char *target) {
    int i = 0;
    while (i < t->n) {
        if (strcmp(t->tok[i], target) == 0) { return i; }
        i += 1;
    }
    return -1;
}

bool rt_hasPrefix(const char *s, const char *prefix) {
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

void rt_trim(const char *s, char *out, size_t outSize) {
    size_t start = 0;
    size_t end = strlen(s);
    while (start < end && (s[start] == ' ' || s[start] == '\t')) { start += 1; }
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) { end -= 1; }
    size_t n = end - start;
    if (n >= outSize) { n = outSize - 1; }
    memcpy(out, s + start, n);
    out[n] = '\0';
}

bool rt_allCharsIn(const char *s, const char *allowed) {
    size_t i = 0;
    while (s[i] != '\0') {
        if (strchr(allowed, s[i]) == NULL) { return false; }
        i += 1;
    }
    return true;
}

void rt_removingChar(const char *s, char ch, char *out, size_t outSize) {
    size_t j = 0;
    size_t i = 0;
    while (s[i] != '\0' && j + 1 < outSize) {
        if (s[i] != ch) {
            out[j] = s[i];
            j += 1;
        }
        i += 1;
    }
    out[j] = '\0';
}
