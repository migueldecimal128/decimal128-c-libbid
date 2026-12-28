// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Decimal32 and decimal64 text functions that readtest uses to read and show operands.
// Good enough for its data; not part of the library.
#include "bid_conf.h"
#include "bid_functions.h"
#include <string.h>

#if DECIMAL_CALL_BY_REFERENCE
#define ARG(T, x) T *p##x
#define GET(T, x) T x = *p##x;
#define RESULT(T) void
#define OUT(T) T *pres,
#define RETURN(v) *pres = (v)
#else
#define ARG(T, x) T x
#define GET(T, x)
#define RESULT(T) T
#define OUT(T)
#define RETURN(v) return (v)
#endif

#if DECIMAL_GLOBAL_ROUNDING
#define SET_ROUND
#elif DECIMAL_CALL_BY_REFERENCE
#define SET_ROUND _IDEC_round rnd_mode = *prnd_mode;
#else
#define SET_ROUND
#endif

void bid64_to_string(char *str, ARG(BID_UINT64, x) _EXC_FLAGS_PARAM) {
    GET(BID_UINT64, x)
    BID_UINT128 wide;
    _IDEC_flags keep = *pfpsf;
    BIDECIMAL_CALL1_NORND(bid64_to_bid128, wide, x);
    BIDECIMAL_CALL1_NORND_RESREF(bid128_to_string, str, wide);
    *pfpsf = keep;
}

void bid32_to_string(char *str, ARG(BID_UINT32, x) _EXC_FLAGS_PARAM) {
    GET(BID_UINT32, x)
    BID_UINT128 wide;
    _IDEC_flags keep = *pfpsf;
    BIDECIMAL_CALL1_NORND(bid32_to_bid128, wide, x);
    BIDECIMAL_CALL1_NORND_RESREF(bid128_to_string, str, wide);
    *pfpsf = keep;
}

RESULT(BID_UINT64) bid64_from_string(OUT(BID_UINT64) char *ps _RND_MODE_PARAM _EXC_FLAGS_PARAM) {
    SET_ROUND
    BID_UINT128 wide;
    BID_UINT64 res;
    BIDECIMAL_CALL1_RESARG(bid128_from_string, wide, ps);
    _IDEC_flags keep = *pfpsf;
    BIDECIMAL_CALL1(bid128_to_bid64, res, wide);
    if ((wide.w[BID_HIGH_128W] & 0x7e00000000000000ull) == 0x7e00000000000000ull) {
        res |= 0x0200000000000000ull; // still signaling
        *pfpsf = keep;
    }
    RETURN(res);
}

RESULT(BID_UINT32) bid32_from_string(OUT(BID_UINT32) char *ps _RND_MODE_PARAM _EXC_FLAGS_PARAM) {
    SET_ROUND
    BID_UINT128 wide;
    BID_UINT32 res;
    BIDECIMAL_CALL1_RESARG(bid128_from_string, wide, ps);
    _IDEC_flags keep = *pfpsf;
    BIDECIMAL_CALL1(bid128_to_bid32, res, wide);
    if ((wide.w[BID_HIGH_128W] & 0x7e00000000000000ull) == 0x7e00000000000000ull) {
        res |= 0x02000000u; // still signaling
        *pfpsf = keep;
    }
    RETURN(res);
}
