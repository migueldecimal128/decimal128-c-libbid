// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_DECTEST_H
#define DECIMAL128C_ROSETTA_DECTEST_H

#include <stdbool.h>

#include "RosettaCase.h"
#include "decimal.h"

// Rosetta -- the dectest parser (Rosetta.md §5). Unlike the other sources, the
// dectest format is STATEFUL: directive lines (`key: value`) accumulate a
// running environment (precision, rounding) that governs the test lines that
// follow. A test line:
//
//   <id> <op> <operand1> [<operand2> [<operand3>]] -> <result> [conditions...]
//
//   dqadd001 add 1 1 -> 2
//   dqadd011 add '0.444...446' '0.555...555' -> '1.000...000' Inexact Rounded
//
// Operands/result may be single- or double-quoted (a doubled quote is a literal
// quote). Conditions are unquoted GDAS condition names; the five with an
// Exception754 counterpart render to the canonical flag string.
//
// Two parse-time vector filters drop a line before it becomes a case:
//   - precision != 34 (the multi-precision ln/exp/log10 blocks);
//   - an unsupported rounding directive (dectest up / 05up / half_down);
//   - a `#` "any encoding" operand placeholder.
// Plus the stage-1 operator partition (RosettaDectestMaps).

// The accumulated directive environment. The parser updates it as it walks a
// file's directive lines; reset it per file.
typedef struct {
    int precision;          // 34 for decimal128; other blocks are filtered
    Round rounding;         // valid only when roundingSupported
    bool roundingSupported; // false under dectest up / 05up / half_down
} DectestEnv;

// Initialise env to the decimal128 defaults (precision 34, ties-to-even).
void dt_resetEnv(DectestEnv *env);

// Process one line. A directive updates *env and returns false. A test line that
// survives the filters and maps to an included op fills *out and returns true;
// otherwise returns false (directive, comment/blank, filtered, or excluded op).
bool dt_parseLine(DectestEnv *env, const char *line, RosettaCase *out);

#endif
