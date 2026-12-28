// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "Verify.h"

#include <stdio.h>
#include <stdlib.h>

// Unconditional abort marking unreachable code (CrossPlatformArchitecture.md
// Section 9.3); never returns.
void impossible(const char *msg) {
    // abort() is noreturn, so control never returns -- the C realization of "does
    // not return" (sanctioned divergence #7).
    fprintf(stderr, "impossible: %s\n", (msg && msg[0]) ? msg : "(unreachable)");
    abort();
}
