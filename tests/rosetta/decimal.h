// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The numbers of the Rosetta harness: BID bits, read and checked without calling libbid.
#ifndef ROSETTA_DECIMAL_H
#define ROSETTA_DECIMAL_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "bid_conf.h"
#include "bid_functions.h"

typedef BID_UINT128 D128;

typedef enum {
    ROUND_TIES_TO_EVEN, ROUND_TIES_TO_AWAY, ROUND_TOWARD_ZERO, ROUND_TOWARD_POSITIVE,
    ROUND_TOWARD_NEGATIVE, ROUND_AWAY_FROM_ZERO, ROUND_05_UP // the last two are not in libbid
} Round;

typedef enum {
    EXC754_INVALID_OPERATION, EXC754_DIVISION_BY_ZERO, EXC754_OVERFLOW, EXC754_UNDERFLOW, EXC754_INEXACT
} Exception754;

typedef enum { CMP754_LT, CMP754_EQ, CMP754_GT, CMP754_UNORDERED, CMP754_INCONSISTENT } Comparison754;

typedef struct { unsigned bits; } Flags;
typedef struct { Round round; Flags *flags; } Context;

static inline Flags flags_make(void) { return (Flags){0}; }
static inline void flags_set(Flags *f, Exception754 e) { f->bits |= 1u << e; }
static inline bool flags_isSet(const Flags *f, Exception754 e) { return (f->bits >> e) & 1; }
static inline Context context_make(Round r, Flags *f) { return (Context){r, f}; }
int flags_exceptionLetters(char *out, const Flags *f); // in the order x u o z i

#define impossible(msg) do { fprintf(stderr, "rosetta: %s\n", msg); abort(); } while (0)
#define demand(msg, cond) do { if (!(cond)) impossible(msg); } while (0)
#define verify demand

bool dec_parse(const char *s, Context *ctx, D128 *out); // false if not a number
D128 dec_nan(bool signaling);
bool dec_from_dpd_hex(const char *s, D128 *out);        // "#" and 32 hex digits
D128 dec_scale(D128 x, int n, Context *ctx);            // x * 10^n
bool d128_bitwiseEQ(D128 x, D128 y);
bool d128_isFinite(D128 x);
bool d128_isNormal(D128 x);
bool dec_is_nan(D128 x);
bool dec_is_snan(D128 x);
bool dec_is_inf(D128 x);
bool dec_is_zero(D128 x);
long dec_exponent(D128 x);
bool dec_same_magnitude(D128 x, D128 y); // neither is a NaN
bool dec_is_negative(D128 x);
#endif
