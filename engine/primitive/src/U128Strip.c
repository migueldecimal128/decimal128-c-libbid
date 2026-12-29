// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "U128Strip.h"

#include "DivPow10Barrett.h" // divPow10_q128r64_128_barrett, BARRETT_POW10_MAX
#include "MulPow10.h"        // mulPow10_128_128
#include "Quot128Rem64.h"
#include "PrimitiveTables.h" // D128_POW10
#include "Tier0.h"           // ctz_int_64
#include "U128Arith.h"   // add_128_128x128
#include "Verify.h"

static uint64_t u64StripTrailingZeroDigits(int *stripCount, uint64_t dw, int maxToStrip);

Stripped128StripCount strip_s128sc_128(int64_t cDw0, int64_t cDw1, int maxToStrip) {
    verify("", (cDw0 | cDw1) != 0);
    int64_t s0 = cDw0, s1 = cDw1;
    int remaining = maxToStrip;
    int stripCount128 = 0;

    while (1) {
        // dw0's trailing-zero count is 64 when dw0 == 0 (ctz_int_64(0) == 64); it
        // exceeds BARRETT_POW10_MAX, so the chunk computation is unaffected.
        int ntzBits = ctz_int_64(s0);
        if (ntzBits == 0 || remaining == 0) {
            Stripped128StripCount r = {.strippedDw0 = s0, .strippedDw1 = s1,
                                       .stripCount = stripCount128};
            return r;
        }
        int chunk = (ntzBits < remaining) ? ntzBits : remaining;
        if (chunk > BARRETT_POW10_MAX) {
            chunk = BARRETT_POW10_MAX;
        }
        Quot128Rem64 qr = divPow10_q128r64_128_barrett(s0, s1, chunk);
        uint64_t rem = (uint64_t)qr.remDw0;
        if (rem != 0) {
            int stripCount64;
            uint64_t stripped64 = u64StripTrailingZeroDigits(&stripCount64, rem, remaining);
            U128 scaled = mulPow10_128_128(qr.quotDw0, qr.quotDw1, chunk - stripCount64);
            U128 stripped = add_128_128x128(scaled.dw0, scaled.dw1, (int64_t)stripped64, 0);
            Stripped128StripCount r = {.strippedDw0 = stripped.dw0, .strippedDw1 = stripped.dw1,
                                       .stripCount = stripCount128 + stripCount64};
            return r;
        }
        s0 = qr.quotDw0;
        s1 = qr.quotDw1;
        stripCount128 += chunk;
        remaining -= chunk;
    }
}

// Strips up to maxToStrip trailing zero digits from a single dword (< 10^14),
// descending by powers of two; returns the stripped value and the count.
static uint64_t u64StripTrailingZeroDigits(int *stripCount, uint64_t dw, int maxToStrip) {
    verify("", dw != 0);
    verify("", dw < (uint64_t)pow10_128_dw0(14)); // 10^14 fits in 64 bits (dw0)
    uint64_t t = dw;
    int ntzBits = ctz_int_64((int64_t)t);
    int limit = maxToStrip;
    int ntzd = 0;

    if (ntzBits >= 8 && limit >= 8 && t >= 100000000ULL && t % 100000000ULL == 0) {
        t /= 100000000ULL;
        ntzBits = ctz_int_64((int64_t)t);
        limit -= 8;
        ntzd += 8;
    }
    if (ntzBits >= 4 && limit >= 4 && t >= 10000ULL && t % 10000ULL == 0) {
        t /= 10000ULL;
        ntzBits = ctz_int_64((int64_t)t);
        limit -= 4;
        ntzd += 4;
    }
    if (ntzBits >= 2 && limit >= 2 && t >= 100ULL && t % 100ULL == 0) {
        t /= 100ULL;
        ntzBits = ctz_int_64((int64_t)t);
        limit -= 2;
        ntzd += 2;
    }
    if (ntzBits >= 1 && limit >= 1 && t >= 10ULL && t % 10ULL == 0) {
        t /= 10ULL;
        ntzd += 1;
    }
    *stripCount = ntzd;
    return t;
}
