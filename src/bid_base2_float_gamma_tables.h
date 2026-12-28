// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Written by src/make_base2_float_gamma_tables.py. Least significant word first.
#ifndef DECIMAL128_C_LIBBID_BASE2_FLOAT_GAMMA_TABLES_H
#define DECIMAL128_C_LIBBID_BASE2_FLOAT_GAMMA_TABLES_H
#include <stdint.h>
// 768 fraction bits
static const uint64_t BASE2_FLOAT_INV_SQRT_PI[12] = {0xd27a3282dada7317u, 0x9522f2f93e16b2a3u, 0x9c22f47f7b7fb57cu, 0x52561dcc244dc65eu, 0x74f76f877ffec251u, 0xbd1f4eee48e1ca78u, 0x40c036096cc79aebu, 0xc0759cf859270f11u, 0x39a15830cce620b0u, 0x1409a0ebac3e7517u, 0x71d48a7f6bfec344u, 0x906eba8214db688du};
// 768 fraction bits
static const uint64_t BASE2_FLOAT_HALF_LN_2PI[12] = {0x27086c366978e17fu, 0x9254d1304a59fb7eu, 0x307d867635c11696u, 0x926770eca54487a7u, 0xcf66ece1772badf2u, 0xb05cab571b4cda5bu, 0x93eabf905c5569bbu, 0x212f9d7fe00e86bfu, 0xdec6a3133daa155du, 0xcfb08f8d13458b4du, 0x94bc900144192023u, 0xeb3f8e4325f5a534u};
#endif
