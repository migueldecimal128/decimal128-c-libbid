// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_ASCII4DIGITS_H
#define DECIMAL128C_CORE_ASCII4DIGITS_H

#include <stdint.h>
#include <string.h> // memcpy

// D128_ASCII_4_DIGIT_TABLE[n] is the four ASCII digits of n < 10^4 with leading zeros, the
// thousands in the low byte (go-decimal's ascii4DigitTable), 40 KB. Every digit the library
// prints comes from it, four at a time: two entries make the eight ASCII digits of
// D128Print.c's ascii8Digits, and storeAscii4Digits writes four digits in one store.
extern const uint32_t D128_ASCII_4_DIGIT_TABLE[10000];

// The four ASCII digits of n < 10^4, the first in the low byte.
static inline uint32_t ascii4Digits(uint64_t n) { return D128_ASCII_4_DIGIT_TABLE[n]; }

// Writes the four digits of n < 10^4 to p[0..3], the first at p[0], in one store on
// any host byte order.
static inline void storeAscii4Digits(uint8_t *p, uint64_t n) {
    uint32_t w = D128_ASCII_4_DIGIT_TABLE[n];
#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    w = __builtin_bswap32(w);
#endif
    memcpy(p, &w, 4);
}

#endif
