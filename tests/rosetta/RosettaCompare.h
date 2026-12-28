// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_COMPARE_H
#define DECIMAL128C_ROSETTA_COMPARE_H

#include <stdbool.h>

#include "decimal.h"
#include "RosettaCase.h"

// Rosetta -- result + flag reconciliation (Rosetta.md §8). The uniform default
// (dectest/intel/native) is: value by kind, flags by exact canonical string.
// The fptest trap-unwrap / u-strip path is deferred until the fptest parser
// lands.

typedef struct {
    bool pass;
    char detail[256]; // human-readable reason on failure ("" on pass)
} Verdict;

Verdict rcmp_reconcile(const RosettaCase *tc, const ResultValue *observed,
                       const ResultValue *expected, Context *ctx);

#endif
