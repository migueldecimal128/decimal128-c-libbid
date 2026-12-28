// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U256DIVREM64_H
#define DECIMAL128C_PRIMITIVE_U256DIVREM64_H

// The simple-division unit (PrimitiveLayer.md D3, Section 4.4): the full 256/64
// quotient and 64-bit remainder, divisor nonzero. It calls only downward, so the whole
// ladder ships behind the single uniform entry point divRem_q256r64_256x64; the
// dispatcher specializes by divisor width (power-of-two, 16-bit, 32-bit, 33-64-bit),
// and everything below it is platform-local decomposition (PrimitiveLayer.md Section
// 3.4). In every port but Zig, the 33-64-bit case uses Moller-Granlund Algorithm 4
// (DIV2BY1): one single-word reciprocal build, then four reciprocal-multiply steps
// with <= 2 corrections each -- no per-limb hardware divide.

#include <stdint.h>

#include "Quot256Rem64.h"

// The simple-division unit (PrimitiveLayer.md D3, Section 4.4): full 256/64
// quotient and 64-bit remainder, divisor nonzero. The contract is the entry
// point's behavior; Swift's narrow-divisor kernel ladder is JVM tuning for
// platforms lacking 128/64 hardware, so C -- which divides 128/64 natively via
// unsigned __int128 -- uses the plain 4-step base-2^64 long division.
Quot256Rem64 divRem_q256r64_256x64(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3,
                                   int64_t y0);

#endif
