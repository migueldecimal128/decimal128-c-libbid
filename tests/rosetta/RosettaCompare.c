// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaCompare.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "decimal.h"
#include "RosettaCanonicalOp.h"
#include "RosettaRender.h"    // rr_roundFromName
#include "RosettaText.h"      // rt_removingChar

// dectest ops exercised through the legacy *Quiet* runner check value only,
// never flags. Rosetta matches that for these ops from dectest (the same op
// from Intel IS flag-checked -- the leniency is the dectest quiet path's).
static bool dectestValueOnly(int op) {
    switch (op) {
    case OP_d128_abs:
    case OP_d128_copy:
    case OP_d128_negate:
    case OP_d128_copySign:
    case OP_d128_logB:
    case OP_d128_nextUp:
    case OP_d128_nextDown:
    case OP_d128_stripTrailingZeros:
    case OP_d128_sameQuantum:
    case OP_d128_scaleB:
    case OP_d128_compareTotal:
    case OP_d128_compareTotalMag:
    case OP_d128_apply_ctx:
        return true;
    default:
        return false;
    }
}

// By-kind value comparison with the Intel invalid-sentinel allowance: an
// Int-returning op that signals invalid returns a sentinel, and Intel uses
// Int32.min where this library returns Int64.min -- accept either when invalid.
static bool valueMatches(const ResultValue *observed, const ResultValue *expected, bool invalid) {
    if (invalid && observed->kind == RV_INT && expected->kind == RV_INT) {
        // On an invalid convert-to-integer the returned value is an
        // implementation-defined sentinel: signed ops use Int32.min (Intel) or
        // Int64.min (this library); unsigned toUInt64 uses 0 (this library) or
        // 2^63 = Int64.min bit-pattern (Intel). Accept any of those pairings.
        int64_t i32min = (int64_t)INT32_MIN;
        int64_t i64min = INT64_MIN;
        bool oSent = observed->i == i32min || observed->i == i64min || observed->i == 0;
        bool eSent = expected->i == i32min || expected->i == i64min || expected->i == 0;
        if (oSent && eSent) { return true; }
    }
    return rv_equalsByKind(observed, expected);
}

static Verdict plain(const RosettaCase *tc, const ResultValue *observed,
                     const ResultValue *expected, const char *observedFlags) {
    bool invalid = strchr(observedFlags, 'i') != NULL;
    bool valueOK = valueMatches(observed, expected, invalid);
    bool checkFlags = !(tc->source == SRC_DECTEST && dectestValueOnly(tc->canonicalOp));
    bool flagsOK = !checkFlags || strcmp(observedFlags, tc->expectedFlags) == 0;

    Verdict v;
    if (valueOK && flagsOK) {
        v.pass = true;
        v.detail[0] = '\0';
        return v;
    }
    v.pass = false;
    char ob[64], ex[64];
    rv_describe(observed, ob, sizeof ob);
    rv_describe(expected, ex, sizeof ex);
    snprintf(v.detail, sizeof v.detail,
             "value obs: %s exp: %s ok=%d\n  flags obs: '%s' exp: '%s' ok=%d checked=%d",
             ob, ex, valueOK, observedFlags, tc->expectedFlags, flagsOK, checkFlags);
    return v;
}

// MARK: - fptest path (§8 trap-unwrap + u-strip + `#`-result)

// The d128 trap-handler wrapping bias (3*Emax/2). A trap-enabled fptest
// overflow/underflow vector carries the 1985 trap-handler's *wrapped* result;
// scaling the expected by +/-bias recovers our default (non-trapping) value.
#define TRAP_WRAP_BIAS 9216

// The scaleB exponent delta to un-wrap a trap-enabled vector, or false if it is
// not one. Mirrors RosettaCompare.trapWrapDelta.
static bool trapWrapDelta(const RosettaCase *tc, D128 observed, Context *ctx, int *delta) {
    const char *traps = tc->traps; // "" when absent -> neither branch fires
    if (strchr(traps, 'o') != NULL && strchr(tc->expectedFlags, 'o') != NULL
        && flags_isSet(ctx->flags, EXC754_OVERFLOW)) {
        *delta = TRAP_WRAP_BIAS;
        return true;
    }
    if (strchr(traps, 'u') != NULL && strchr(tc->expectedFlags, 'u') != NULL
        && d128_isFinite(observed) && !d128_isNormal(observed)) {
        *delta = -TRAP_WRAP_BIAS;
        return true;
    }
    return false;
}

