// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Runs decTest, fptest or Cairo vectors on the linked libbid.
//   rosetta <dectest|fptest|cairo> [<failures file>]
// Prints the counts for each operation. "Differs" means that libbid_rules.h gives libbid's
// answer, that it is not the test's, and that the library gave exactly it. Where a rule
// applies, any other answer fails. Returns 1 if a case failed or the number of cases is wrong,
// 2 if the shared data has a load error, the source has no files, or a file cannot be opened.
// It also prints the ROSETTA lines of RosettaHarnessAlignmentWorkOrder.md R-4 for port c-libbid,
// with "differs=" after failed= (counted apart from passed) and the absent cases among the
// skipped; with ROSETTA_REPORT_DIR set they go to <dir>/c-libbid-<runner>-<source>.txt instead.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "RosettaCanonicalOp.h"
#include "RosettaCompare.h"
#include "RosettaDectest.h"
#include "RosettaDispatch.h"
#include "RosettaFptest.h"
#include "RosettaRender.h"
#include "RosettaShared.h"
#include "libbid_rules.h"

enum { PASS, DIFFERS, FAIL, SKIP, ABSENT, OUTCOMES };
static long counts[OP_COUNT][OUTCOMES], rule_counts[RULE_COUNT];

// The port in the ROSETTA lines. Its counts are checked against expected.tsv's rows for c.
#define REPORT_PORT "c-libbid"

static const char *report_source = "";

// Print one report line, or with ROSETTA_REPORT_DIR set append it to
// <dir>/<port>-<runner>-<source>.txt: opened, written whole and closed (as decimal128-c).
static void emit(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    const char *dir = getenv("ROSETTA_REPORT_DIR");
    if (dir != NULL && dir[0] != '\0') {
        char path[1024];
        snprintf(path, sizeof path, "%s/%s-%s-%s.txt", dir, REPORT_PORT, rshared_runner(), report_source);
        FILE *f = fopen(path, "ab");
        if (f != NULL) {
            fputs(line, f);
            fclose(f);
            return;
        }
        fprintf(stderr, "rosetta: cannot append to %s\n", path);
    }
    fputs(line, stdout);
}

static void mismatch(const char *file, const char *what) {
    emit("ROSETTA-MISMATCH %s %s %s %s: %s\n", REPORT_PORT, rshared_runner(), report_source, file, what);
}

// Skip reasons over the source, as one-word tags.
enum { MAX_SKIP_TAGS = 64 };
static const char *skip_tags[MAX_SKIP_TAGS];
static long skip_counts[MAX_SKIP_TAGS];
static int num_skip_tags;

static void count_skip(const char *tag) {
    for (int i = 0; i < num_skip_tags; i++)
        if (strcmp(skip_tags[i], tag) == 0) { skip_counts[i]++; return; }
    if (num_skip_tags < MAX_SKIP_TAGS) {
        skip_tags[num_skip_tags] = tag;
        skip_counts[num_skip_tags++] = 1;
    }
}

static const char *absent_tag(const char *why) {
    return strcmp(why, "operation not supported by this harness") == 0 ? "absent-operation" : "absent-rounding-direction";
}

