// SPDX-License-Identifier: MIT
// Runs decTest, fptest or Cairo vectors on the linked libbid.
//   rosetta <dectest|fptest|cairo> [<failures file>]
// Prints the counts for each operation. "Differs" means that libbid_rules.h gives libbid's
// answer, that it is not the test's, and that the library gave exactly it. Where a rule
// applies, any other answer fails. Returns 1 if a case failed or the number of cases is wrong,
// 2 if the shared data has a load error, the source has no files, or a file cannot be opened.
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
        while (fgets(line, sizeof line, in)) {
            line[strcspn(line, "\r\n")] = 0;
            int got = strcmp(source, "dectest") == 0 ? dt_parseLine(&env, line, &tc)
                    : strcmp(source, "fptest") == 0 ? fp_parseLine(line, &tc) : cairo_parseLine(line, &tc);
            if (!got) continue;
            cases++;
            long *count = counts[tc.canonicalOp];
            const char *why = rshared_skipTag(&tc);
            if (why || (why = rdisp_absent(&tc))) {
                count[rdisp_absent(&tc) ? ABSENT : SKIP]++;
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
                    flags_exceptionLetters(&flags, letters);
                    bool ok = d128_bitwiseEQ(r.observed.dec, r.ruleResult) && strcmp(letters, r.ruleFlags) == 0;
                    differs = ok && !v.pass;
                    rule_counts[r.rule] += differs;
                    if (v.pass && !ok) snprintf(v.detail, sizeof v.detail, "not libbid's answer: %s", rule_name[r.rule]);
                    v.pass = ok;
                }
            }
            bad |= !v.pass;
            count[!v.pass ? FAIL : differs ? DIFFERS : PASS]++;
            if (!v.pass) {
                for (char *p = v.detail; *p; p++) if (*p == '\n' || *p == '\t') *p = ' ';
                fprintf(out, "%s\t%s\t%s\t%s\t%s\n", file, op_name(tc.canonicalOp), tc.rounding, tc.text, v.detail);
            }
        }
        fclose(in);
        int want, skips;
        if (!rshared_expected(rshared_runner(), source, file, &want, &skips) || want != cases) {
            fprintf(stderr, "%s: %d cases, not the number in expected.tsv\n", file, cases);
            bad = 1;
        }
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