static Verdict fptest(const RosettaCase *tc, const ResultValue *observed,
                      const ResultValue *expected, const char *observedFlags, Context *ctx) {
    Verdict v;
    if (observed->kind != RV_DEC || expected->kind != RV_DEC) {
        v.pass = false;
        snprintf(v.detail, sizeof v.detail, "fptest non-dec result");
        return v;
    }
    D128 obs = observed->dec;
    D128 exp = expected->dec;

    // Value. A "#" result means "any" -> no value assertion (flags still
    // checked). Otherwise bit-compare; on mismatch, try the trap-unwrap.
    if (strcmp(tc->resultStr, "#") != 0 && !d128_bitwiseEQ(obs, exp)) {
        int delta;
        if (trapWrapDelta(tc, obs, ctx, &delta)) {
            // Re-apply the test's rounding range-clamp via scaleB on a throwaway
            // context, then bit-compare; the trapped flags follow 1985
            // conventions, so the flag check is deliberately skipped.
            Flags throwaway = flags_make();
            Context sctx = context_make(rr_roundFromName(tc->rounding), &throwaway);
            D128 unwrapped = dec_scale(exp, delta, &sctx);
            if (d128_bitwiseEQ(unwrapped, obs)) {
                v.pass = true;
                v.detail[0] = '\0';
                return v;
            }
            v.pass = false;
            char ub[64], ob[64];
            ResultValue uw = rv_dec(unwrapped);
            rv_describe(&uw, ub, sizeof ub);
            rv_describe(observed, ob, sizeof ob);
            snprintf(v.detail, sizeof v.detail, "trap-unwrap mismatch: unwrapped %s vs obs %s", ub, ob);
            return v;
        }
        v.pass = false;
        char ob[64], ex[64];
        rv_describe(observed, ob, sizeof ob);
        rv_describe(expected, ex, sizeof ex);
        snprintf(v.detail, sizeof v.detail, "value obs: %s exp: %s", ob, ex);
        return v;
    }

    // Flags, with the tininess `u` divergence stripped from both sides (fptest
    // and this library disagree on tininess detection). But a reported underflow
    // the corpus did not predict is still a failure.
    char expSinU[RC_FLAGS], obsSinU[RC_FLAGS];
    rt_removingChar(tc->expectedFlags, 'u', expSinU, sizeof expSinU);
    rt_removingChar(observedFlags, 'u', obsSinU, sizeof obsSinU);
    if (strchr(observedFlags, 'u') != NULL && strchr(tc->expectedFlags, 'u') == NULL) {
        v.pass = false;
        snprintf(v.detail, sizeof v.detail, "reported underflow but fptest did not: obs '%s'", observedFlags);
        return v;
    }
    if (strcmp(expSinU, obsSinU) != 0) {
        v.pass = false;
        snprintf(v.detail, sizeof v.detail,
                 "flags obs: '%s' exp: '%s' (u-stripped)", observedFlags, tc->expectedFlags);
        return v;
    }
    v.pass = true;
    v.detail[0] = '\0';
    return v;
}

// MARK: - cairo path (CairoVectorsWorkOrder.md C-3, C-6, D-2)

// Cairo is cohort-exact: bitwise value, flags exact including `u`. It has no
// trap column and no `#` result; a case showing either is a failure, never an
// fptest-style un-wrap or any-value pass.
static Verdict cairo(const RosettaCase *tc, const ResultValue *observed,
                     const ResultValue *expected, const char *observedFlags) {
    Verdict v;
    if (tc->hasTraps || strcmp(tc->resultStr, "#") == 0) {
        v.pass = false;
        snprintf(v.detail, sizeof v.detail, "cairo: unexpected trap column '%s' or '#' result", tc->traps);
        return v;
    }
    bool valueOK = observed->kind == RV_DEC && expected->kind == RV_DEC
                   && d128_bitwiseEQ(observed->dec, expected->dec);
    bool flagsOK = strcmp(observedFlags, tc->expectedFlags) == 0;
    if (valueOK && flagsOK) { v.pass = true; v.detail[0] = '\0'; return v; }
    v.pass = false;
    char ob[64], ex[64];
    rv_describe(observed, ob, sizeof ob);
    rv_describe(expected, ex, sizeof ex);
    snprintf(v.detail, sizeof v.detail, "value obs: %s exp: %s ok=%d\n  flags obs: '%s' exp: '%s'",
             ob, ex, valueOK, observedFlags, tc->expectedFlags);
    return v;
}

Verdict rcmp_reconcile(const RosettaCase *tc, const ResultValue *observed,
                       const ResultValue *expected, Context *ctx) {
    char observedFlags[8];
    flags_exceptionLetters(ctx->flags, observedFlags);
    switch (tc->source) {
    case SRC_DECTEST:
    case SRC_INTEL:
    case SRC_NATIVE:
        return plain(tc, observed, expected, observedFlags);
    case SRC_FPTEST:
        return fptest(tc, observed, expected, observedFlags, ctx);
    case SRC_CAIRO:
        return cairo(tc, observed, expected, observedFlags);
    }
    impossible("compare: unknown source");
}
