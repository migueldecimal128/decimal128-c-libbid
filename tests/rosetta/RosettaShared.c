// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaShared.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RosettaCanonicalOp.h"
#include "RosettaText.h"

// Reads resources/rosetta/{files.index, <source>.map, <source>.skip,
// runner.exclude, expected.tsv} once, into buffers kept for the process
// lifetime. Fields are tab-separated; `#` starts a comment line. See the header.

#ifndef ROSETTA_DATA_DIR
#define ROSETTA_DATA_DIR "."
#endif

#define PORT "c"

#define MAX_ERRORS 32
#define MAX_FILES 1024
#define MAX_MAP 1024
#define MAX_SKIP_DEFS 64
#define MAX_SKIP_LINES 1024
#define MAX_SKIP_ATTRS 16
#define MAX_RUNNER_EXCL 128
#define MAX_EXPECTED 4096
#define MAX_FIELDS 6

typedef struct {
    const char *source;
    const char *kind;   // scope / include / exclude
    const char *token;  // scope: the rule
    const char *value;  // scope value, canonical op name, or reason
    int op;             // include: the CanonicalOp
} MapEntry;

typedef struct {
    const char *source;
    const char *tag;
    const char *text;   // line: the exact line; attr: the comma-separated ops
    const char *attr;   // attr: the attribute token; line: NULL
} SkipEntry;

typedef struct {
    const char *port;
    const char *runner; // "" = every runner
    const char *source;
    const char *token;
} RunnerExcl;

typedef struct {
    const char *runner;
    const char *source;
    const char *file;
    int cases;
    int skipped;
} ExpectedRow;

static bool gLoaded = false;
static char *gErrors[MAX_ERRORS];
static int gNErrors = 0;
static const char *gFileSource[MAX_FILES];
static const char *gFileName[MAX_FILES];
static int gNFiles = 0;
static MapEntry gMap[MAX_MAP];
static int gNMap = 0;
static SkipEntry gSkip[MAX_SKIP_LINES];
static int gNSkip = 0;
static SkipEntry gAttr[MAX_SKIP_ATTRS];
static int gNAttr = 0;
static RunnerExcl gExcl[MAX_RUNNER_EXCL];
static int gNExcl = 0;
static ExpectedRow gExpected[MAX_EXPECTED];
static int gNExpected = 0;

static void addError(const char *msg, const char *file, int line) {
    if (gNErrors >= MAX_ERRORS) { return; }
    char buf[512];
    if (line > 0) {
        snprintf(buf, sizeof buf, "%s:%d: %s", file, line, msg);
    } else {
        snprintf(buf, sizeof buf, "%s: %s", file, msg);
    }
    size_t n = strlen(buf) + 1;
    gErrors[gNErrors] = malloc(n);
    if (gErrors[gNErrors] != NULL) {
        memcpy(gErrors[gNErrors], buf, n);
        gNErrors += 1;
    }
}

// The whole file, NUL-terminated, or NULL (with an error unless optional).
static char *readAll(const char *name, bool optional) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", ROSETTA_DATA_DIR, name);
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        if (!optional) { addError("cannot open", path, 0); }
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = (size >= 0) ? malloc((size_t)size + 1) : NULL;
    if (buf == NULL) {
        fclose(f);
        addError("out of memory", path, 0);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)size, f);
    buf[got] = '\0';
    fclose(f);
    return buf;
}

static char *trimInPlace(char *s) {
    while (*s == ' ') { s += 1; }
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\r')) { s[--n] = '\0'; }
    return s;
}

// Split a line on tabs into exactly `count` fields (the last keeps any further
// tabs). Returns false if there are fewer or one is blank.
static bool splitFields(char *line, int count, char **out) {
    int n = 0;
    char *p = line;
    while (n < count - 1) {
        char *tab = strchr(p, '\t');
        if (tab == NULL) { return false; }
        *tab = '\0';
        out[n] = trimInPlace(p);
        n += 1;
        p = tab + 1;
    }
    out[n] = trimInPlace(p);
    int i = 0;
    while (i < count) {
        if (out[i][0] == '\0') { return false; }
        i += 1;
    }
    return true;
}

