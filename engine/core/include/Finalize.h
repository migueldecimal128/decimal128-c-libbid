// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_FINALIZE_H
#define DECIMAL128C_CORE_FINALIZE_H

#include <stdbool.h>

#include "Context.h"
#include "D128.h"
#include "Residue.h"
#include "Round.h"
#include "U128.h"
#include "U256.h"

// The rounding/packing heart: take a sign, exponent, coefficient and a residue
// describing already-discarded digits, then round (per the rounding direction), handle
// the overflow / underflow / subnormal regions, signal the IEEE 754 flags on a
// (possibly NULL) context, and pack a canonical D128. finalize_128_ctxnull and
// finalize_256_ctxnull are the general entries; finalizeAddSubFnz_128_ctxnull and
// finalizeSwampedFnz_128_ctxnull are the FE fast-path entries with narrowed, provable
// contracts.
//
// In C: forward declarations for the mutually-recursive private finalizers.

D128 finalize_128_ctxnull(bool sign, int qExpIn, U128 coeffIn, Residue residueIn,
                      Round rounding, Context *ctxnull);

D128 finalize_128_quiet(bool sign, int qExpIn, U128 coeffIn, Residue residueIn);

// Specialized finalize entry point for the unaligned add/subtract paths.
//
// Contract (provable at the call sites, never fires the verifies):
//   qExp >= -6176  AND  coeff < 10^35.  coeff may be zero (subtract cancellation).
// In the unaligned helpers qAlign = mQ - shift with shift <= qDelta, so
// qAlign >= the smaller operand's exponent >= -6176; and the coefficient is a
// sum/difference of <=34-digit values plus at most one guard digit, so < 10^35
// (=> at most one divide-by-10 of precision trimming).
//
// Because the contract is narrowed and provable, this skips the general
// finalizer's underflow/subnormal diversion and full digit-length scan.
D128 finalizeAddSubFnz_128_ctxnull(bool sign, int qExpIn, U128 coeffIn, Residue residueIn,
                               Round rounding, Context *ctxnull);

// Further-specialized entry for the Fully/Borderline Swamped add and subtract
// cases, where the smaller operand lies at or below the result's least-
// significant digit and so contributes only a sub-ULP residue. The caller
// guarantees a narrower contract still:
//
// - coeff != 0 and coeff < 10^34 (the larger operand filled to <= 34 digits;
//   no precision trim is ever needed)
// - qExp in [-6176, 6111]
// - residue != RESIDUE_EXACT (a swamped operand is always inexact)
//
// This collapses finalize to: round, pack, and signal inexact -- skipping the
// 10^34 trim compare and the general round/pack machinery. The lone non-trivial
// case is a round-up that rolls 10^34-1 over the decade at the max exponent.
// (Add passes LT_HALF; subtract passes the borrow-inverted residue. The subtract
// caller pre-screens out coeff == 10^33, whose borrow would need the guard digit.)
D128 finalizeSwampedFnz_128_ctxnull(bool sign, int qExpIn, U128 coeffIn, Residue residueIn,
                                Round rounding, Context *ctxnull);

// Overflow saturation, shared with the arithmetic cores: the infinity of the
// given sign, or the largest finite magnitude when the rounding direction does
// not overflow to infinity. Signals overflow and inexact when ctxnull is
// non-nil.
D128 finalizeOverflow_ctxnull(bool sign, Round rounding, Context *ctxnull);
D128 finalizeUnderflowFullySwamped(bool sign, Round rounding, Context *ctxnull);

// Whether (qExp, coeff) is already a canonical decimal128: coeff < 10^34 and
// qExp in range.
bool isCanonical34_128(int qExp, U128 coeff);


// Finalizes a 256-bit wide product (multiply, fma): the 128-bit finalizer when
// the high half is zero, else the full-width path.
D128 finalize_256_ctxnull(bool sign, int qExpIn, U256 u256In, Residue residueIn,
                      Round rounding, Context *ctxnull);

#endif
