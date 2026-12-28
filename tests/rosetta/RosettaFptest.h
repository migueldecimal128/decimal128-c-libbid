// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_FPTEST_H
#define DECIMAL128C_ROSETTA_FPTEST_H

#include <stdbool.h>

#include "RosettaCase.h"

// Rosetta -- the fptest parser (Rosetta.md §5). One fptest line:
//
//   <format><op> <round> [<traps>] <op1> [<op2>] -> <result> [<exceptions>]
//
// e.g.  d128+ =0 +1e6111 +1e6111 -> +inf xo
//       d128+ =0 xo +9...e6111 +2...e6111 -> +1...e-3104 xo   (trap-enabled)
//
// The leading token combines format ("d128"/"d64") and operator ("+","-","*",
// "/"). The coarse width pre-filter keeps only d128; the operator half maps via
// the stage-1 include map (all four arithmetic ops are in scope -> exclude is
// empty). The optional trap column (xuozi letters between rounding and operands)
// is carried for the runner's trap-unwrap step (Rosetta.md §8), distinct from
// the signaled-exceptions column.
//
// "is this line a case?" optional return -> bool + out-param: false for a
// comment/blank/non-d128 line; true with *out filled otherwise.
bool fp_parseLine(const char *line, RosettaCase *out);

// The Cairo vectors (CairoVectorsWorkOrder.md C-3): fptest syntax, cairo.map,
// `h>` = ties-to-away. A trap column, if one ever appeared, is carried so the
// compare can fail it.
bool cairo_parseLine(const char *line, RosettaCase *out);


#endif
