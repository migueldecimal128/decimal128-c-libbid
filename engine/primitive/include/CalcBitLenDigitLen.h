// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_CALCBITLENDIGITLEN_H
#define DECIMAL128C_PRIMITIVE_CALCBITLENDIGITLEN_H

#include <stdint.h>

// The length family (PrimitiveLayer.md D6, D22): bitLen/digitLen over 128- and 256-bit
// magnitudes. Limb forms only (D23/D24): operands are ascending dword limbs; trailing
// scalars (the precomputed bitLen) last. digitLen is the two-step (bitLen * 1233) >> 12
// floor estimate plus one unsigned D128_POW10 compare; bitLen composes from leading-zero
// counts. Lengths are always recomputed, never cached (D7). digitLen_int_32 is the
// scalar (32-bit-operand) member of the contract length family (D32, narrowing D22);
// helpers such as calcBitLenInt and calcDigitLen64 are platform-local decomposition per
// D6, not contract.
//
// In C: backend-agnostic. 128/256-bit length is expressed through the dword primitives
// (clz_int_64, cmp_int_128x128_pow10, cmp_int_256x256) and the pow10 accessors, so no
// `unsigned __int128` appears here -- the native form fuses through those inlines to
// the same code, and the synth (MSVC) form composes from dwords.

int bitLen_int_128(int64_t xDw0, int64_t xDw1);
int digitLen_int_128(int64_t xDw0, int64_t xDw1);
int digitLen_int_128_withBitLen(int64_t xDw0, int64_t xDw1, int bitLen);

int bitLen_int_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3);
int digitLen_int_256(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3);
int digitLen_int_256_withBitLen(int64_t xDw0, int64_t xDw1, int64_t xDw2, int64_t xDw3, int bitLen);

// Decimal digit length of a small non-negative scalar (qExp etc.): the same
// (bitLen * 1233) >> 12 estimate plus one D128_POW10 compare as the 128-bit form.
int digitLen_int_32(int x);

#endif
