#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes bid_wide_tables.h, constants for lgamma, tgamma, erf, erfc, sin, cos and tan: make_wide_tables.py > bid_wide_tables.h"""
from decimal import Decimal as D, getcontext

getcontext().prec = 300


def words(v, n):
    return "{" + ", ".join("0x%016xu" % ((v >> (64 * i)) & (2**64 - 1)) for i in range(n)) + "}"


def arctan_inverse(n):
    total, term, k = D(0), D(1) / n, 1
    while term > D(10) ** -290:
        total += term / k if k % 4 == 1 else -term / k
        term /= n * n
        k += 2
    return total


PI = 4 * (4 * arctan_inverse(5) - arctan_inverse(239))
print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n// Written by make_wide_tables.py. Least significant word first.")
print("#ifndef BID_WIDE_TABLES_H\n#define BID_WIDE_TABLES_H\n#include <stdint.h>")
for name, x, bits in (("LN2", D(2).ln(), 768), ("PI", PI, 766), ("INV_SQRT_PI", 1 / PI.sqrt(), 768), ("HALF_LN_2PI", (2 * PI).ln() / 2, 768)):
    v = int((x * D(2) ** bits).to_integral_value())
    assert 2**767 <= v < 2**768, name
    print("// %d fraction bits\nstatic const uint64_t WIDE_%s[12] = %s;" % (bits, name, words(v, 12)))


# 1 / pi, in whole numbers: 10^6111 / pi leaves at least 19 words after the point.
N = 338
BITS = 64 * N + 128


def arctan_inverse_bits(n):
    total, term, k = 0, 2**BITS // n, 1
    while term:
        total += term // k if k % 4 == 1 else -(term // k)
        term //= n * n
        k += 2
    return total


pi = 4 * (4 * arctan_inverse_bits(5) - arctan_inverse_bits(239))
v = 2 ** (BITS + 64 * N) // pi
print("#define WIDE_INV_PI_WORDS %d" % N)
print("static const uint64_t WIDE_INV_PI[WIDE_INV_PI_WORDS] = {")
for i in range(0, N, 4):
    print("    " + " ".join("0x%016xu," % ((v >> (64 * j)) & (2**64 - 1)) for j in range(i, min(i + 4, N))))
print("};")
print("#endif")