// Walk the data lines of buf (not blank, not a # comment), calling fn on each.
typedef void (*LineFn)(char *line, const char *file, int number, const char *arg);

static void eachLine(char *buf, const char *file, LineFn fn, const char *arg) {
    if (buf == NULL) { return; }
    int number = 0;
    char *p = buf;
    while (*p != '\0') {
        char *nl = strchr(p, '\n');
        if (nl != NULL) { *nl = '\0'; }
        number += 1;
        char *t = p;
        while (*t == ' ' || *t == '\t') { t += 1; }
        if (*t != '\0' && *t != '#' && *t != '\r') { fn(p, file, number, arg); }
        if (nl == NULL) { break; }
        p = nl + 1;
    }
}

static void onFile(char *line, const char *file, int number, const char *arg) {
    (void)arg;
    char *f[2];
    if (!splitFields(line, 2, f)) { addError("expected <source>\\t<file>", file, number); return; }
    if (gNFiles >= MAX_FILES) { addError("too many files (raise MAX_FILES)", file, number); return; }
    gFileSource[gNFiles] = f[0];
    gFileName[gNFiles] = f[1];
    gNFiles += 1;
}

static void onMap(char *line, const char *file, int number, const char *source) {
    char *f[3];
    if (!splitFields(line, 3, f)) { addError("expected 3 tab-separated fields", file, number); return; }
    if (gNMap >= MAX_MAP) { addError("too many map entries (raise MAX_MAP)", file, number); return; }
    MapEntry *e = &gMap[gNMap];
    e->source = source;
    e->kind = f[0];
    e->token = f[1];
    e->value = f[2];
    e->op = -1;
    if (strcmp(f[0], "include") == 0) {
        e->op = op_byName(f[2]);
        if (e->op < 0) {
            char msg[256];
            snprintf(msg, sizeof msg, "%s includes %s, which is no CanonicalOp", f[1], f[2]);
            addError(msg, file, number);
            return;
        }
    } else if (strcmp(f[0], "scope") != 0 && strcmp(f[0], "exclude") != 0) {
        addError("unknown entry kind", file, number);
        return;
    }
    gNMap += 1;
}

static void onSkip(char *line, const char *file, int number, const char *source) {
    char *f[4];
    if (line[0] == '=') { return; }  // a reason definition; the tag is what we report
    if (strncmp(line, "line\t", 5) == 0) {
        if (!splitFields(line, 3, f)) { addError("expected line\\t<tag>\\t<line>", file, number); return; }
        if (gNSkip >= MAX_SKIP_LINES) { addError("too many skips (raise MAX_SKIP_LINES)", file, number); return; }
        gSkip[gNSkip].source = source;
        gSkip[gNSkip].tag = f[1];
        gSkip[gNSkip].text = f[2];
        gSkip[gNSkip].attr = NULL;
        gNSkip += 1;
        return;
    }
    if (strncmp(line, "attr\t", 5) == 0) {
        if (!splitFields(line, 4, f)) { addError("expected attr\\t<tag>\\t<ops>\\t<attribute>", file, number); return; }
        if (gNAttr >= MAX_SKIP_ATTRS) { addError("too many attr skips (raise MAX_SKIP_ATTRS)", file, number); return; }
        gAttr[gNAttr].source = source;
        gAttr[gNAttr].tag = f[1];
        gAttr[gNAttr].text = f[2];
        gAttr[gNAttr].attr = f[3];
        gNAttr += 1;
        return;
    }
    addError("unknown entry", file, number);
}

static void onRunnerExclude(char *line, const char *file, int number, const char *arg) {
    (void)arg;
    char *f[4];
    if (!splitFields(line, 4, f)) { addError("expected 4 tab-separated fields", file, number); return; }
    if (gNExcl >= MAX_RUNNER_EXCL) { addError("too many exclusions (raise MAX_RUNNER_EXCL)", file, number); return; }
    char *colon = strchr(f[0], ':');
    const char *runner = "";
    if (colon != NULL) {
        *colon = '\0';
        runner = colon + 1;
    }
    gExcl[gNExcl].port = f[0];
    gExcl[gNExcl].runner = runner;
    gExcl[gNExcl].source = f[1];
    gExcl[gNExcl].token = f[2];
    gNExcl += 1;
}

