// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_RENDER_H
#define DECIMAL128C_ROSETTA_RENDER_H

#include <stddef.h>

#include "decimal.h"

// Rosetta -- shared rendering helpers (Rosetta.md §4/§5). The canonical
// vocabulary (rounding names, flag letters) lives here so it is identical
// across sources.

// Round -> its canonical SCREAMING_SNAKE name (stored in RosettaCase.rounding).
const char *rr_roundName(Round r);

// The inverse: a SCREAMING_SNAKE rounding name -> Round (aborts if unknown).
Round rr_roundFromName(const char *name);

// Render a set of exception letters (any order) to the canonical xuozi string,
// by setting bits on a Flags and rendering through the one function (§4) -- so
// "ox" can never miscompare against "xo". Unknown letters abort (parser drift).
// Writes into out (NUL-terminated, <= outSize).
void rr_flagLetters(const char *letters, char *out, size_t outSize);

#endif
