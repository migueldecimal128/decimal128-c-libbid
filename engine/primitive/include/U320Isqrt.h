// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_U320ISQRT_H
#define DECIMAL128C_PRIMITIVE_U320ISQRT_H

#include "U320.h"

// floor(sqrt(r)); the root of a U320 is < 2^160, returned as a U192.
U192 isqrt_320(U320 r);

#endif