static void onExpected(char *line, const char *file, int number, const char *arg) {
    (void)arg;
    char *f[6];
    if (!splitFields(line, 6, f)) { addError("expected 6 tab-separated fields", file, number); return; }
    if (strcmp(f[0], PORT) != 0) { return; }
    if (gNExpected >= MAX_EXPECTED) { addError("too many rows (raise MAX_EXPECTED)", file, number); return; }
    char *end1 = NULL;
    char *end2 = NULL;
    long cases = strtol(f[4], &end1, 10);
    long skipped = strtol(f[5], &end2, 10);
    if (*end1 != '\0' || *end2 != '\0') { addError("counts are not integers", file, number); return; }
    gExpected[gNExpected].runner = f[1];
    gExpected[gNExpected].source = f[2];
    gExpected[gNExpected].file = f[3];
    gExpected[gNExpected].cases = (int)cases;
    gExpected[gNExpected].skipped = (int)skipped;
    gNExpected += 1;
}

static const char *const kSources[] = {"dectest", "fptest", "intel", "cairo"};

static void load(void) {
    if (gLoaded) { return; }
    gLoaded = true;
    eachLine(readAll("files.index", false), "files.index", onFile, NULL);
    int s = 0;
    while (s < 4) {
        char name[64];
        snprintf(name, sizeof name, "%s.map", kSources[s]);
        eachLine(readAll(name, false), kSources[s], onMap, kSources[s]);
        snprintf(name, sizeof name, "%s.skip", kSources[s]);
        eachLine(readAll(name, true), kSources[s], onSkip, kSources[s]);
        s += 1;
    }
    eachLine(readAll("runner.exclude", false), "runner.exclude", onRunnerExclude, NULL);
    eachLine(readAll("expected.tsv", false), "expected.tsv", onExpected, NULL);
    if (gNExpected == 0) { addError("no rows for port " PORT, "expected.tsv", 0); }
}

// --- accessors ---------------------------------------------------------------

const char *rshared_runner(void) {
#ifdef ROSETTA_PUBLIC_API
    return "wrapper";
#else
    return "core";
#endif
}

int rshared_errorCount(void) {
    load();
    return gNErrors;
}

const char *rshared_error(int i) {
    load();
    return (i >= 0 && i < gNErrors) ? gErrors[i] : NULL;
}

int rshared_fileCount(const char *source) {
    load();
    int n = 0;
    int i = 0;
    while (i < gNFiles) {
        if (strcmp(gFileSource[i], source) == 0) { n += 1; }
        i += 1;
    }
    return n;
}

const char *rshared_file(const char *source, int k) {
    load();
    int i = 0;
    while (i < gNFiles) {
        if (strcmp(gFileSource[i], source) == 0) {
            if (k == 0) { return gFileName[i]; }
            k -= 1;
        }
        i += 1;
    }
    return NULL;
}

static const MapEntry *findMap(const char *source, const char *kind, const char *token) {
    load();
    int i = 0;
    while (i < gNMap) {
        const MapEntry *e = &gMap[i];
        if (strcmp(e->source, source) == 0 && strcmp(e->kind, kind) == 0 && strcmp(e->token, token) == 0) {
            return e;
        }
        i += 1;
    }
    return NULL;
}

const char *rshared_scope(const char *source, const char *rule) {
    const MapEntry *e = findMap(source, "scope", rule);
    return (e == NULL) ? NULL : e->value;
}

int rshared_includeOp(const char *source, const char *token) {
    const MapEntry *e = findMap(source, "include", token);
    return (e == NULL) ? -1 : e->op;
}

bool rshared_isExcluded(const char *source, const char *token) {
    return findMap(source, "exclude", token) != NULL;
}

