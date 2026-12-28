// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The library's functions, in the configuration being built. Each line of the table
// below becomes one function: its arguments follow libbid's rules for the
// configuration, and it calls the d128bid_* function of the same name. In configuration
// 000 the d128bid_* function is itself the library's (DIRECT, below).
//
// The public headers are included, so a signature that differs from libbid's does not
// compile.
#include "bid_conf.h"
#include "bid_functions.h"

// With global settings, libbid's headers make macros of these names.
#pragma push_macro("pfpsf")
#pragma push_macro("rnd_mode")
#undef pfpsf
#undef rnd_mode
#include "bid_small.h"
#pragma pop_macro("rnd_mode")
#pragma pop_macro("pfpsf")

#if DECIMAL_GLOBAL_ROUNDING
BID_THREAD _IDEC_round _IDEC_glbround = BID_ROUNDING_TO_NEAREST;
#define RND _IDEC_glbround
#elif DECIMAL_CALL_BY_REFERENCE
#define RND *prnd_mode
#else
#define RND rnd_mode
#endif

#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
BID_THREAD _IDEC_flags _IDEC_glbflags = BID_EXACT_STATUS;
#define FLAGS (&_IDEC_glbflags)
#else
#define FLAGS pfpsf
#endif

// In configuration 000 each function of the table below already has libbid's signature:
// direct_names.h, made by make_direct_names.py, gives it libbid's name, and there is no
// wrapper. Its declaration here is then one of libbid's, so the compiler checks the two
// signatures against each other.
#define DIRECT (!DECIMAL_CALL_BY_REFERENCE && !DECIMAL_GLOBAL_ROUNDING && !DECIMAL_GLOBAL_EXCEPTION_FLAGS)
#if DIRECT != defined(D128BID_DIRECT_NAMES)
#error "direct_names.h is for configuration 000, and only for it"
#endif

// Parts of a declaration, of a d128bid_* declaration, and of a call to it, for a
// function with rounding and flags (RF), flags only (F), or neither (N).
#define PARAM_RF _RND_MODE_PARAM _EXC_FLAGS_PARAM
#define PARAM_F _EXC_FLAGS_PARAM
#define PARAM_N
#define CORE_RF , _IDEC_round, _IDEC_flags *
#define CORE_F , _IDEC_flags *
#define CORE_N
#define CALL_RF , RND, FLAGS
#define CALL_F , FLAGS
#define CALL_N

#if DECIMAL_CALL_BY_REFERENCE
#define RESULT(T) void
#define OUT(T) T *pres,
#define RETURN(T) *pres = (T)
#define ARG(T, x) T *p##x
#define VAL(x) *p##x
#else
#define RESULT(T) T
#define OUT(T)
#define RETURN(T) return (T)
#define ARG(T, x) T x
#define VAL(x) x
#endif

#if DIRECT
#define ONE(kind, T, name, X) T d128bid_##name(X CORE_##kind);
#define TWO(kind, T, name, X, Y) T d128bid_##name(X, Y CORE_##kind);
#define ONE_NAMED(kind, T, name, core, X) T d128bid_##core(X CORE_##kind);
#define TWO_NAMED(kind, T, name, core, X, Y) T d128bid_##core(X, Y CORE_##kind);
#define THREE_NAMED(kind, T, name, core, X, Y, Z) T d128bid_##core(X, Y, Z CORE_##kind);
#else
#define ONE(kind, T, name, X)                                                              \
    T d128bid_##name(X CORE_##kind);                                                       \
    RESULT(T) bid128_##name(OUT(T) ARG(X, x) PARAM_##kind) {                               \
        RETURN(T) d128bid_##name(VAL(x) CALL_##kind);                                      \
    }

#define TWO(kind, T, name, X, Y)                                                           \
    T d128bid_##name(X, Y CORE_##kind);                                                    \
    RESULT(T) bid128_##name(OUT(T) ARG(X, x), ARG(Y, y) PARAM_##kind) {                    \
        RETURN(T) d128bid_##name(VAL(x), VAL(y) CALL_##kind);                              \
    }

// The same for functions whose names do not start with bid128_.
#define ONE_NAMED(kind, T, name, core, X)                                                  \
    T d128bid_##core(X CORE_##kind);                                                       \
    RESULT(T) name(OUT(T) ARG(X, x) PARAM_##kind) {                                        \
        RETURN(T) d128bid_##core(VAL(x) CALL_##kind);                                      \
    }

