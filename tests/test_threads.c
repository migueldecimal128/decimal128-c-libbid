// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
// The global settings belong to each thread, except on macOS, where all threads share
// them, as in libbid.
#include "bid_conf.h"
#include "bid_functions.h"
#include <pthread.h>
#include <stdio.h>

#if defined(__APPLE__)
#define SHARED 1
#else
#define SHARED 0
#endif

static int fails;

#if DECIMAL_GLOBAL_ROUNDING || DECIMAL_GLOBAL_EXCEPTION_FLAGS
static void checkInt(const char *name, unsigned int got, unsigned int want) {
    if (got != want) {
        printf("FAIL %s: %u\n", name, got);
        fails++;
    }
}
#endif

// Runs alone: the main thread waits for it.
static void *other(void *unused) {
    (void)unused;
#if DECIMAL_GLOBAL_ROUNDING
    checkInt("round at start", _IDEC_glbround, (SHARED) ? BID_ROUNDING_UP : BID_ROUNDING_TO_NEAREST);
    _IDEC_glbround = BID_ROUNDING_DOWN;
#endif
#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
    checkInt("flags at start", _IDEC_glbflags, (SHARED) ? BID_INEXACT_EXCEPTION : 0);
    bid_feraiseexcept(DEC_FE_OVERFLOW); // through the library
#endif
    return NULL;
}

int main(void) {
#if DECIMAL_GLOBAL_ROUNDING
    _IDEC_glbround = BID_ROUNDING_UP;
#endif
#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
    bid_feraiseexcept(DEC_FE_INEXACT);
#endif
    pthread_t thread;
    if (pthread_create(&thread, NULL, other, NULL) != 0 || pthread_join(thread, NULL) != 0) {
        printf("FAIL thread\n");
        return 1;
    }
#if DECIMAL_GLOBAL_ROUNDING
    checkInt("round after", _IDEC_glbround, (SHARED) ? BID_ROUNDING_DOWN : BID_ROUNDING_UP);
#endif
#if DECIMAL_GLOBAL_EXCEPTION_FLAGS
    checkInt("flags after", _IDEC_glbflags, BID_INEXACT_EXCEPTION | ((SHARED) ? BID_OVERFLOW_EXCEPTION : 0));
#endif
    printf("%d failures\n", fails);
    return fails != 0;
}
