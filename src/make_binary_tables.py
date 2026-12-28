#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes bid_binary_tables.h, the powers of ten for the binary32 and binary64 conversions:
    make_binary_tables.py > bid_binary_tables.h
    make_binary_tables.py --check    proves that 192 bits are always enough (takes a minute)

The proof: a conversion multiplies by a power of ten that is too high by less than one last
bit, and drops the product's low words, which hold all of the error. That gives the right
result and flags if the exact product is either on a rounding boundary or further from it than
the error. A rounding boundary is a result, or a point halfway between two results."""
import sys
from fractions import Fraction as F

LOW, HIGH = -358, 357


def log2_10(k):  # as in bid128_binary.c
    return (k * 1741647) >> 19


def row(k):
    v = F(10) ** k / F(2) ** (log2_10(k) - 191)
    assert 2**191 <= v
    p = -(-v.numerator // v.denominator)
    assert p < 2**192
    return p


def nearest(a, most):
    """The smallest nonzero distance from n * a to an integer, for 1 <= n <= most."""
    n, d = a.numerator % a.denominator, a.denominator
    if d <= most:
        return F(1, d)
    # Convergents: |q a - p| is least at the last one whose q is at most `most`.
    x, y, q0, q1 = d, n, 0, 1
    if y == 0:
        return None
    while True:
        t = x // y
        q2 = t * q1 + q0
        if q2 > most:
            break
        x, y, q0, q1 = y, x - t * y, q1, q2
    r = (q1 * a.numerator) % a.denominator
    return F(min(r, a.denominator - r), a.denominator)


def check():
    for e in range(-1100, 1100):
        d = (e * 1262611) >> 22
        assert F(10) ** d <= F(2) ** e < F(10) ** (d + 1)
    # From binary: m * 2^e (m < 2^53, e from -1074 to 971) times 10^k, as 34 digits and a half.
    worst = F(1)
    ks = set()
    for top in range(-1074, 1024):
        d = (top * 1262611) >> 22
        for k in (33 - d, 32 - d):
            ks.add(k)
            for e in range(max(top - 52, -1074), max(top - 52, -1074) + 1):
                x = nearest(2 * F(2) ** e * F(10) ** k, 2 ** (top - e + 1) - 1)
                if x is not None:
                    worst = min(worst, x / (2 * 10**34))
    assert LOW <= min(ks) and max(ks) <= HIGH
    # The product is at least 2^254 and the error below 2^64, and words from 2^64 up are kept.
    assert worst > F(2) ** (65 - 254)
    print("from binary: 2^%.1f away, 2^-189 is enough" % (worst.numerator.bit_length() - worst.denominator.bit_length()))
    # To binary: c * 10^e as 53 bits and a half. Fewer bits only leave out boundaries.
    worst = F(1)
    for e in range(LOW, 309):
        for g in range(log2_10(e) - 54, log2_10(e) + 63):
            unit = F(10) ** e / F(2) ** g
            most = min(10**34 - 1, int(F(2) ** 54 / unit))
            if most < 1:
                continue
            x = nearest(unit, most)
            if x is not None:
                worst = min(worst, x / 2**54)
    # The product is at least 2^318 and the error below 2^128, and words from 2^128 up are kept.
    assert worst > F(2) ** (129 - 318)
    print("to binary: 2^%.1f away, 2^-189 is enough" % (worst.numerator.bit_length() - worst.denominator.bit_length()))
    # Below 10^LOW everything is less than half of the smallest binary64.
    assert 10**34 * F(10) ** LOW < F(2) ** -1075


if "--check" in sys.argv:
    check()
    sys.exit()
print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n// Written by make_binary_tables.py. Least significant word first.")
print("#ifndef BID_BINARY_TABLES_H\n#define BID_BINARY_TABLES_H\n#include <stdint.h>")
print("#define BINARY_P10_LOW (%d)\n#define BINARY_P10_HIGH %d" % (LOW, HIGH))
print("// 10^k * 2^(191 - floor(log2 10^k)), rounded up; k starts at BINARY_P10_LOW. Exact for k from 0 to 82.")
print("static const uint64_t BINARY_P10[%d][3] = {" % (HIGH - LOW + 1))
for k in range(LOW, HIGH + 1):
    p = row(k)
    print("    {" + ", ".join("0x%016xu" % ((p >> (64 * i)) & (2**64 - 1)) for i in range(3)) + "},")
print("};\n#endif")