#define TWO_NAMED(kind, T, name, core, X, Y)                                               \
    T d128bid_##core(X, Y CORE_##kind);                                                    \
    RESULT(T) name(OUT(T) ARG(X, x), ARG(Y, y) PARAM_##kind) {                             \
        RETURN(T) d128bid_##core(VAL(x), VAL(y) CALL_##kind);                              \
    }

#define THREE_NAMED(kind, T, name, core, X, Y, Z)                                          \
    T d128bid_##core(X, Y, Z CORE_##kind);                                                 \
    RESULT(T) name(OUT(T) ARG(X, x), ARG(Y, y), ARG(Z, z) PARAM_##kind) {                  \
        RETURN(T) d128bid_##core(VAL(x), VAL(y), VAL(z) CALL_##kind);                      \
    }
#endif

#define TO_INT(T, type)                                                                    \
    ONE(F, T, to_##type##_rnint, BID_UINT128)                                              \
    ONE(F, T, to_##type##_rninta, BID_UINT128)                                             \
    ONE(F, T, to_##type##_int, BID_UINT128)                                                \
    ONE(F, T, to_##type##_floor, BID_UINT128)                                              \
    ONE(F, T, to_##type##_ceil, BID_UINT128)                                               \
    ONE(F, T, to_##type##_xrnint, BID_UINT128)                                             \
    ONE(F, T, to_##type##_xrninta, BID_UINT128)                                            \
    ONE(F, T, to_##type##_xint, BID_UINT128)                                               \
    ONE(F, T, to_##type##_xfloor, BID_UINT128)                                             \
    ONE(F, T, to_##type##_xceil, BID_UINT128)

TWO(RF, BID_UINT128, add, BID_UINT128, BID_UINT128)
TWO(RF, BID_UINT128, sub, BID_UINT128, BID_UINT128)
TWO(RF, BID_UINT128, mul, BID_UINT128, BID_UINT128)
TWO(RF, BID_UINT128, div, BID_UINT128, BID_UINT128)
TWO(RF, BID_UINT128, quantize, BID_UINT128, BID_UINT128)
TWO(RF, BID_UINT128, fdim, BID_UINT128, BID_UINT128)
ONE(RF, BID_UINT128, sqrt, BID_UINT128)
ONE(RF, BID_UINT128, exp, BID_UINT128)
ONE(RF, BID_UINT128, exp2, BID_UINT128)
ONE(RF, BID_UINT128, exp10, BID_UINT128)
ONE(RF, BID_UINT128, expm1, BID_UINT128)
ONE(RF, BID_UINT128, log, BID_UINT128)
ONE(RF, BID_UINT128, log2, BID_UINT128)
ONE(RF, BID_UINT128, log10, BID_UINT128)
ONE(RF, BID_UINT128, log1p, BID_UINT128)
ONE(RF, BID_UINT128, lgamma, BID_UINT128)
ONE(RF, BID_UINT128, tgamma, BID_UINT128)
ONE(RF, BID_UINT128, erf, BID_UINT128)
ONE(RF, BID_UINT128, erfc, BID_UINT128)
ONE(RF, BID_UINT128, sin, BID_UINT128)
ONE(RF, BID_UINT128, cos, BID_UINT128)
ONE(RF, BID_UINT128, tan, BID_UINT128)
ONE(RF, BID_UINT128, asin, BID_UINT128)
ONE(RF, BID_UINT128, acos, BID_UINT128)
ONE(RF, BID_UINT128, atan, BID_UINT128)
TWO(RF, BID_UINT128, atan2, BID_UINT128, BID_UINT128)
ONE(RF, BID_UINT128, sinh, BID_UINT128)
ONE(RF, BID_UINT128, cosh, BID_UINT128)
ONE(RF, BID_UINT128, tanh, BID_UINT128)
ONE(RF, BID_UINT128, asinh, BID_UINT128)
ONE(RF, BID_UINT128, acosh, BID_UINT128)
ONE(RF, BID_UINT128, atanh, BID_UINT128)
ONE(RF, BID_UINT128, cbrt, BID_UINT128)
TWO(RF, BID_UINT128, hypot, BID_UINT128, BID_UINT128)
TWO(RF, BID_UINT128, pow, BID_UINT128, BID_UINT128)
ONE(RF, BID_UINT128, nearbyint, BID_UINT128)
ONE(RF, BID_UINT128, round_integral_exact, BID_UINT128)
ONE(F, BID_UINT128, round_integral_nearest_even, BID_UINT128)
ONE(F, BID_UINT128, round_integral_nearest_away, BID_UINT128)
ONE(F, BID_UINT128, round_integral_negative, BID_UINT128)
ONE(F, BID_UINT128, round_integral_positive, BID_UINT128)
ONE(F, BID_UINT128, round_integral_zero, BID_UINT128)
TWO(F, int, quiet_equal, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_greater, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_greater_equal, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_greater_unordered, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_less, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_less_equal, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_less_unordered, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_not_equal, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_not_greater, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_not_less, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_ordered, BID_UINT128, BID_UINT128)
TWO(F, int, quiet_unordered, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_greater, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_greater_equal, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_greater_unordered, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_less, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_less_equal, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_less_unordered, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_not_greater, BID_UINT128, BID_UINT128)
TWO(F, int, signaling_not_less, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, minnum, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, maxnum, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, minnum_mag, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, maxnum_mag, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, rem, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, fmod, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, nextafter, BID_UINT128, BID_UINT128)
TWO(F, BID_UINT128, nexttoward, BID_UINT128, BID_UINT128)
ONE(F, BID_UINT128, quantum, BID_UINT128)
ONE(F, BID_UINT128, logb, BID_UINT128)
ONE(F, BID_UINT128, nextup, BID_UINT128)
ONE(F, BID_UINT128, nextdown, BID_UINT128)
ONE(F, int, quantexp, BID_UINT128)
ONE(F, long long int, llquantexp, BID_UINT128)
ONE(F, int, ilogb, BID_UINT128)
TWO(RF, BID_UINT128, scalbn, BID_UINT128, int)
TWO(RF, BID_UINT128, ldexp, BID_UINT128, int)
TWO(RF, BID_UINT128, scalbln, BID_UINT128, long int)
TO_INT(char, int8)
TO_INT(short, int16)
TO_INT(int, int32)
TO_INT(BID_SINT64, int64)
TO_INT(unsigned char, uint8)
TO_INT(unsigned short, uint16)
TO_INT(unsigned int, uint32)
TO_INT(BID_UINT64, uint64)
ONE(RF, long int, lrint, BID_UINT128)
ONE(RF, long long int, llrint, BID_UINT128)
ONE(F, long int, lround, BID_UINT128)
ONE(F, long long int, llround, BID_UINT128)
ONE(N, int, isSigned, BID_UINT128)
ONE(N, int, isNormal, BID_UINT128)
ONE(N, int, isSubnormal, BID_UINT128)
ONE(N, int, isFinite, BID_UINT128)
ONE(N, int, isZero, BID_UINT128)
ONE(N, int, isInf, BID_UINT128)
ONE(N, int, isNaN, BID_UINT128)
ONE(N, int, isSignaling, BID_UINT128)
ONE(N, int, isCanonical, BID_UINT128)
ONE(N, int, radix, BID_UINT128)
ONE(N, BID_UINT128, copy, BID_UINT128)
ONE(N, BID_UINT128, negate, BID_UINT128)
ONE(N, BID_UINT128, abs, BID_UINT128)
TWO(N, BID_UINT128, copySign, BID_UINT128, BID_UINT128)
TWO(N, int, sameQuantum, BID_UINT128, BID_UINT128)
TWO(N, int, totalOrder, BID_UINT128, BID_UINT128)
TWO(N, int, totalOrderMag, BID_UINT128, BID_UINT128)
ONE(N, BID_UINT128, from_int32, int)
ONE(N, BID_UINT128, from_uint32, unsigned int)
ONE(N, BID_UINT128, from_int64, BID_SINT64)
ONE(N, BID_UINT128, from_uint64, BID_UINT64)

// Other formats, and operations that mix decimal64 (d) and decimal128 (q).
ONE_NAMED(F, BID_UINT128, bid64_to_bid128, from_bid64, BID_UINT64)
ONE_NAMED(F, BID_UINT128, bid32_to_bid128, from_bid32, BID_UINT32)
ONE_NAMED(RF, BID_UINT64, bid128_to_bid64, to_bid64, BID_UINT128)
ONE_NAMED(RF, BID_UINT32, bid128_to_bid32, to_bid32, BID_UINT128)
ONE_NAMED(RF, BID_UINT128, binary32_to_bid128, from_binary32, float)
ONE_NAMED(RF, BID_UINT128, binary64_to_bid128, from_binary64, double)
ONE_NAMED(RF, float, bid128_to_binary32, to_binary32, BID_UINT128)
ONE_NAMED(RF, double, bid128_to_binary64, to_binary64, BID_UINT128)
ONE_NAMED(N, BID_UINT128, bid_to_dpd128, to_dpd, BID_UINT128)
ONE_NAMED(N, BID_UINT128, bid_dpd_to_bid128, from_dpd, BID_UINT128)
ONE_NAMED(RF, BID_UINT128, bid128d_sqrt, d_sqrt, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dd_add, dd_add, BID_UINT64, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dq_add, dq_add, BID_UINT64, BID_UINT128)
TWO_NAMED(RF, BID_UINT128, bid128qd_add, qd_add, BID_UINT128, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dd_sub, dd_sub, BID_UINT64, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dq_sub, dq_sub, BID_UINT64, BID_UINT128)
TWO_NAMED(RF, BID_UINT128, bid128qd_sub, qd_sub, BID_UINT128, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dd_mul, dd_mul, BID_UINT64, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dq_mul, dq_mul, BID_UINT64, BID_UINT128)
TWO_NAMED(RF, BID_UINT128, bid128qd_mul, qd_mul, BID_UINT128, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dd_div, dd_div, BID_UINT64, BID_UINT64)
TWO_NAMED(RF, BID_UINT128, bid128dq_div, dq_div, BID_UINT64, BID_UINT128)
TWO_NAMED(RF, BID_UINT128, bid128qd_div, qd_div, BID_UINT128, BID_UINT64)
THREE_NAMED(RF, BID_UINT128, bid128ddd_fma, ddd_fma, BID_UINT64, BID_UINT64, BID_UINT64)
THREE_NAMED(RF, BID_UINT128, bid128ddq_fma, ddq_fma, BID_UINT64, BID_UINT64, BID_UINT128)
THREE_NAMED(RF, BID_UINT128, bid128dqd_fma, dqd_fma, BID_UINT64, BID_UINT128, BID_UINT64)
THREE_NAMED(RF, BID_UINT128, bid128dqq_fma, dqq_fma, BID_UINT64, BID_UINT128, BID_UINT128)
THREE_NAMED(RF, BID_UINT128, bid128qdd_fma, qdd_fma, BID_UINT128, BID_UINT64, BID_UINT64)
THREE_NAMED(RF, BID_UINT128, bid128qdq_fma, qdq_fma, BID_UINT128, BID_UINT64, BID_UINT128)
THREE_NAMED(RF, BID_UINT128, bid128qqd_fma, qqd_fma, BID_UINT128, BID_UINT128, BID_UINT64)

// Functions with a shape of their own.

BID_UINT128 d128bid_fma(BID_UINT128, BID_UINT128, BID_UINT128, _IDEC_round, _IDEC_flags *);
int d128bid_class(BID_UINT128);
BID_UINT128 d128bid_frexp(BID_UINT128, int *);
BID_UINT128 d128bid_modf(BID_UINT128, BID_UINT128 *, _IDEC_flags *);
BID_UINT128 d128bid_from_string(char *, _IDEC_round, _IDEC_flags *);
void d128bid_to_string(char *, BID_UINT128, _IDEC_flags *);
BID_UINT128 d128bid_nan(const char *, _IDEC_round, _IDEC_flags *);
BID_UINT128 d128bid_inf(void);

#if !DIRECT
RESULT(BID_UINT128) bid128_fma(OUT(BID_UINT128) ARG(BID_UINT128, x), ARG(BID_UINT128, y), ARG(BID_UINT128, z) PARAM_RF) {
    RETURN(BID_UINT128) d128bid_fma(VAL(x), VAL(y), VAL(z) CALL_RF);
}
#endif

RESULT(BID_UINT128) bid128_frexp(OUT(BID_UINT128) ARG(BID_UINT128, x), int *exp) {
    RETURN(BID_UINT128) d128bid_frexp(VAL(x), exp);
}

RESULT(BID_UINT128) bid128_modf(OUT(BID_UINT128) ARG(BID_UINT128, x), BID_UINT128 *pint PARAM_F) {
    BID_UINT128 whole;
    BID_UINT128 part = d128bid_modf(VAL(x), &whole, FLAGS);
#if DECIMAL_GLOBAL_ROUNDING
    _IDEC_glbround = 0; // as libbid (LIBBID_QUIRKS.md Q10)
#endif
    *pint = whole;
    RETURN(BID_UINT128) part;
}

RESULT(BID_UINT128) bid128_from_string(OUT(BID_UINT128) char *ps PARAM_RF) {
    RETURN(BID_UINT128) d128bid_from_string(ps CALL_RF);
}

void bid128_to_string(char *str, ARG(BID_UINT128, x) PARAM_F) {
    d128bid_to_string(str, VAL(x), FLAGS);
}

// With global settings, reading the tag uses them and may raise flags, as in libbid
// (LIBBID_QUIRKS.md Q11).
RESULT(BID_UINT128) bid128_nan(OUT(BID_UINT128) const char *tagp) {
#if DECIMAL_GLOBAL_ROUNDING
    _IDEC_round round = _IDEC_glbround;
#else
    _IDEC_round round = BID_ROUNDING_TO_NEAREST;
#endif
#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
    _IDEC_flags *flags = &_IDEC_glbflags;
#else
    _IDEC_flags ignored = 0;
    _IDEC_flags *flags = &ignored;
#endif
    RETURN(BID_UINT128) d128bid_nan(tagp, round, flags);
}

// The same shape in every configuration. Only global settings have any effect.
#if DECIMAL_GLOBAL_ROUNDING
#define STRTOD_RND _IDEC_glbround
#else
#define STRTOD_RND BID_ROUNDING_TO_NEAREST
#endif

#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
#define STRTOD_FLAGS &_IDEC_glbflags
#else
#define STRTOD_FLAGS &(_IDEC_flags){0}
#endif

BID_UINT128 d128bid_strtod(const char *, char **, _IDEC_round, _IDEC_flags *);
BID_UINT128 d128bid_wcstod(const wchar_t *, wchar_t **, _IDEC_round, _IDEC_flags *);

BID_UINT128 bid_strtod128(const char *ps_in, char **endptr) {
    return d128bid_strtod(ps_in, endptr, STRTOD_RND, STRTOD_FLAGS);
}

BID_UINT128 bid_wcstod128(const wchar_t *ps_in, wchar_t **endptr) {
    return d128bid_wcstod(ps_in, endptr, STRTOD_RND, STRTOD_FLAGS);
}

// Rounding modes other than the five are ignored.
#define VALID_ROUND(r) ((r) <= BID_ROUNDING_TIES_AWAY)

#if DECIMAL_CALL_BY_REFERENCE

void bid128_class(int *pres, BID_UINT128 *px) { *pres = d128bid_class(*px); }
void bid128_inf(BID_UINT128 *pres) { *pres = d128bid_inf(); }
void bid_is754(int *retval) { *retval = 0; }
void bid_is754R(int *retval) { *retval = 1; }

void bid_signalException(_IDEC_flags *pflagsmask _EXC_FLAGS_PARAM) { *FLAGS |= *pflagsmask & BID_IEEE_FLAGS; }
void bid_lowerFlags(_IDEC_flags *pflagsmask _EXC_FLAGS_PARAM) { *FLAGS &= ~(*pflagsmask & BID_IEEE_FLAGS); }

void bid_testFlags(_IDEC_flags *praised, _IDEC_flags *pflagsmask _EXC_FLAGS_PARAM) {
    *praised = *FLAGS & *pflagsmask & BID_IEEE_FLAGS;
}

void bid_testSavedFlags(_IDEC_flags *praised, _IDEC_flags *psavedflags, _IDEC_flags *pflagsmask) {
    *praised = *psavedflags & *pflagsmask & BID_IEEE_FLAGS;
}

void bid_restoreFlags(_IDEC_flags *pflagsvalues, _IDEC_flags *pflagsmask _EXC_FLAGS_PARAM) {
    // In two steps, as libbid, in case the pointers are the same.
    *FLAGS = *FLAGS & ~(*pflagsmask & BID_IEEE_FLAGS);
    *FLAGS = *FLAGS | (*pflagsvalues & *pflagsmask & BID_IEEE_FLAGS);
}

void bid_saveFlags(_IDEC_flags *pflagsvalues, _IDEC_flags *pflagsmask _EXC_FLAGS_PARAM) {
    *pflagsvalues = *FLAGS & *pflagsmask & BID_IEEE_FLAGS;
}

void bid_getDecimalRoundingDirection(_IDEC_round *rounding_mode _RND_MODE_PARAM) { *rounding_mode = RND; }

void bid_setDecimalRoundingDirection(_IDEC_round *rounding_mode _RND_MODE_PARAM) {
    if (VALID_ROUND(*rounding_mode)) {
        RND = *rounding_mode;
    }
}

#else

class_t bid128_class(BID_UINT128 x) { return (class_t)d128bid_class(x); }
BID_UINT128 bid128_inf(void) { return d128bid_inf(); }
int bid_is754(void) { return 0; }
int bid_is754R(void) { return 1; }

void bid_signalException(_IDEC_flags flagsmask _EXC_FLAGS_PARAM) { *FLAGS |= flagsmask & BID_IEEE_FLAGS; }
void bid_lowerFlags(_IDEC_flags flagsmask _EXC_FLAGS_PARAM) { *FLAGS &= ~(flagsmask & BID_IEEE_FLAGS); }
_IDEC_flags bid_testFlags(_IDEC_flags flagsmask _EXC_FLAGS_PARAM) { return *FLAGS & flagsmask & BID_IEEE_FLAGS; }
_IDEC_flags bid_testSavedFlags(_IDEC_flags savedflags, _IDEC_flags flagsmask) { return savedflags & flagsmask & BID_IEEE_FLAGS; }

void bid_restoreFlags(_IDEC_flags flagsvalues, _IDEC_flags flagsmask _EXC_FLAGS_PARAM) {
    *FLAGS = (*FLAGS & ~(flagsmask & BID_IEEE_FLAGS)) | (flagsvalues & flagsmask & BID_IEEE_FLAGS);
}

_IDEC_flags bid_saveFlags(_IDEC_flags flagsmask _EXC_FLAGS_PARAM) { return *FLAGS & flagsmask & BID_IEEE_FLAGS; }

#if DECIMAL_GLOBAL_ROUNDING
_IDEC_round bid_getDecimalRoundingDirection(void) { return _IDEC_glbround; }

void bid_setDecimalRoundingDirection(_IDEC_round rounding_mode) {
    if (VALID_ROUND(rounding_mode)) {
        _IDEC_glbround = rounding_mode;
    }
}
#else
_IDEC_round bid_getDecimalRoundingDirection(_IDEC_round rnd_mode) { return rnd_mode; }

_IDEC_round bid_setDecimalRoundingDirection(_IDEC_round rounding_mode, _IDEC_round rnd_mode) {
    return (VALID_ROUND(rounding_mode)) ? rounding_mode : rnd_mode;
}
#endif
#endif

// These take their arguments the same way in every configuration.
void bid_feclearexcept(int excepts _EXC_FLAGS_PARAM) { *FLAGS &= ~((_IDEC_flags)excepts & DEC_FE_ALL_EXCEPT); }
void bid_feraiseexcept(int excepts _EXC_FLAGS_PARAM) { *FLAGS |= (_IDEC_flags)excepts & DEC_FE_ALL_EXCEPT; }
int bid_fetestexcept(int excepts _EXC_FLAGS_PARAM) { return (int)(*FLAGS & (_IDEC_flags)excepts & DEC_FE_ALL_EXCEPT); }

void bid_fegetexceptflag(fexcept_t *flagp, int excepts _EXC_FLAGS_PARAM) {
    _IDEC_flags mask = (_IDEC_flags)excepts & DEC_FE_ALL_EXCEPT;
    *flagp = (fexcept_t)((*flagp & ~mask) | (*FLAGS & mask));
}

void bid_fesetexceptflag(const fexcept_t *flagp, int excepts _EXC_FLAGS_PARAM) {
    _IDEC_flags mask = (_IDEC_flags)excepts & DEC_FE_ALL_EXCEPT;
    *FLAGS = (*FLAGS & ~mask) | (*flagp & mask);
}
