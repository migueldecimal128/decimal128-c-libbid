// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128PARSE_H
#define DECIMAL128C_CORE_D128PARSE_H

#include <stdbool.h>

#include "Context.h"
#include "D128.h"

// Parse a decimal128 (and the exact 48-digit D48, d48_parse) from text. Accepts an
// optional sign, a coefficient with an optional '.', an optional 'E'/'e' exponent, '_'
// digit separators, Inf / Infinity, and NaN / qNaN / sNaN with an optional decimal
// payload (words case-insensitive). `d128_parse_ctxnull` is the general body: on
// syntactic failure it returns NULL and signals invalidOperation on a non-NULL context.
// `d128_parseOrNaN` is best effort: a quiet NaN on failure, never NULL.
//
// Holder structs replace multiple return values: each packet fully describes its
// layer's output, so callers never carry loose locals alongside the status.
//
// In C: the input is an ASCII NUL-terminated string, and Swift's `D128?` return becomes
// a bool result with an out-parameter: true with *out set on success, false on
// syntactic failure.

// Parse a `D128`, observing parse flags on `ctx` when non-nil. `ctx == nil`
// means a quiet parse. Returns `false (no result)` on syntactic failure.
bool d128_parse_ctxnull(const char *s, Context *ctxnull, D128 *out);

// Parse a `D128` using the default decimal128 context (tiesToEven, no flag
// sink). Returns `false (no result)` on syntactic failure.
bool d128_parse(const char *s, D128 *out);

// Parse a `D128`, observing flags raised during parsing on `ctx`.
bool d128_parse_ctx(const char *s, Context *ctx, D128 *out);

// Parse, or return a quiet NaN on failure ("best effort", never `nil`).
D128 d128_parseOrNaN(const char *s);

#endif
