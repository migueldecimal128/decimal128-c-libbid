// SPDX-License-Identifier: MIT
#include "IntegerParsePrint.h"

#include "D128Constants.h" // ascii_0
#include "Tier0.h"         // ushr_64_64, umulHi_64_64x64, hi32_64
#include "Verify.h"

// Magic reciprocals for division by powers of 10.
static const int64_t M_U32_DIV_1E1 = INT64_C(0xCCCCCCCD);
static const int S_U32_DIV_1E1 = 35;
static const int64_t M_U32_DIV_1E2 = INT64_C(0x51EB851F);
static const int S_U32_DIV_1E2 = 37;
static const int64_t M_U64_DIV_1E4 = INT64_C(0x346DC5D63886594B);
static const int S_U64_DIV_1E4_HI = 11;
static const int64_t M_U64_DIV_1E8 = (int64_t)0xABCC77118461CEFDULL;
static const int S_U64_DIV_1E8_HI = 26;
static const int64_t DIVISOR_1E8 = INT64_C(100000000);

// Signed dword arithmetic here is intended to wrap; -fwrapv (see top-level
// CMakeLists) makes signed +/-/* overflow defined two's-complement wrapping,
// matching Swift's &*/&-. The one place a value can legitimately exceed the
// signed range (the q1<<32 low-limb recombine in u128ToASCII) is spelled as an
// unsigned shift, which is defined everywhere independent of -fwrapv.

static void render8DigitsBeforeIndex(int64_t dw, uint8_t *ascii, int offMaxx);

void uIntToASCII(int digitPrintCount, int u, uint8_t *ascii, int off) {
    verify("", u >= 0);
    u64ToASCII(digitPrintCount, (int64_t)u, ascii, off);
}

