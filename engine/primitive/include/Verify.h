// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_VERIFY_H
#define DECIMAL128C_PRIMITIVE_VERIFY_H

// The three internal assertion contracts (CrossPlatformArchitecture.md Section 9),
// identical in behavior across every port and spelled in each language's idiom:
//   - verify -- compile-gated state assertion (Section 9.1): checked only in a verify
//     build, compiled to nothing otherwise.
//   - demand -- production runtime guard (Section 9.2): always evaluated; routes
//     through impossible on failure.
//   - impossible -- unconditional abort for unreachable code (Section 9.3); it does
//     not return.
// The empty string "" is the legal way to omit a message (the regime prohibits
// defaulting it).
//
// In C: verify is a parenthesized macro, compiled to nothing when VERIFY_ENABLED is 0;
// impossible is noreturn (the C spelling of Swift's -> Never). msg comes first, as in
// the other cores; cond is a plain expression (not a closure).

#ifndef VERIFY_ENABLED
#define VERIFY_ENABLED 1
#endif

#if defined(__GNUC__) || defined(__clang__)
#define PRIM_NORETURN __attribute__((noreturn))
#else
#define PRIM_NORETURN _Noreturn
#endif

PRIM_NORETURN void impossible(const char *msg);

#define demand(msg, cond)            \
    do {                             \
        if (!(cond)) {               \
            impossible(msg);         \
        }                            \
    } while (0)

#if VERIFY_ENABLED
#define verify(msg, cond)            \
    do {                             \
        if (!(cond)) {               \
            impossible(msg);         \
        }                            \
    } while (0)
#else
#define verify(msg, cond) ((void)0)
#endif

#endif
