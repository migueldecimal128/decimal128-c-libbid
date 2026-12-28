#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 MiguelDecimal128
# SPDX-License-Identifier: MIT
"""Writes bid_dpd_table.h, the value of each 10-bit DPD group and the group of each value: make_dpd_table.py > bid_dpd_table.h"""


def value(n):
    p, q, r, s, t, u, v, w, x, y = ((n >> i) & 1 for i in range(9, -1, -1))
    small = lambda a, b, c: 4 * a + 2 * b + c
    if not v:
        d = small(p, q, r), small(s, t, u), small(w, x, y)
    elif not w and not x:
        d = small(p, q, r), small(s, t, u), 8 + y
    elif not w:
        d = small(p, q, r), 8 + u, small(s, t, y)
    elif not x:
        d = 8 + r, small(s, t, u), small(p, q, y)
    elif not s and not t:
        d = 8 + r, 8 + u, small(p, q, y)
    elif not s:
        d = 8 + r, small(p, q, u), 8 + y
    elif not t:
        d = small(p, q, r), 8 + u, 8 + y
    else:
        d = 8 + r, 8 + u, 8 + y
    return 100 * d[0] + 10 * d[1] + d[2]


print("// SPDX-FileCopyrightText: 2026 MiguelDecimal128\n// SPDX-License-Identifier: MIT\n// Written by make_dpd_table.py.")
print("#ifndef BID_DPD_TABLE_H\n#define BID_DPD_TABLE_H\n#include <stdint.h>")
print("static const uint16_t DPD_VALUE[1024] = {")
for i in range(0, 1024, 16):
    print("    " + ", ".join(str(value(k)) for k in range(i, i + 16)) + ",")
print("};")
# Some values have more than one group. The smallest is the standard one.
group = {}
for k in range(1024):
    group.setdefault(value(k), k)
print("static const uint16_t DPD_GROUP[1000] = {")
for i in range(0, 1000, 20):
    print("    " + ", ".join(str(group[k]) for k in range(i, i + 20)) + ",")
print("};\n#endif")
