// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef ROSETTA_DIALECT_H
#define ROSETTA_DIALECT_H
#include "RosettaCase.h"
#include "decimal.h"

// Decode an operand. decTest's text is rounded, and raises flags, as the case's mode says.
D128 rd_decodeOperand(const char *s, Source source, Context *ctx);
// Decode an expected result.
D128 rd_decodeExpectedDec(const char *s, Source source);
#endif
