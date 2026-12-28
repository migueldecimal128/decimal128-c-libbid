#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes bid_special_tables.h, for the fast lgamma, tgamma, erf and erfc: make_special_tables.py > bid_special_tables.h"""
from decimal import Decimal as D, getcontext
from fractions import Fraction as F
from math import comb

getcontext().prec = 130


def fixed(x, bits):
    return int((x * D(2) ** bits).to_integral_value(rounding="ROUND_HALF_EVEN"))


def words(v):
    v %= 2**192
    return "{" + ", ".join("0x%016xu" % ((v >> (64 * i)) & (2**64 - 1)) for i in range(3)) + "}"


def dec(f):
    return D(f.numerator) / D(f.denominator)


def array(comment, name, values, bits):
    print("// %s\nstatic const uint64_t %s[%d][3] = {\n    %s};" % (comment, name, len(values), ",\n    ".join(words(fixed(v, bits)) for v in values)))


B = [F(1)]
for n in range(1, 130):
    B.append(-sum(comb(n + 1, k) * B[k] for k in range(n)) / (n + 1))


def zeta(s):  # Euler-Maclaurin
    N = 60
    t = sum(D(1) / D(n) ** s for n in range(1, N)) + D(N) ** (1 - s) / (s - 1) + D(N) ** (-s) / 2
    r = F(s)
    for k in range(1, 50):
        t += dec(B[2 * k] * r) * D(N) ** (-s - 2 * k + 1) / dec(fact(2 * k))
        r *= (s + 2 * k - 1) * (s + 2 * k)
    return t


def fact(n):
    r = F(1)
    for i in range(2, n + 1):
        r *= i
    return r


N = 200  # Euler's constant
gamma = sum(D(1) / n for n in range(1, N)) + D(1) / (2 * N) - D(N).ln()
for k in range(1, 40):
    gamma += dec(B[2 * k] / (2 * k)) / D(N) ** (2 * k)
arctan = lambda n: sum((D(1) if k % 2 == 0 else D(-1)) / (2 * k + 1) / D(n) ** (2 * k + 1) for k in range(100))
PI = 4 * (4 * arctan(5) - arctan(239))
# 1/Gamma(1+z) = exp(gamma z - zeta(2) z^2/2 + zeta(3) z^3/3 - ...)
M = 50
c = [D(0), gamma] + [(-1) ** (k + 1) * zeta(k) / k for k in range(2, M)]
a = [D(1)]
for n in range(1, M):
    a.append(sum(k * c[k] * a[n - k] for k in range(1, n + 1)) / n)
while abs(a[-1]) * D(2) ** -len(a) < D(2) ** -182:
    a.pop()
r = a[1:] + ([D(0)] if len(a) % 2 == 0 else [])
print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n// Written by make_special_tables.py. Least significant word first.")
print("#ifndef BID_SPECIAL_TABLES_H\n#define BID_SPECIAL_TABLES_H\n#include <stdint.h>")
array("(1/Gamma(1+z) - 1) / z, powers of z^2, signed, 191 fraction bits", "INV_GAMMA_EVEN", r[0::2], 191)
array("and times z, powers of z^2", "INV_GAMMA_ODD", r[1::2], 191)
st, k = [], 1
while True:
    v = dec(B[2 * k] / (2 * k * (2 * k - 1))) / D(24) ** (2 * k - 2)
    if abs(v) < D(2) ** -188:
        break
    st.append(abs(v))
    k += 1
array("|B(2k)| / (2k (2k-1) 24^(2k-2)), from k = 1", "STIRLING", st, 192)
si, k = [], 1
while True:
    v = (PI / 2) ** (2 * k) / dec(fact(2 * k + 1))
    if v < D(2) ** -190:
        break
    si.append(v)
    k += 1
array("(pi/2)^2k / (2k+1)!, from k = 1", "SINE", si, 192)
er, k = [], 0
while True:
    v = 1 / PI.sqrt() / dec(fact(k) * (2 * k + 1))
    if v < D(2) ** -190:
        break
    er.append(v)
    k += 1
array("1 / (sqrt(pi) k! (2k+1))", "ERF", er, 192)
ak, k = [D("0.5")], 1
while True:
    v = (D("-0.09") * k * k).exp()
    if v < D(2) ** -157:
        break
    ak.append(v)
    k += 1
array("e^(-0.09 k^2); half of it at k = 0", "ERFC_A", ak, 192)
print("static const uint64_t ERFC_2H_PI[3] = %s; // 0.6 / pi" % words(fixed(D("0.6") / PI, 192)))
print("static const uint64_t ERFC_2PI_H[5] = %s; // 2 pi / 0.3, 256 fraction bits" % ("{" + ", ".join("0x%016xu" % ((fixed(2 * PI / D("0.3"), 256) >> (64 * i)) & (2**64 - 1)) for i in range(5)) + "}"))
print("static const uint64_t HALF_LN_2PI[3] = %s;" % words(fixed((2 * PI).ln() / 2, 192)))
print("#endif")
