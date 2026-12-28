// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Where libbid's answer may differ from decTest's or Cairo's, the exact answer it gives.
#ifndef ROSETTA_LIBBID_RULES_H
#define ROSETTA_LIBBID_RULES_H
#include "RosettaCase.h"
#include "decimal.h"

typedef enum { RULE_NONE, RULE_NAN_CHOICE, RULE_NAN_FMA_INVALID, RULE_NAN_MINMAX, RULE_EQUAL_MINMAX, RULE_COUNT } Rule;
extern const char *const rule_name[RULE_COUNT];

// The rule that decides this operation, with its result, and whether it raises invalid.
// v holds the operands that libbid was given.
Rule rule_for(int op, const D128 v[3], D128 *result, bool *invalid);
#endif
