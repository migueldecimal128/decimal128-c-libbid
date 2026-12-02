// SPDX-License-Identifier: MIT
#include "D128HashKey.h"

#include "U128Strip.h" // strip_s128sc_128, Stripped128StripCount

// 5^-1 mod 2^64: n * INV5_64 mod 2^64 maps the multiples of 5 below 2^64 onto
// [0, MAX_QUOT5_64] and nothing else there.
static const uint64_t INV5_64 = UINT64_C(0xCCCCCCCCCCCCCCCD);

// floor((2^64-1)/5).
static const uint64_t MAX_QUOT5_64 = UINT64_C(0x3333333333333333);

// floor((2^64-1)/10).
static const uint64_t MAX_QUOT10_64 = UINT64_C(0x1999999999999999);

static inline HashKey hashKey_make(int64_t coeffDw0, int64_t coeffDw1, int32_t exp, int32_t tag) {
    HashKey k;
    k.coeffDw0 = coeffDw0;
    k.coeffDw1 = coeffDw1;
    k.exp = exp;
    k.tag = tag;
    return k;
}

static uint64_t u64StripAllTrailingZeroDigits(uint64_t c0, int *count);

// Returns the canonical hash key of `x`: equal keys exactly when
// `d128_isEqual(x, y)`, or both are NaN.
//
// Most coefficients end in a non-zero digit and are their own key, which one
// modular-inverse divisibility test settles. A one-word coefficient `c` is a
// multiple of 10 iff rotr(c * 5^-1 mod 2^64, 1) <= floor((2^64-1)/10): the rotate
// moves bit 0 to bit 63, so an odd `c` fails the compare. A two-word coefficient
// hi*2^64 + lo is = lo + hi + carry (mod 5), since 2^64 = 1 (mod 5) and a carry
// out of lo + hi is 2^64 again; it is a multiple of 10 iff lo is even and that
// sum is a multiple of 5. A multiple of 10 is stripped by
// `u64StripAllTrailingZeroDigits` (one word) or `strip_s128sc_128` (two words).
HashKey d128_hashKey(D128 x) {
    if (!d128_isFinite(x)) {
        if (d128_isNAN(x)) {
            return hashKey_make(0, 0, 0, HASHKEY_NAN);
        }
        return hashKey_make(0, 0, 0, HASHKEY_POS_INF + d128_signBit(x));
    }
    int64_t cDw0 = x.ubdLo64;
    int64_t cDw1 = d128_hi49(x);
    if ((cDw0 | cDw1) == 0) {
        return hashKey_make(0, 0, 0, HASHKEY_POS);
    }
    int32_t tag = d128_signBit(x);
    int32_t exp = d128_qExp(x);
    if (cDw1 == 0) {
        uint64_t c = (uint64_t)cDw0;
        uint64_t q = c * INV5_64;
        if (((q >> 1) | (q << 63)) > MAX_QUOT10_64) {
            return hashKey_make(cDw0, 0, exp, tag);
        }
        int count;
        uint64_t stripped = u64StripAllTrailingZeroDigits(c, &count);
        return hashKey_make((int64_t)stripped, 0, exp + count, tag);
    }
    // Both tests are folded into one bit so the common exit takes no branch on
    // the parity of the coefficient.
    uint64_t sum = (uint64_t)cDw0 + (uint64_t)cDw1;
    uint64_t carry = (sum < (uint64_t)cDw0) ? 1 : 0;
    int64_t notMul5 = (((sum + carry) * INV5_64) > MAX_QUOT5_64) ? 1 : 0;
    if ((notMul5 | (cDw0 & 1)) != 0) {
        return hashKey_make(cDw0, cDw1, exp, tag);
    }
    Stripped128StripCount ss = strip_s128sc_128(cDw0, cDw1, 33);
    return hashKey_make(ss.strippedDw0, ss.strippedDw1, exp + ss.stripCount, tag);
}

// Removes every trailing zero digit of `c0`, a non-zero multiple of 10, and
// returns the stripped value and the count removed. After the first division by
// 10 at most 18 zeros remain, and exact tests at 10^16, 10^8, 10^4, 10^2 and 10,
// each taken when it divides, remove any such count. Every divisor is a constant,
// so each test is a multiplication.
static uint64_t u64StripAllTrailingZeroDigits(uint64_t c0, int *count) {
    verify("", (c0 != 0) && ((c0 % 10) == 0));
    uint64_t c = c0 / 10;
    int n = 1;
    if ((c % UINT64_C(10000000000000000)) == 0) {
        c = c / UINT64_C(10000000000000000);
        n += 16;
    }
    if ((c % 100000000) == 0) {
        c = c / 100000000;
        n += 8;
    }
    if ((c % 10000) == 0) {
        c = c / 10000;
        n += 4;
    }
    if ((c % 100) == 0) {
        c = c / 100;
        n += 2;
    }
    if ((c % 10) == 0) {
        c = c / 10;
        n += 1;
    }
    *count = n;
    return c;
}

// The murmur3 64-bit finalizer: every input bit affects every output bit.
static inline uint64_t fmix64(uint64_t h) {
    h ^= h >> 33;
    h *= UINT64_C(0xFF51AFD7ED558CCD);
    h ^= h >> 33;
    h *= UINT64_C(0xC4CEB9FE1A85EC53);
    h ^= h >> 33;
    return h;
}

// The key's four fields are folded in order, each into the running state and
// then mixed: the coefficient low word, the high word, and the exponent and the
// tag packed into one word (the exponent's 32 bits above the tag's).
uint64_t d128_hash64(D128 x) {
    HashKey k = d128_hashKey(x);
    uint64_t expTag = ((uint64_t)(uint32_t)k.exp << 32) | (uint32_t)k.tag;
    uint64_t h = fmix64((uint64_t)k.coeffDw0);
    h = fmix64(h ^ (uint64_t)k.coeffDw1);
    return fmix64(h ^ expTag);
}
