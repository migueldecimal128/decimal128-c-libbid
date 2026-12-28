#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes bid_trig_tables.h, the fixed-point constants of sin, cos, tan, asin, acos, atan and atan2
(bid_fixed_trig.c), the same as decimal128-c's core/include/FixedPointTrigTables.h:
make_trig_tables.py > bid_trig_tables.h"""
from decimal import Decimal as D, getcontext, ROUND_FLOOR

getcontext().prec = 320
EPS = D(10) ** -300


def words(v, n):
    assert 0 <= v < 2 ** (64 * n)
    return "{" + ", ".join("0x%016xu" % ((v >> (64 * i)) & (2**64 - 1)) for i in range(n)) + "}"


def nearest(x, bits):
    """x 2^bits rounded to nearest, which the precision must decide."""
    s = x * D(2) ** bits
    k = int(s.to_integral_value(rounding=ROUND_FLOOR))
    f = s - k
    assert abs(f - D(1) / 2) > D(10) ** -250, "rounding not decided"
    return k + (f > D(1) / 2)


def arctan_inverse(n):
    total, term, k = D(0), D(1) / n, 1
    while term > EPS:
        total += term / k if k % 4 == 1 else -term / k
        term /= n * n
        k += 2
    return total


PI = 4 * (4 * arctan_inverse(5) - arctan_inverse(239))


def sin_cos(x):
    s, c, term, n = D(0), D(0), D(1), 0
    while abs(term) > EPS or n < 2:
        if n % 2 == 0:
            c += term if n % 4 == 0 else -term
        else:
            s += term if n % 4 == 1 else -term
        n += 1
        term = term * x / n
    return s, c


def atan(x):  # 0 <= x <= 1: halved twice, then the series
    for _ in range(2):
        x = x / (1 + (1 + x * x).sqrt())
    total, term, k = D(0), x, 1
    while term > EPS:
        total += term / k if k % 4 == 1 else -term / k
        term *= x * x
        k += 2
    return 4 * total


def table(name, comment, values):
    print("// " + comment)
    print("static const uint64_t %s[%d][3] = {" % (name, len(values)))
    for v in values:
        print("    " + words(nearest(v, 192), 3) + ",")
    print("};")


def decimal_const(name, v):
    """v in [0.1, 10) as 34 digits rounded down, c * 10^-33, and whether the rest is above a half."""
    s = v * D(10) ** 33
    c = int(s.to_integral_value(rounding=ROUND_FLOOR))
    rest = s - c - D(1) / 2
    assert abs(rest) > D(10) ** -250, "half not decided"
    print("#define %s_C ((u128)0x%016xu << 64 | 0x%016xu)" % (name, c >> 64, c & (2**64 - 1)))
    print("#define %s_ABOVE_HALF %s" % (name, "true" if rest > 0 else "false"))


print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT")
print("// Written by make_trig_tables.py. Least significant word first, 192 fraction bits, rounded to")
print("// nearest unless said otherwise: the constants of bid_fixed_trig.c.")
print("#ifndef BID_TRIG_TABLES_H\n#define BID_TRIG_TABLES_H\n#include <stdint.h>")
print("// pi / 4")
print("static const uint64_t TRIG_PI_OVER_4[3] = %s;" % words(nearest(PI / 4, 192), 3))
print("// 1/pi, 512 fraction bits, rounded down")
print("static const uint64_t TRIG_INV_PI[8] = %s;" % words(int((D(2) ** 512 / PI).to_integral_value(rounding=ROUND_FLOOR)), 8))
sc = [sin_cos(PI * j / 1024) for j in range(257)]
table("TRIG_SIN", "sin(pi j / 1024), j from 0 to 256", [s for s, c in sc])
table("TRIG_VERS", "1 - cos(pi j / 1024), j from 0 to 256", [1 - c for s, c in sc])
table("TRIG_ATAN_MID", "atan((2j + 1) / 128), j from 0 to 63: the arctangents of the midpoints of the steps of 1/64",
      [atan(D(2 * j + 1) / 128) for j in range(64)])
table("TRIG_ODD_INV", "1/(2k + 1), k from 0 to 14 (entry 0 unused)", [D(0)] + [D(1) / (2 * k + 1) for k in range(1, 15)])
print("// pi/2, 3pi/4 and pi as c * 10^-33 and pi/4 as c * 10^-34, c their first 34 digits, and whether the rest")
print("// is above a half of the last digit: the special values of atan and atan2 (d128bid_nudge rounds them)")
decimal_const("TRIG_DEC_PI_OVER_4", PI / 4 * 10)
decimal_const("TRIG_DEC_PI_OVER_2", PI / 2)
decimal_const("TRIG_DEC_3PI_OVER_4", PI * 3 / 4)
decimal_const("TRIG_DEC_PI", PI)
print("#endif")