int main(int argc, char **argv) {
    const char *source = argc > 1 ? argv[1] : "";
    FILE *out = argc > 2 ? fopen(argv[2], "w") : stdout;
    int files = rshared_fileCount(source), bad = 0;
    if (rshared_errorCount() > 0) {
        for (int i = 0; i < rshared_errorCount(); i++) fprintf(stderr, "shared data: %s\n", rshared_error(i));
        return 2;
    }
    if (!out) { perror(argv[2]); return 2; }
    if (!*source) { fprintf(stderr, "usage: rosetta <dectest|fptest|cairo> [<failures file>]\n"); return 2; }
    if (files == 0) { fprintf(stderr, "%s: no files in files.index\n", source); return 2; }
    report_source = source;
    long total[OUTCOMES] = {0};
    static RosettaCase tc;
    for (int i = 0; i < files; i++) {
        const char *file = rshared_file(source, i);
        char path[1024], line[2048];
        snprintf(path, sizeof path, "%s/%s/%s", ROSETTA_DATA_DIR, source, file);
        FILE *in = fopen(path, "r");
        if (!in) { perror(path); return 2; }
        DectestEnv env;
        dt_resetEnv(&env);
        int cases = 0;
        long file_counts[OUTCOMES] = {0};
        while (fgets(line, sizeof line, in)) {
            line[strcspn(line, "\r\n")] = 0;
            int got = strcmp(source, "dectest") == 0 ? dt_parseLine(&env, line, &tc)
                    : strcmp(source, "fptest") == 0 ? fp_parseLine(line, &tc) : cairo_parseLine(line, &tc);
            if (!got) continue;
            cases++;
            long *count = counts[tc.canonicalOp];
            const char *why = rshared_skipTag(&tc);
            if (why || (why = rdisp_absent(&tc))) {
                const char *absent = rdisp_absent(&tc);
                int outcome = absent ? ABSENT : SKIP;
                count[outcome]++;
                file_counts[outcome]++;
                count_skip(absent ? absent_tag(absent) : why);
                continue;
            }
            Flags flags = flags_make();
            Context ctx = context_make(rr_roundFromName(tc.rounding), &flags);
            Verdict v;
            bool differs = false;
            if (tc.numOperands != op_arity(tc.canonicalOp)) {
                v.pass = false;
                strcpy(v.detail, "operand count");
            } else {
                DispatchResult r = rdisp_run(&tc, &ctx);
                v = rcmp_reconcile(&tc, &r.observed, &r.expected, &ctx);
                if (r.rule != RULE_NONE) {
                    char letters[RC_FLAGS];
                    flags_exceptionLetters(letters, &flags);
                    bool ok = d128_bitwiseEQ(r.observed.dec, r.ruleResult) && strcmp(letters, r.ruleFlags) == 0;
                    differs = ok && !v.pass;
                    rule_counts[r.rule] += differs;
                    if (v.pass && !ok) snprintf(v.detail, sizeof v.detail, "not libbid's answer: %s", rule_name[r.rule]);
                    v.pass = ok;
                }
            }
            bad |= !v.pass;
            int outcome = !v.pass ? FAIL : differs ? DIFFERS : PASS;
            count[outcome]++;
            file_counts[outcome]++;
            if (!v.pass) {
                for (char *p = v.detail; *p; p++) if (*p == '\n' || *p == '\t') *p = ' ';
                fprintf(out, "%s\t%s\t%s\t%s\t%s\n", file, op_name(tc.canonicalOp), tc.rounding, tc.text, v.detail);
            }
        }
        fclose(in);
        emit("ROSETTA %s %s %s %s cases=%d passed=%ld skipped=%ld failed=%ld differs=%ld\n", REPORT_PORT,
             rshared_runner(), source, file, cases, file_counts[PASS], file_counts[SKIP] + file_counts[ABSENT],
             file_counts[FAIL], file_counts[DIFFERS]);
        for (int k = 0; k < OUTCOMES; k++) total[k] += file_counts[k];
        // Only the number of cases is checked: expected.tsv's skipped counts are c's, and libbid lacks
        // some of the operations and rounding directions that c has.
        int want, skips;
        if (!rshared_expected(rshared_runner(), source, file, &want, &skips)) {
            fprintf(stderr, "%s: %d cases, not the number in expected.tsv\n", file, cases);
            mismatch(file, "ran, but expected.tsv has no row");
            bad = 1;
        } else if (want != cases) {
            fprintf(stderr, "%s: %d cases, not the number in expected.tsv\n", file, cases);
            char msg[96];
            snprintf(msg, sizeof msg, "cases=%d, expected cases=%d", cases, want);
            mismatch(file, msg);
            bad = 1;
        }
    }
    long cases = total[PASS] + total[DIFFERS] + total[FAIL] + total[SKIP] + total[ABSENT];
    emit("ROSETTA %s %s %s TOTAL cases=%ld passed=%ld skipped=%ld failed=%ld differs=%ld\n", REPORT_PORT,
         rshared_runner(), source, cases, total[PASS], total[SKIP] + total[ABSENT], total[FAIL], total[DIFFERS]);
    for (int k = 0; k < num_skip_tags; k++) {   // sorted by tag, as decimal128-c
        int best = -1;
        for (int i = 0; i < num_skip_tags; i++)
            if (skip_counts[i] >= 0 && (best < 0 || strcmp(skip_tags[i], skip_tags[best]) < 0)) best = i;
        emit("ROSETTA-SKIP %s %s %s %ld %s\n", REPORT_PORT, rshared_runner(), source, skip_counts[best], skip_tags[best]);
        skip_counts[best] = -1;
    }
    for (int i = 0; i < rshared_expectedFileCount(rshared_runner(), source); i++) {
        const char *want = rshared_expectedFile(rshared_runner(), source, i);
        bool ran = false;
        for (int j = 0; j < files && !ran; j++) ran = strcmp(rshared_file(source, j), want) == 0;
        if (!ran) { mismatch(want, "expected.tsv row never run"); bad = 1; }
    }
    printf("%-10s %-36s %9s %7s %7s %7s %7s\n", source, "", "passed", "differs", "failed", "skipped", "absent");
    for (int op = 0; op < OP_COUNT; op++) {
        long *c = counts[op];
        if (c[PASS] + c[DIFFERS] + c[FAIL] + c[SKIP] + c[ABSENT])
            printf("%-10s %-36s %9ld %7ld %7ld %7ld %7ld\n", source, op_name(op), c[PASS], c[DIFFERS], c[FAIL], c[SKIP], c[ABSENT]);
    }
    for (int i = 1; i < RULE_COUNT; i++)
        if (rule_counts[i]) printf("differs, as libbid does: %ld, %s\n", rule_counts[i], rule_name[i]);
    return bad;
}
