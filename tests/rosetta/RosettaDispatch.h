// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef ROSETTA_DISPATCH_H
#define ROSETTA_DISPATCH_H
#include "RosettaCase.h"
#include "decimal.h"

// Why this harness cannot run the case on libbid, or NULL if it can.
const char *rdisp_absent(const RosettaCase *tc);
DispatchResult rdisp_run(const RosettaCase *tc, Context *ctx);
#endif
