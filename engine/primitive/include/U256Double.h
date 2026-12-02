// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U256DOUBLE_H
#define DECIMAL128C_PRIMITIVE_U256DOUBLE_H

#include "U128.h"
#include "U256.h"

// double bridges for the square-root seed (Core U256Sqrt). Both are decimal-agnostic
// bit math: render a 256-bit unsigned integer down to a double (floor of its top 53
// bits) so the hardware sqrt can produce a ~15-digit seed, then widen that seed back
// into a 128-bit unsigned integer.

// Renders the top (at most) 53 bits of `x`, scaled by their bit position --
// i.e. `x` floored to double precision. Used only to seed the Newton
// iteration, so discarding the low bits is immaterial.
double u256ToFloorDouble(U256 x);

// Widens a finite, non-negative double's integer value to a 128-bit
// unsigned integer, truncating any fraction. The seed value -- `sqrt` of a
// ~48-digit radicand -- is <= ~24 digits ~= 80 bits, so it always fits U128.
U128 u128FromDouble(double d);

#endif
