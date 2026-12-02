// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_D128HASHKEY_H
#define DECIMAL128C_CORE_D128HASHKEY_H

// hashKey, a non-computational operation: the canonical hash key of a value
// (WrapperLayer.md Section 4.2). Two values have equal keys exactly when they
// compare equal under IEEE ==, or are both NaN. A hash is built over the key,
// never over the stored words.

#include <stdbool.h>
#include <stdint.h>

#include "D128.h"

// Tags of a HashKey: the kind and the sign in one field. A finite tag is the
// sign bit, so it is HASHKEY_POS or HASHKEY_NEG; an infinity's tag is
// HASHKEY_POS_INF plus the sign bit.
enum {
    HASHKEY_POS = 0,     // a positive finite value, or any zero
    HASHKEY_NEG = 1,     // a negative non-zero finite value
    HASHKEY_POS_INF = 2, // +inf
    HASHKEY_NEG_INF = 3, // -inf
    HASHKEY_NAN = 4      // a NaN, quiet or signaling, of either sign
};

// The canonical hash key of a value.
//
// A non-zero finite value has its coefficient with all trailing zeros removed and
// its exponent raised by their count, so every member of a cohort gives one key.
// A zero gives the key of +0E+0, an infinity its sign alone and a NaN its kind
// alone. The exponent is not capped by the format's range: the key is not an
// encoding. The kind and the sign share the one `tag` field, so the key has four
// fields. Every field is set (zero where unused), so two keys compare equal
// field by field, and a caller may hash the four fields as they stand.
typedef struct HashKey {
    int64_t coeffDw0; // coefficient bits 63..0; zero for zero, infinities and NaN
    int64_t coeffDw1; // coefficient bits 112..64; zero for zero, infinities and NaN
    int32_t exp;      // exponent of the stripped coefficient; zero for zero, infinities and NaN
    int32_t tag;      // one of HASHKEY_POS .. HASHKEY_NAN
} HashKey;

// Returns the canonical hash key of `x`: equal keys exactly when
// `d128_isEqual(x, y)`, or both are NaN.
HashKey d128_hashKey(D128 x);

// Returns a 64-bit hash of `x` consistent with IEEE equality: equal hashes when
// `d128_isEqual(x, y)`, and one hash for every NaN. It is a fixed function of
// the value (unseeded, the same in every process): the four fields of
// `d128_hashKey(x)` mixed by the murmur3 64-bit finalizer.
uint64_t d128_hash64(D128 x);

// Whether two keys are equal, field by field.
static inline bool hashKey_equal(HashKey a, HashKey b) {
    return (a.coeffDw0 == b.coeffDw0) && (a.coeffDw1 == b.coeffDw1) && (a.exp == b.exp) && (a.tag == b.tag);
}

#endif
