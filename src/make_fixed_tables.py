#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes bid_fixed_tables.h, the constants for exp and log: make_fixed_tables.py > bid_fixed_tables.h"""
from decimal import Decimal as D, getcontext

getcontext().prec = 260


def words(v, n):
    return "{" + ", ".join("0x%016xu" % ((v >> (64 * i)) & (2**64 - 1)) for i in range(n)) + "}"


def fixed(x, bits):
    return int((x * D(2) ** bits).to_integral_value(rounding="ROUND_HALF_EVEN"))


def array(comment, ctype, name, dims, rows):
    print("// %s\nstatic const %s %s%s = {\n    %s};" % (comment, ctype, name, dims, ",\n    ".join(rows)))


print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n// Written by make_fixed_tables.py. Least significant word first.")
print("#ifndef BID_FIXED_TABLES_H\n#define BID_FIXED_TABLES_H\n#include <stdint.h>")
print("// ln 10 - 2 and ln 2, 256 fraction bits")
print("static const uint64_t FIXED_LN10[4] = %s;" % words(fixed(D(10).ln() - 2, 256), 4))
print("static const uint64_t FIXED_LN2[4] = %s;" % words(fixed(D(2).ln(), 256), 4))
print("// ln 2, 512 fraction bits; 1 / ln 2, 511 fraction bits")
print("static const uint64_t FIXED_LN2_512[8] = %s;" % words(fixed(D(2).ln(), 512), 8))
print("static const uint64_t FIXED_INVLN2_511[8] = %s;" % words(fixed(1 / D(2).ln(), 511), 8))
print("// ln 10, 512 fraction bits and an integer word; 1 / ln 10, 512 fraction bits")
print("static const uint64_t FIXED_LN10_512[9] = %s;" % words(fixed(D(10).ln(), 512), 9))
print("static const uint64_t FIXED_INVLN10_512[8] = %s;" % words(fixed(1 / D(10).ln(), 512), 8))
print("// 10^-34, 304 fraction bits, rounded down")
print("static const uint64_t FIXED_TENTH34[3] = %s;" % words(2**304 // 10**34, 3))
rows, shifts = [], []
for j in range(0, 81, 16):
    p = 10**j
    s = 255 + p.bit_length()
    while (2**s) // p >= 2**256:
        s -= 1
    rows.append(words((2**s) // p, 4))
    shifts.append(str(s))
array("10^-(16 j) is the row / 2^the shift, rounded down", "uint64_t", "FIXED_P10", "[6][4]", rows)
array("the shifts", "uint16_t", "FIXED_P10_SHIFT", "[6]", [", ".join(shifts)])
array("e^(i/4), 188 fraction bits", "uint64_t", "EXP_T1", "[10][3]", [words(fixed((D(i) / 4).exp(), 188), 3) for i in range(10)])
array("e^(i/32) - 1, 192 fraction bits", "uint64_t", "EXP_T2", "[8][3]", [words(fixed((D(i) / 32).exp() - 1, 192), 3) for i in range(8)])
array("e^(i/256) - 1, 192 fraction bits", "uint64_t", "EXP_T3", "[8][3]", [words(fixed((D(i) / 256).exp() - 1, 192), 3) for i in range(8)])
f, rows = 1, ["{0, 0, 0}"] * 2
for n in range(2, 21):
    f *= n
    rows.append(words(fixed(D(1) / f, 192), 3))
array("1/n!, 192 fraction bits", "uint64_t", "FIXED_FACT", "[21][3]", rows)
array("1/n, 192 fraction bits", "uint64_t", "FIXED_INV", "[26][3]", ["{0, 0, 0}"] * 2 + [words(fixed(D(1) / n, 192), 3) for n in range(2, 26)])
for t, (step, ab, n) in enumerate(((3, 6, 8), (6, 9, 11), (9, 12, 11)), 1):
    a = [-((-(1 << (ab + step))) // ((1 << step) + i)) for i in range(n)]
    array("a / 2^%d, just above 1 / (1 + i/2^%d)" % (ab, step), "uint16_t", "LOG_A%d" % t, "[%d]" % n, [", ".join(map(str, a))])
    array("-ln(a / 2^%d), 192 fraction bits" % ab, "uint64_t", "LOG_T%d" % t, "[%d][3]" % n, [words(fixed(-(D(v) / (1 << ab)).ln(), 192), 3) for v in a])
print("#endif")
