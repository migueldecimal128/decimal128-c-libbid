// SPDX-License-Identifier: MIT
// Written by make_wide_tables.py. Least significant word first.
#ifndef BID_WIDE_TABLES_H
#define BID_WIDE_TABLES_H
#include <stdint.h>
// 768 fraction bits
static const uint64_t WIDE_LN2[12] = {0x256fa0ec7657f74bu, 0xb9ea9bc3b136603bu, 0x1acbda11317c387eu, 0x3e96ca16224ae8c5u, 0x27573b291169b825u, 0xed2eae35c1382144u, 0x559552fb4afa1b10u, 0xe7b876206debac98u, 0x8a0d175b8baafa2bu, 0x40f343267298b62du, 0xc9e3b39803f2f6afu, 0xb17217f7d1cf79abu};
// 766 fraction bits
static const uint64_t WIDE_PI[12] = {0xee386bfb5a899fa6u, 0x0bff5cb6f406b7edu, 0xf44c42e9a637ed6bu, 0xe485b576625e7ec6u, 0x4fe1356d6d51c245u, 0x302b0a6df25f1437u, 0xef9519b3cd3a431bu, 0x514a08798e3404ddu, 0x020bbea63b139b22u, 0x29024e088a67cc74u, 0xc4c6628b80dc1cd1u, 0xc90fdaa22168c234u};
// 768 fraction bits
static const uint64_t WIDE_INV_SQRT_PI[12] = {0xd27a3282dada7317u, 0x9522f2f93e16b2a3u, 0x9c22f47f7b7fb57cu, 0x52561dcc244dc65eu, 0x74f76f877ffec251u, 0xbd1f4eee48e1ca78u, 0x40c036096cc79aebu, 0xc0759cf859270f11u, 0x39a15830cce620b0u, 0x1409a0ebac3e7517u, 0x71d48a7f6bfec344u, 0x906eba8214db688du};
// 768 fraction bits
static const uint64_t WIDE_HALF_LN_2PI[12] = {0x27086c366978e17fu, 0x9254d1304a59fb7eu, 0x307d867635c11696u, 0x926770eca54487a7u, 0xcf66ece1772badf2u, 0xb05cab571b4cda5bu, 0x93eabf905c5569bbu, 0x212f9d7fe00e86bfu, 0xdec6a3133daa155du, 0xcfb08f8d13458b4du, 0x94bc900144192023u, 0xeb3f8e4325f5a534u};
#endif