int rshared_includeCount(const char *source) {
    load();
    int n = 0;
    int i = 0;
    while (i < gNMap) {
        if (strcmp(gMap[i].source, source) == 0 && strcmp(gMap[i].kind, "include") == 0) { n += 1; }
        i += 1;
    }
    return n;
}

int rshared_includeValue(const char *source, int i) {
    load();
    int n = 0;
    int k = 0;
    while (k < gNMap) {
        if (strcmp(gMap[k].source, source) == 0 && strcmp(gMap[k].kind, "include") == 0) {
            if (n == i) { return gMap[k].op; }
            n += 1;
        }
        k += 1;
    }
    return -1;
}

bool rshared_runnerExcludes(const char *runner, const char *source, const char *token) {
    load();
    int i = 0;
    while (i < gNExcl) {
        const RunnerExcl *e = &gExcl[i];
        if (strcmp(e->port, PORT) == 0 && strcmp(e->source, source) == 0 && strcmp(e->token, token) == 0
            && (e->runner[0] == '\0' || strcmp(e->runner, runner) == 0)) {
            return true;
        }
        i += 1;
    }
    return false;
}

static const char *sourceName(Source s) {
    switch (s) {
    case SRC_FPTEST: return "fptest";
    case SRC_INTEL: return "intel";
    case SRC_DECTEST: return "dectest";
    case SRC_NATIVE: return "native";
    case SRC_CAIRO: return "cairo";
    }
    return "?";
}

// True iff op is one of the comma-separated names in list.
static bool inCommaList(const char *list, const char *op) {
    size_t n = strlen(op);
    const char *p = list;
    while (*p != '\0') {
        const char *comma = strchr(p, ',');
        size_t len = (comma == NULL) ? strlen(p) : (size_t)(comma - p);
        if (len == n && strncmp(p, op, n) == 0) { return true; }
        if (comma == NULL) { break; }
        p = comma + 1;
    }
    return false;
}

const char *rshared_skipTag(const RosettaCase *tc) {
    if (tc->source == SRC_NATIVE) { return NULL; }
    load();
    const char *source = sourceName(tc->source);
    char trimmed[RC_TEXT];
    rt_trim(tc->text, trimmed, sizeof trimmed);
    if (gNAttr > 0) {
        RtTokens tokens;
        rt_splitWhitespace(trimmed, &tokens);
        int i = 0;
        while (i < gNAttr) {
            const SkipEntry *a = &gAttr[i];
            if (strcmp(a->source, source) == 0 && tokens.n > 0 && inCommaList(a->text, tokens.tok[0])
                && rt_indexOf(&tokens, a->attr) >= 0) {
                return a->tag;
            }
            i += 1;
        }
    }
    int i = 0;
    while (i < gNSkip) {
        if (strcmp(gSkip[i].text, trimmed) == 0 && strcmp(gSkip[i].source, source) == 0) { return gSkip[i].tag; }
        i += 1;
    }
    return NULL;
}

bool rshared_expected(const char *runner, const char *source, const char *file, int *cases, int *skipped) {
    load();
    int i = 0;
    while (i < gNExpected) {
        const ExpectedRow *r = &gExpected[i];
        if (strcmp(r->runner, runner) == 0 && strcmp(r->source, source) == 0 && strcmp(r->file, file) == 0) {
            *cases = r->cases;
            *skipped = r->skipped;
            return true;
        }
        i += 1;
    }
    return false;
}

int rshared_expectedFileCount(const char *runner, const char *source) {
    load();
    int n = 0;
    int i = 0;
    while (i < gNExpected) {
        if (strcmp(gExpected[i].runner, runner) == 0 && strcmp(gExpected[i].source, source) == 0) { n += 1; }
        i += 1;
    }
    return n;
}

const char *rshared_expectedFile(const char *runner, const char *source, int k) {
    load();
    int i = 0;
    while (i < gNExpected) {
        if (strcmp(gExpected[i].runner, runner) == 0 && strcmp(gExpected[i].source, source) == 0) {
            if (k == 0) { return gExpected[i].file; }
            k -= 1;
        }
        i += 1;
    }
    return NULL;
}
