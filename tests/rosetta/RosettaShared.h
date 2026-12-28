// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_ROSETTA_SHARED_H
#define DECIMAL128C_ROSETTA_SHARED_H

#include <stdbool.h>

#include "RosettaCase.h"

// Rosetta -- the shared run set (RosettaHarnessAlignmentWorkOrder.md R-1..R-3).
//
// What this harness runs from the dectest, fptest and Intel corpora is data in
// the resources submodule (ROSETTA_DATA_DIR = resources/rosetta), read here, not
// tables in this port:
//
//   files.index      the corpus files
//   <source>.map     scope filters + operator include (-> CanonicalOp) / exclude
//   <source>.skip    per-line skips, each with a reason tag
//   runner.exclude   operators one port's runner does not run
//   expected.tsv     exact cases / skipped per port x runner x source x file
//
// The only local table is the CanonicalOp enum (the dispatch arms). Sources are
// named "dectest", "fptest", "intel", "native". The data loads on first use; a
// load error never aborts: the data is then empty, every count check fails, and
// rshared_errors() names the problem.

// This library's runner: "core", or "wrapper" for the public-API build
// (ROSETTA_PUBLIC_API).
const char *rshared_runner(void);

// Load errors: their count, and the i-th message.
int rshared_errorCount(void);
const char *rshared_error(int i);

// files.index: the files of `source`, in index order.
int rshared_fileCount(const char *source);
const char *rshared_file(const char *source, int i);

// <source>.map: a scope rule's value (NULL if absent); an included token's
// CanonicalOp (-1 if not included); whether a token is excluded; the number of
// include entries.
const char *rshared_scope(const char *source, const char *rule);
int rshared_includeOp(const char *source, const char *token);
bool rshared_isExcluded(const char *source, const char *token);
int rshared_includeCount(const char *source);
// The CanonicalOp of the i-th include entry of source (0 <= i < includeCount).
int rshared_includeValue(const char *source, int i);

// runner.exclude: true iff this port's `runner` does not run `token` of `source`.
bool rshared_runnerExcludes(const char *runner, const char *source, const char *token);

// <source>.skip: the reason tag of the per-line skip that drops tc, or NULL.
const char *rshared_skipTag(const RosettaCase *tc);

// expected.tsv, this port's rows: the counts for one file (false if no row),
// and the files that have a row for runner/source, in row order.
bool rshared_expected(const char *runner, const char *source, const char *file, int *cases, int *skipped);
int rshared_expectedFileCount(const char *runner, const char *source);
const char *rshared_expectedFile(const char *runner, const char *source, int i);

#endif
