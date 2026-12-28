// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_CASE_H
#define DECIMAL128C_ROSETTA_CASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "decimal.h"

// Rosetta -- the canonical test case and the portable tagged-union result
// (Rosetta.md §3/§7). Pure data: everything is a fixed char buffer or a small
// int (no heap -- test code, but bounded buffers keep it allocation-free). Each
// parser produces RosettaCases; the dialect decodes the verbatim operand/result
// strings at run time.

typedef enum {
    SRC_FPTEST,
    SRC_INTEL,
    SRC_DECTEST,
    SRC_NATIVE,
    SRC_CAIRO   // Cairo University vectors: fptest syntax, strict compare (CairoVectorsWorkOrder.md)
} Source;

#define RC_MAX_OPERANDS 3
#define RC_OPSTR 128  // longest corpus operand: a 122-char Intel from_string literal
#define RC_TEXT 320   // holds the longest corpus line verbatim (dectest hi-prec ~285)
#define RC_FLAGS 8
#define RC_ROUND 24
#define RC_TRAPS 16

typedef struct {
    Source source;
    char text[RC_TEXT];                       // original line, for diagnostics
    int canonicalOp;                          // CanonicalOp (stage-2 dispatch key)
    char operands[RC_MAX_OPERANDS][RC_OPSTR]; // 1..3, verbatim
    int numOperands;
    char resultStr[RC_OPSTR];                 // verbatim
    char expectedFlags[RC_FLAGS];             // canonical xuozi letters (§4)
    char rounding[RC_ROUND];                  // Round's SCREAMING_SNAKE name
    bool hasTraps;                            // fptest trap column present?
    char traps[RC_TRAPS];                     // fptest trap column; else ""
} RosettaCase;

// The portable tagged union (§7): every dispatch arm returns its observed and
// expected as a ResultValue of the same kind.
typedef enum {
    RV_DEC,
    RV_INT,
    RV_BOOL,
    RV_CMP,
    RV_STR
} ResultKind;

typedef struct {
    ResultKind kind;
    D128 dec;            // RV_DEC
    int64_t i;           // RV_INT
    bool b;              // RV_BOOL
    Comparison754 cmp;   // RV_CMP
    char str[RC_OPSTR];  // RV_STR (value copied in, no heap)
} ResultValue;

typedef struct {
    bool supported;      // false = no dispatch arm yet (co-evolution: §5)
    ResultValue observed;
    ResultValue expected;
    int rule;                  // libbid_rules.h: if not RULE_NONE, what libbid must give
    D128 ruleResult;
    char ruleFlags[RC_FLAGS];
} DispatchResult;

// ResultValue constructors.
ResultValue rv_dec(D128 d);
ResultValue rv_int(int64_t n);
ResultValue rv_bool(bool b);
ResultValue rv_cmp(Comparison754 c);
ResultValue rv_str(const char *s);

// By-kind equality (a named function, not an operator overload, so it ports):
// RV_DEC uses d128_bitwiseEQ (P3); other kinds use value equality; mismatched
// kinds are never equal.
bool rv_equalsByKind(const ResultValue *a, const ResultValue *b);

// Render a ResultValue to out for diagnostics (NUL-terminated, <= outSize).
void rv_describe(const ResultValue *v, char *out, size_t outSize);

#endif
