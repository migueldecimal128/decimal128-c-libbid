// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaDectest.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "decimal.h"
#include "RosettaShared.h"
#include "RosettaRender.h"
#include "RosettaText.h"

static void copyField(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) { n = cap - 1; }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void toLowerInPlace(char *s) {
    size_t i = 0;
    while (s[i] != '\0') {
        s[i] = (char)tolower((unsigned char)s[i]);
        i += 1;
    }
}

void dt_resetEnv(DectestEnv *env) {
    env->precision = 34;
    env->rounding = ROUND_TIES_TO_EVEN;
    env->roundingSupported = true;
}

// Strip a leftmost "--" comment and trim leading/trailing whitespace into out.
// The leftmost `--` outside a single- or double-quoted operand, or NULL
// (dqbas504 toSci '--1', dqbas555 toSci '1E--1'; RosettaHarnessAlignmentWorkOrder.md
// Phase 4). A doubled quote inside a quoted operand toggles twice.
static const char *findComment(const char *line) {
    char quote = 0;
    const char *p = line;
    while (*p != '\0') {
        if (quote == 0) {
            if (*p == '\'' || *p == '"') {
                quote = *p;
            } else if (p[0] == '-' && p[1] == '-') {
                return p;
            }
        } else if (*p == quote) {
            quote = 0;
        }
        p += 1;
    }
    return NULL;
}

static void stripCommentTrim(const char *line, char *out, size_t outSize) {
    const char *dd = findComment(line);
    size_t len = (dd != NULL) ? (size_t)(dd - line) : strlen(line);
    char tmp[RC_TEXT];
    if (len >= sizeof tmp) { len = sizeof tmp - 1; }
    memcpy(tmp, line, len);
    tmp[len] = '\0';
    rt_trim(tmp, out, outSize);
}

// Map a dectest rounding-mode name (lower-cased) onto env. half_down is
// unsupported (cases under it are skipped); an unknown mode is a loud
// parser-drift error.
static void applyRounding(DectestEnv *env, const char *value) {
    if (strcmp(value, "half_even") == 0) { env->rounding = ROUND_TIES_TO_EVEN; env->roundingSupported = true; return; }
    if (strcmp(value, "half_up") == 0) { env->rounding = ROUND_TIES_TO_AWAY; env->roundingSupported = true; return; }
    if (strcmp(value, "ceiling") == 0) { env->rounding = ROUND_TOWARD_POSITIVE; env->roundingSupported = true; return; }
    if (strcmp(value, "floor") == 0) { env->rounding = ROUND_TOWARD_NEGATIVE; env->roundingSupported = true; return; }
    if (strcmp(value, "down") == 0) { env->rounding = ROUND_TOWARD_ZERO; env->roundingSupported = true; return; }
    if (strcmp(value, "up") == 0) { env->rounding = ROUND_AWAY_FROM_ZERO; env->roundingSupported = true; return; }
    if (strcmp(value, "05up") == 0) { env->rounding = ROUND_05_UP; env->roundingSupported = true; return; }
    if (strcmp(value, "half_down") == 0) {
        env->roundingSupported = false;
        return;
    }
    impossible("dectest: unsupported rounding mode directive");
}

// Apply a `key: value` directive to env. Only precision and rounding matter to
// Rosetta; other directives (version/extended/clamp/maxexponent/...) are ignored.
static void applyDirective(DectestEnv *env, const char *line) {
    const char *colon = strchr(line, ':');
    if (colon == NULL) { return; }

    char rawKey[64];
    size_t klen = (size_t)(colon - line);
    if (klen >= sizeof rawKey) { klen = sizeof rawKey - 1; }
    memcpy(rawKey, line, klen);
    rawKey[klen] = '\0';
    char key[64];
    rt_trim(rawKey, key, sizeof key);
    toLowerInPlace(key);

    char value[64];
    rt_trim(colon + 1, value, sizeof value);
    toLowerInPlace(value);

    if (strcmp(key, "precision") == 0) {
        char *end = NULL;
        long n = strtol(value, &end, 10);
        if (end != NULL && *end == '\0' && end != value) { env->precision = (int)n; }
    } else if (strcmp(key, "rounding") == 0) {
        applyRounding(env, value);
    }
}

// Parse one quoted/bare operand from s starting at *i (after skipping spaces/
// tabs). Writes the unquoted value into out (cap). Advances *i past the token.
// Returns false if there is no token. A doubled quote inside a quoted token is a
// literal quote.
static bool nextOperand(const char *s, int *i, char *out, size_t cap) {
    int n = (int)strlen(s);
    while (*i < n && (s[*i] == ' ' || s[*i] == '\t')) { *i += 1; }
    if (*i >= n) { return false; }

    size_t o = 0;
    char first = s[*i];
    if (first == '\'' || first == '"') {
        char q = first;
        int k = *i + 1;
        while (k < n) {
            char c = s[k];
            if (c == q) {
                if (k + 1 < n && s[k + 1] == q) {
                    if (o + 1 < cap) { out[o] = q; o += 1; }
                    k += 2;
                    continue;
                }
                k += 1; // closing quote
                break;
            }
            if (o + 1 < cap) { out[o] = c; o += 1; }
            k += 1;
        }
        out[o] = '\0';
        *i = k;
        return true;
    }
    int k = *i;
    while (k < n && s[k] != ' ' && s[k] != '\t') {
        if (o + 1 < cap) { out[o] = s[k]; o += 1; }
        k += 1;
    }
    out[o] = '\0';
    *i = k;
    return true;
}

