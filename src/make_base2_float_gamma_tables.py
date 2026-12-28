#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes src/bid_base2_float_gamma_tables.h: 1/sqrt(pi) and ln(2 pi)/2, each 12 64-bit
words, 768 fraction bits, least significant first, the top bit of the last word set,
for the base-2 float kernel's lgamma, tgamma, erf and erfc. decimal128-c has no such
functions; its generator, core/tools/make_base2_float_tables.py, writes the kernel's
other constants (src/bid_base2_float_tables.h here). Run from the repository root:

    python3 src/make_base2_float_gamma_tables.py > src/bid_base2_float_gamma_tables.h
"""
from decimal import Decimal as D, getcontext

getcontext().prec = 300


def arctan_inverse(n):
    total, term, k = D(0), D(1) / n, 1
    while term > D(10) ** -290:
        total += term / k if k % 4 == 1 else -term / k
        term /= n * n
        k += 2
    return total


PI = 4 * (4 * arctan_inverse(5) - arctan_inverse(239))
print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n"
      "// Written by src/make_base2_float_gamma_tables.py. Least significant word first.")
print("#ifndef DECIMAL128_C_LIBBID_BASE2_FLOAT_GAMMA_TABLES_H\n#define DECIMAL128_C_LIBBID_BASE2_FLOAT_GAMMA_TABLES_H\n"
      "#include <stdint.h>")
for name, x in (("INV_SQRT_PI", 1 / PI.sqrt()), ("HALF_LN_2PI", (2 * PI).ln() / 2)):
    v = int((x * D(2) ** 768).to_integral_value())
    assert 2**767 <= v < 2**768, name
    words = ", ".join("0x%016xu" % ((v >> (64 * i)) & (2**64 - 1)) for i in range(12))
    print("// 768 fraction bits\nstatic const uint64_t BASE2_FLOAT_%s[12] = {%s};" % (name, words))
print("#endif")