void u64ToASCII(int digitPrintCount, int64_t value, uint8_t *ascii, int off) {
    int digitsRemaining = digitPrintCount;
    int ich = off + digitsRemaining;
    int64_t t = value;
    while (digitsRemaining >= 8) {
        int64_t q = ushr_64_64(umulHi_64_64x64(t, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r = t - q * DIVISOR_1E8;
        t = q;
        render8DigitsBeforeIndex(r, ascii, ich);
        ich -= 8;
        digitsRemaining -= 8;
    }
    if (digitsRemaining > 0) {
        renderTailDigitsBeforeIndex(digitsRemaining, t, ascii, ich);
    }
}

void u128ToASCII(int digitPrintCount, U128 value, uint8_t *ascii, int off) {
    int64_t hi = value.dw1;
    int64_t lo = value.dw0;
    int ich = off + digitPrintCount;
    int remainingDigitCount = digitPrintCount;
    const int64_t mask32 = INT64_C(0xFFFFFFFF);

    while (hi != 0) {
        // Schoolbook division of (hi, lo) by 1e8, eight digits at a time.
        int64_t q2 = ushr_64_64(umulHi_64_64x64(hi, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r2 = hi - q2 * DIVISOR_1E8;
        int64_t s2 = (r2 << 32) | hi32_64(lo);
        int64_t q1 = ushr_64_64(umulHi_64_64x64(s2, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r1 = s2 - q1 * DIVISOR_1E8;
        int64_t s1 = (r1 << 32) | (lo & mask32);
        int64_t q0 = ushr_64_64(umulHi_64_64x64(s1, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r0 = s1 - q0 * DIVISOR_1E8;

        // q1 can occupy the top half of 32 bits, so q1<<32 may exceed the
        // signed range: assemble the low limb with an unsigned (logical) shift.
        lo = (int64_t)(((uint64_t)q1 << 32) + (uint64_t)q0);
        hi = q2;
        render8DigitsBeforeIndex(r0, ascii, ich);
        ich -= 8;
        remainingDigitCount -= 8;
    }
    while (remainingDigitCount >= 8) {
        int64_t q = ushr_64_64(umulHi_64_64x64(lo, M_U64_DIV_1E8), S_U64_DIV_1E8_HI);
        int64_t r = lo - q * DIVISOR_1E8;
        lo = q;
        render8DigitsBeforeIndex(r, ascii, ich);
        ich -= 8;
        remainingDigitCount -= 8;
    }
    if (remainingDigitCount > 0) {
        renderTailDigitsBeforeIndex(remainingDigitCount, lo, ascii, ich);
    }
}

static void render8DigitsBeforeIndex(int64_t dw, uint8_t *ascii, int offMaxx) {
    int64_t abcd = ushr_64_64(umulHi_64_64x64(dw, M_U64_DIV_1E4), S_U64_DIV_1E4_HI);
    int64_t efgh = dw - abcd * 10000;

    int64_t ab = ushr_64_64(abcd * M_U32_DIV_1E2, S_U32_DIV_1E2);
    int64_t cd = abcd - ab * 100;
    int64_t ef = ushr_64_64(efgh * M_U32_DIV_1E2, S_U32_DIV_1E2);
    int64_t gh = efgh - ef * 100;

    int64_t a = ushr_64_64(ab * M_U32_DIV_1E1, S_U32_DIV_1E1);
    int64_t b = ab - a * 10;
    int64_t c = ushr_64_64(cd * M_U32_DIV_1E1, S_U32_DIV_1E1);
    int64_t d = cd - c * 10;
    int64_t e = ushr_64_64(ef * M_U32_DIV_1E1, S_U32_DIV_1E1);
    int64_t f = ef - e * 10;
    int64_t g = ushr_64_64(gh * M_U32_DIV_1E1, S_U32_DIV_1E1);
    int64_t h = gh - g * 10;

    uint8_t z = ascii_0;
    ascii[offMaxx - 8] = (uint8_t)((uint8_t)a + z);
    ascii[offMaxx - 7] = (uint8_t)((uint8_t)b + z);
    ascii[offMaxx - 6] = (uint8_t)((uint8_t)c + z);
    ascii[offMaxx - 5] = (uint8_t)((uint8_t)d + z);
    ascii[offMaxx - 4] = (uint8_t)((uint8_t)e + z);
    ascii[offMaxx - 3] = (uint8_t)((uint8_t)f + z);
    ascii[offMaxx - 2] = (uint8_t)((uint8_t)g + z);
    ascii[offMaxx - 1] = (uint8_t)((uint8_t)h + z);
}

void renderTailDigitsBeforeIndex(int renderDigitCount, int64_t value, uint8_t *ascii, int offMaxx) {
    int64_t t = value;
    int remainingDigitCount = renderDigitCount;
    int ib = offMaxx;
    uint8_t z = ascii_0;

    while (remainingDigitCount >= 4) {
        int64_t t0 = ushr_64_64(umulHi_64_64x64(t, M_U64_DIV_1E4), S_U64_DIV_1E4_HI);
        int64_t abcd = t - t0 * 10000;
        t = t0;
        int64_t ab = ushr_64_64(abcd * M_U32_DIV_1E2, S_U32_DIV_1E2);
        int64_t cd = abcd - ab * 100;
        int64_t a = ushr_64_64(ab * M_U32_DIV_1E1, S_U32_DIV_1E1);
        int64_t b = ab - a * 10;
        int64_t c = ushr_64_64(cd * M_U32_DIV_1E1, S_U32_DIV_1E1);
        int64_t d = cd - c * 10;
        ascii[ib - 4] = (uint8_t)((uint8_t)a + z);
        ascii[ib - 3] = (uint8_t)((uint8_t)b + z);
        ascii[ib - 2] = (uint8_t)((uint8_t)c + z);
        ascii[ib - 1] = (uint8_t)((uint8_t)d + z);
        ib -= 4;
        remainingDigitCount -= 4;
    }
    while (remainingDigitCount > 0) {
        int64_t divTen = ushr_64_64(t * INT64_C(0xCCCCCCCD), 35);
        uint8_t digit = (uint8_t)(t - divTen * 10);
        ib -= 1;
        ascii[ib] = (uint8_t)(z + digit);
        t = divTen;
        remainingDigitCount -= 1;
    }
}
