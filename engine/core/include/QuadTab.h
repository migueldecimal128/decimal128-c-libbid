// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_QUADTAB_H
#define DECIMAL128C_CORE_QUADTAB_H

#include <stdint.h>
#include <string.h> // memcpy

// QUAD_TAB[n] is the four ASCII characters of n < 10^4 with leading zeros, the
// thousands in the low byte (go-decimal's and decimal128-go's quadTab), 40 KB. Every
// digit the library prints comes from it, four at a time: two entries make the
// eight-digit lane of D128Print.c, and storeQuad writes four digits in one store.
extern const uint32_t QUAD_TAB[10000];

// The four ASCII digits of n < 10^4, the first in the low byte.
static inline uint32_t quadTab(uint64_t n) { return QUAD_TAB[n]; }

// Writes the four digits of n < 10^4 to p[0..3], the first at p[0], in one store on
// any host byte order.
static inline void storeQuad(uint8_t *p, uint64_t n) {
    uint32_t w = QUAD_TAB[n];
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    w = __builtin_bswap32(w);
#endif
    memcpy(p, &w, 4);
}

#endif