// Map a single lower-cased condition token to an Exception754 bit on f (the five
// GDAS conditions with a flag counterpart; others have none and are ignored).
static void setConditionFlag(Flags *f, const char *cond) {
    if (strcmp(cond, "invalid_operation") == 0 || strcmp(cond, "division_undefined") == 0
        || strcmp(cond, "division_impossible") == 0 || strcmp(cond, "conversion_syntax") == 0) {
        flags_set(f, EXC754_INVALID_OPERATION);
    } else if (strcmp(cond, "division_by_zero") == 0) {
        flags_set(f, EXC754_DIVISION_BY_ZERO);
    } else if (strcmp(cond, "overflow") == 0) {
        flags_set(f, EXC754_OVERFLOW);
    } else if (strcmp(cond, "underflow") == 0) {
        flags_set(f, EXC754_UNDERFLOW);
    } else if (strcmp(cond, "inexact") == 0) {
        flags_set(f, EXC754_INEXACT);
    }
}

// Build the canonical flag string from the RHS condition tokens (the result
// token, a number/NaN, never matches a condition name, so it contributes none).
static void conditionsToFlags(const char *rhs, char *out) {
    Flags f = flags_make();
    char tok[64];
    int i = 0;
    int n = (int)strlen(rhs);
    while (i < n) {
        while (i < n && (rhs[i] == ' ' || rhs[i] == '\t')) { i += 1; }
        if (i >= n) { break; }
        size_t o = 0;
        while (i < n && rhs[i] != ' ' && rhs[i] != '\t') {
            if (o + 1 < sizeof tok) { tok[o] = (char)tolower((unsigned char)rhs[i]); o += 1; }
            i += 1;
        }
        tok[o] = '\0';
        setConditionFlag(&f, tok);
    }
    flags_exceptionLetters(out, &f);
}

bool dt_parseLine(DectestEnv *env, const char *line, RosettaCase *out) {
    char work[RC_TEXT];
    stripCommentTrim(line, work, sizeof work);
    if (work[0] == '\0') { return false; }

    const char *arrow = strstr(work, "->");
    // Directive: contains ':' but is not a test case.
    if (strchr(work, ':') != NULL && arrow == NULL) {
        applyDirective(env, work);
        return false;
    }
    if (arrow == NULL) { return false; }
    if (!env->roundingSupported) { return false; }

    // Split at the first "->".
    char lhs[RC_TEXT];
    size_t llen = (size_t)(arrow - work);
    if (llen >= sizeof lhs) { llen = sizeof lhs - 1; }
    memcpy(lhs, work, llen);
    lhs[llen] = '\0';
    const char *rhs = arrow + 2;

    // LHS = "<id> <op> <operandText...>": read id and op, the rest is operands.
    int li = 0;
    int ln = (int)strlen(lhs);
    char id[64];
    char op[64];
    if (!nextOperand(lhs, &li, id, sizeof id)) { return false; }
    if (!nextOperand(lhs, &li, op, sizeof op)) { return false; }
    while (li < ln && (lhs[li] == ' ' || lhs[li] == '\t')) { li += 1; }
    const char *operandText = &lhs[li];

    // Extract up to three operands; drop the case on a "#" encoding placeholder.
    char operands[RC_MAX_OPERANDS][RC_OPSTR];
    int numOps = 0;
    int oi = 0;
    while (numOps < RC_MAX_OPERANDS && nextOperand(operandText, &oi, operands[numOps], RC_OPSTR)) {
        if (strcmp(operands[numOps], "#") == 0) { return false; }
        numOps += 1;
    }
    if (numOps < 1) { return false; }

    // Parse-time vector filters + stage-1 operator partition, from the shared
    // data (resources/rosetta/dectest.map): the `precision` scope rule, then the
    // include map, matched lower-cased. (This parser applies the `rounding` and
    // `null-operand` scope rules itself; test_rosetta_coverage checks they agree
    // with the data.) A token runner.exclude lists for this runner is dropped.
    const char *precision = rshared_scope("dectest", "precision");
    if (precision == NULL || env->precision != atoi(precision)) { return false; }
    toLowerInPlace(op);
    int canonical = rshared_includeOp("dectest", op);
    if (canonical < 0) { return false; }
    if (rshared_runnerExcludes(rshared_runner(), "dectest", op)) { return false; }

    // Result = first RHS operand.
    char result[RC_OPSTR];
    int ri = 0;
    if (!nextOperand(rhs, &ri, result, sizeof result)) { return false; }

    memset(out, 0, sizeof *out);
    out->source = SRC_DECTEST;
    copyField(out->text, sizeof out->text, work);
    out->canonicalOp = canonical;
    copyField(out->rounding, sizeof out->rounding, rr_roundName(env->rounding));
    int j = 0;
    while (j < numOps) {
        memcpy(out->operands[j], operands[j], RC_OPSTR);
        j += 1;
    }
    out->numOperands = numOps;
    copyField(out->resultStr, sizeof out->resultStr, result);
    conditionsToFlags(rhs, out->expectedFlags);
    out->hasTraps = false;
    out->traps[0] = '\0';
    return true;
}
