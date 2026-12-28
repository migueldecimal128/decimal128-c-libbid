// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// Uses the installed headers, in every configuration, as C and as C++.
#include "bid_conf.h"
#include "bid_functions.h"
#include <stdio.h>

#if !DECIMAL_GLOBAL_ROUNDING
static _IDEC_round rnd_mode = BID_ROUNDING_TO_NEAREST;
#endif
#if !DECIMAL_GLOBAL_EXCEPTION_FLAGS
static _IDEC_flags flagsWord;
static _IDEC_flags *pfpsf = &flagsWord;
#endif

static int fails;

static void check(const char *name, BID_UINT128 r, BID_UINT64 hi, BID_UINT64 lo, _IDEC_flags want) {
    _IDEC_flags got = *pfpsf;
    if (r.w[BID_HIGH_128W] != hi || r.w[BID_LOW_128W] != lo || got != want) {
        printf("FAIL %s: %016llx%016llx flags %02x\n", name, r.w[BID_HIGH_128W], r.w[BID_LOW_128W], got);
        fails++;
    }
    *pfpsf = 0;
}

static void checkInt(const char *name, long long got, long long want) {
    if (got != want) {
        printf("FAIL %s: %lld\n", name, got);
        fails++;
    }
}

#if DECIMAL_CALL_BY_REFERENCE
#define BY(x) &x
#else
#define BY(x) x
#endif

int main(void) {
    BID_UINT128 one, three;
    one.w[BID_HIGH_128W] = 0x3040000000000000ull;
    one.w[BID_LOW_128W] = 1;
    three.w[BID_HIGH_128W] = 0x3040000000000000ull;
    three.w[BID_LOW_128W] = 3;
    BID_UINT128 r;
    int n;
    long int l;
    char text[64];

    BIDECIMAL_CALL2(bid128_add, r, one, three);
    check("add", r, 0x3040000000000000ull, 4, 0);
    rnd_mode = BID_ROUNDING_UP;
    BIDECIMAL_CALL2(bid128_div, r, one, three);
    check("div up", r, 0x2ffca45894e48295ull, 0x67d9da2155555556ull, BID_INEXACT_EXCEPTION);
    rnd_mode = BID_ROUNDING_DOWN;
    BIDECIMAL_CALL2(bid128_div, r, one, three);
    check("div down", r, 0x2ffca45894e48295ull, 0x67d9da2155555555ull, BID_INEXACT_EXCEPTION);
    rnd_mode = BID_ROUNDING_TO_NEAREST;

    BIDECIMAL_CALL2_NORND(bid128_quiet_less, n, one, three);
    checkInt("less", n, 1);
    BIDECIMAL_CALL1_NORND_NOSTAT(bid128_isZero, n, one);
    checkInt("isZero", n, 0);
    BIDECIMAL_CALL1(bid128_lrint, l, three);
    checkInt("lrint", l, 3);
    BIDECIMAL_CALL1_NORND_RESREF(bid128_to_string, text, three);
    checkInt("to_string", text[0] == '+' && text[1] == '3' && text[2] == 'E', 1);

    // the flag functions
    _IDEC_flags mask = BID_INVALID_EXCEPTION | BID_INEXACT_EXCEPTION;
    _IDEC_flags saved;
#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
#define F
#else
#define F , pfpsf
#endif
    bid_signalException(BY(mask) F);
    checkInt("signal", *pfpsf, 0x21);
#if DECIMAL_CALL_BY_REFERENCE
    bid_saveFlags(&saved, &mask F);
#else
    saved = bid_saveFlags(mask F);
#endif
    checkInt("save", saved, 0x21);
    bid_lowerFlags(BY(mask) F);
    checkInt("lower", *pfpsf, 0);
    bid_restoreFlags(BY(saved), BY(mask) F);
    checkInt("restore", *pfpsf, 0x21);
    fexcept_t held = 0;
    bid_fegetexceptflag(&held, DEC_FE_INEXACT F);
    checkInt("fegetexceptflag", held, 0x20);
    bid_feclearexcept(DEC_FE_ALL_EXCEPT F);
    checkInt("feclearexcept", bid_fetestexcept(DEC_FE_ALL_EXCEPT F), 0);
    bid_feraiseexcept(DEC_FE_OVERFLOW F);
    bid_fesetexceptflag(&held, DEC_FE_INEXACT F);
    checkInt("feraise, feset", bid_fetestexcept(DEC_FE_ALL_EXCEPT F), 0x28);
    *pfpsf = 0;

    // the rounding functions
    _IDEC_round mode = BID_ROUNDING_TO_ZERO, bad = 9, now;
#if DECIMAL_CALL_BY_REFERENCE && DECIMAL_GLOBAL_ROUNDING
    bid_setDecimalRoundingDirection(&mode);
    bid_setDecimalRoundingDirection(&bad);
    bid_getDecimalRoundingDirection(&now);
#elif DECIMAL_CALL_BY_REFERENCE
    bid_setDecimalRoundingDirection(&mode, &rnd_mode);
    bid_setDecimalRoundingDirection(&bad, &rnd_mode);
    bid_getDecimalRoundingDirection(&now, &rnd_mode);
#elif DECIMAL_GLOBAL_ROUNDING
    bid_setDecimalRoundingDirection(mode);
    bid_setDecimalRoundingDirection(bad);
    now = bid_getDecimalRoundingDirection();
#else
    rnd_mode = bid_setDecimalRoundingDirection(mode, rnd_mode);
    rnd_mode = bid_setDecimalRoundingDirection(bad, rnd_mode);
    now = bid_getDecimalRoundingDirection(rnd_mode);
#endif
    checkInt("rounding", now, BID_ROUNDING_TO_ZERO);

    // Q10 and Q11 in LIBBID_QUIRKS.md
    BID_UINT128 whole;
#if DECIMAL_CALL_BY_REFERENCE
    bid128_modf(&r, &three, &whole F);
#else
    r = bid128_modf(three, &whole F);
#endif
    checkInt("Q10", rnd_mode, (DECIMAL_GLOBAL_ROUNDING) ? BID_ROUNDING_TO_NEAREST : BID_ROUNDING_TO_ZERO);
    *pfpsf = 0;
#if DECIMAL_CALL_BY_REFERENCE
    bid128_nan(&r, "12345678901234567890123456789012345");
#else
    r = bid128_nan("12345678901234567890123456789012345");
#endif
    checkInt("Q11", *pfpsf, (DECIMAL_GLOBAL_EXCEPTION_FLAGS) ? 0x20 : 0);

    printf("%d failures\n", fails);
    return fails != 0;
}
