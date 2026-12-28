// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The unit tests write each BID_UINT128 as {{low, high}}, and their code reads w[0] as
// the low word. A library built with LIBBID_BIG_ENDIAN=1 (libbid's BID_BIG_ENDIAN) keeps
// the high word in w[0], so each value going into the library, and each result coming
// out, passes through bidWordOrder. With BID_BIG_ENDIAN 0 it returns its argument.
// Include it after the test's own BID_UINT128.
static inline BID_UINT128 bidWordOrder(BID_UINT128 x) {
#if BID_BIG_ENDIAN
    uint64_t high = x.w[0];
    x.w[0] = x.w[1];
    x.w[1] = high;
#endif
    return x;
}
