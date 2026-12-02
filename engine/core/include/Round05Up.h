// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_ROUND05UP_H
#define DECIMAL128C_CORE_ROUND05UP_H

// The cold route for GDAS round-05up. The rounding engine (Round.h, Finalize.h)
// never sees ROUND_05_UP. Instead, each operation's rounding entry recognizes it and
// re-enters itself with ROUND_TOWARD_ZERO and a local flag sink, then finishes
// here: when the truncated result is inexact and its last digit is 0 or 5, add one
// unit in the last place.
//
// That gives the round-05up result because the two directions agree on everything
// but that one digit:
// - Round-05up truncates, then moves away from zero only when the discarded digits
//   are nonzero and the kept last digit is 0 or 5.
// - Adding one to a last digit of 0 or 5 never carries, so the exponent and the
//   digit count are those of the truncated result.
// - On overflow, toward-zero gives the largest finite value, whose last digit is 9,
//   so it is unchanged; round-05up also gives the largest finite value.
// - A result that toward-zero collapses to zero is inexact with last digit 0, so it
//   becomes one unit at the result's exponent (for underflow, the smallest
//   subnormal), the round-05up result.
// - The flags are the same: the increment never crosses into or out of the
//   subnormal range, and never reaches the overflow threshold.
//
// In C: no closures (CrossPlatformArchitecture.md Section 4), so each entry spells
// the re-entry itself:
//
//     if (rounding == ROUND_05_UP) {
//         Flags local = flags_make();
//         Context tz = context_make(ROUND_TOWARD_ZERO, &local);
//         return round05Up_finish_ctxnull(op_rnd_ctxnull(..., ROUND_TOWARD_ZERO, &tz),
//                                         &local, ctxnull);
//     }

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "Flags.h"

// Round-05up from the toward-zero result: adds one unit in the last place when
// inexact is set and the finite result's last digit is 0 or 5; otherwise returns
// truncated unchanged.
D128 round05Up_fromTowardZero(D128 truncated, bool inexact);

// Adds every flag in local to ctxnull's sink (no-op for a NULL context).
void round05Up_mergeFlags_ctxnull(const Flags *local, Context *ctxnull);

// Finishes the route: merges the local flags into ctxnull and applies
// round05Up_fromTowardZero with the local inexact flag.
D128 round05Up_finish_ctxnull(D128 truncated, const Flags *local, Context *ctxnull);

#endif
