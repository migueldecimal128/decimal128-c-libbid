// SPDX-License-Identifier: MIT
#include "D128CodecBid.h"

static const int QTINY_NEG_6176 = -6176;
static const int QMAX_6111 = 6111;

// 10^34 - 1 (34 nines) and 10^33 - 1 (33 nines), split into hi/lo 64-bit halves.
static const int64_t COEFF_MAX_HI = INT64_C(0x0001ED09BEAD87C0);
static const int64_t COEFF_MAX_LO = INT64_C(0x378D8E63FFFFFFFF);
static const int64_t PAYLOAD_MAX_HI = INT64_C(0x0000314DC6448D93);
static const int64_t PAYLOAD_MAX_LO = INT64_C(0x38C15B09FFFFFFFF);

static int64_t encodeSignAndGCombinationFieldBid128(D128 d, int mostSigBits3);

// decimal64 canonical maxima, each fitting one 64-bit word.
static const int64_t COEFF64_MAX = INT64_C(9999999999999999);  // 10^16 - 1
static const int64_t PAYLOAD64_MAX = INT64_C(999999999999999); // 10^15 - 1

// MARK: - Encode

U128 bid128Encode(D128 d) {
    // Pick the source coefficient based on classification:
    //   finite -> raw 113-bit binary coefficient (< 10^34)
    //   NaN    -> raw 110-bit payload (< 10^33)
    //   Inf    -> 0 (no coefficient bits in T)
    U128 coeff;
    if (d128_isFIN(d)) {
        coeff = d128_u128(d);
    } else if (d128_isNAN(d)) {
        coeff = d128_nanPayload(d);
    } else {
        verify("", d128_isINF(d));
        coeff.dw0 = 0;
        coeff.dw1 = 0;
    }

    int64_t coeffHi64 = coeff.dw1;
    int mostSigBits3 = (int)(ushr_64_64(coeffHi64, 110 - 64) & 0x07);

    int64_t signCombo = encodeSignAndGCombinationFieldBid128(d, mostSigBits3);

    int64_t significandHi46 = coeffHi64 & ((INT64_C(1) << (110 - 64)) - 1);
    int64_t bidHi = signCombo | significandHi46;
    int64_t bidLo = coeff.dw0;

    return fromLoHi_128_64x64(bidLo, bidHi);
}

// Encodes the BID-128 sign bit and 17-bit G combination field, returning them
// positioned in the upper 18 bits of an `int64_t` (sign in bit 63, G in bits 62..46).
//
// For finite values, G encodes the biased exponent (14 bits) shifted left by 3
// and OR'd with the top 3 coefficient bits.
// For Infinity / NaN, G uses the reserved patterns.
static int64_t encodeSignAndGCombinationFieldBid128(D128 d, int mostSigBits3) {
    int64_t signBitLong = (int64_t)((uint64_t)d128_signBit(d) << 63);
    int gCombinationField;

    if (d128_isFIN(d)) {
        int qExp = d128_qExp(d);
        verify("", qExp >= QTINY_NEG_6176 && qExp <= QMAX_6111);
        int biasedQExp = qExp - QTINY_NEG_6176; // bias is 6176
        // The biased exponent must fit in 14 bits; its top 2 bits cannot be 11
        // (reserved for non-finite tags).
        verify("", (biasedQExp & 0x3000) != 0x3000);
        gCombinationField = (biasedQExp << 3) | mostSigBits3;
    } else if (d128_isINF(d)) {
        gCombinationField = 0x1E << 12; // G[0:4] = 11110
    } else {
        verify("", d128_isNAN(d));
        if (d128_isSNAN(d)) {
            gCombinationField = 0x3F << 11; // G[0:5] = 111111
        } else {
            gCombinationField = 0x3E << 11; // G[0:5] = 111110
        }
    }

    return signBitLong | (int64_t)((uint64_t)(uint32_t)gCombinationField << 46);
}

// MARK: - Decode

D128 bid128Decode(int64_t bidHi, int64_t bidLo) {
    // IEEE 754-2019 Table 3.6 D128 interchange-format parameters.
    const int bias = 6176;
    const int w5 = 17;  // combination field width
    const int t = 110;  // trailing significand width

    bool sign = ushr_64_64(bidHi, 63) != 0;
    int combination = (int)(ushr_64_64(bidHi, t - 64) & 0x1FFFF);
    int64_t coeffTHi = bidHi & ((INT64_C(1) << (t - 64)) - 1); // lower 46 bits

    int top2 = combination >> (w5 - 2);
    int top4 = combination >> (w5 - 4);
    int top5 = combination >> (w5 - 5);

    int64_t coeffHiPrefix;
    int qExp;

    if (top2 != 0x3) {
        // Case A: biased exponent in top 14 bits of G, coefficient prefix in
        // the low 3 bits of G.
        int biasedExponentE = combination >> 3;
        qExp = biasedExponentE - bias;
        coeffHiPrefix = (int64_t)(combination & 0x07);
    } else if (top4 != 0xF) {
        // Case B: biased exponent in middle 14 bits of G, coefficient prefix
        // = 8 + low bit of G (IEEE 754-2019 Section 3.5.2 c) 2) ii)).
        int biasedExponentE = (combination >> 1) & ((1 << 14) - 1);
        qExp = biasedExponentE - bias;
        coeffHiPrefix = 8 + (int64_t)(combination & 1);
    } else if (top5 == 0x1E) {
        return d128_infinity(sign); // Infinity: lower bits ignored.
    } else {
        verify("", top5 == 0x1F);
        // NaN: T is the 110-bit payload; payloads exceeding 10^33 - 1 are
        // canonicalized to zero.
        bool isSignaling = ((combination >> (w5 - 6)) & 1) != 0;
        // Payload limbs are bidLo (low 64) and coeffTHi (high 46).
        int64_t payloadCanonLo;
        int64_t payloadCanonHi;
        if (ucmp_int_64x64(coeffTHi, PAYLOAD_MAX_HI) > 0
            || (coeffTHi == PAYLOAD_MAX_HI
                && ucmp_int_64x64(bidLo, PAYLOAD_MAX_LO) > 0)) {
            payloadCanonLo = 0;
            payloadCanonHi = 0;
        } else {
            payloadCanonLo = bidLo;
            payloadCanonHi = coeffTHi;
        }
        return d128_nan_64x64(sign, isSignaling, payloadCanonLo, payloadCanonHi);
    }

    // Finite: assemble the 113-bit coefficient from the prefix and T.
    int64_t dw1Bits = (int64_t)((uint64_t)coeffHiPrefix << (t - 64)) | coeffTHi;
    int64_t dw0Bits = bidLo;

    // Non-canonical finite coefficient (> 10^34 - 1) is treated as zero.
    if (isZero_bool_128(dw0Bits, dw1Bits)
        || ucmp_int_64x64(dw1Bits, COEFF_MAX_HI) > 0
        || (dw1Bits == COEFF_MAX_HI && ucmp_int_64x64(dw0Bits, COEFF_MAX_LO) > 0)) {
        return d128_zero(sign, qExp);
    }
    return decimalFNZ_64x64(sign, qExp, dw0Bits, dw1Bits);
}

// MARK: - D128 convenience surface

D128 d128_from_bid128(U128 bid) {
    return bid128Decode(bid.dw1, bid.dw0);
}

U128 d128_to_bid128(D128 x) {
    return bid128Encode(x);
}

// MARK: - Decimal64 (BID) decode

// Decodes a `D128` from a 64-bit BID-encoded decimal64 value (IEEE 754-2019
// Section 3.5.2). Every decimal64 value is a strict subset of decimal128, so this decode
// is exact and lossless -- there is no rounding, no context, and no signaling. The
// coefficient (<= 16 digits, < 2^54) and NaN payload (<= 15 digits) each fit in a
// single 64-bit word, so unlike `bid128Decode` this is entirely single-word.
//
// Non-canonical finite coefficients (those exceeding 10^16 - 1) are treated as
// zero per the IEEE specification. Non-canonical NaN payloads (>= 10^15) are
// canonicalized to zero.
D128 bid64Decode(int64_t bid64) {
    // IEEE 754-2019 Table 3.6 Decimal64 interchange-format parameters.
    const int bias = 398;
    const int w5 = 13;  // combination field width
    const int t = 50;   // trailing significand width

    bool sign = ushr_64_64(bid64, 63) != 0;
    int combination = (int)(ushr_64_64(bid64, t) & 0x1FFF);
    int64_t coeffT = bid64 & ((INT64_C(1) << t) - 1); // lower 50 bits of T

    int top2 = combination >> (w5 - 2);
    int top4 = combination >> (w5 - 4);
    int top5 = combination >> (w5 - 5);

    int64_t coeffPrefix;
    int qExp;

    if (top2 != 0x3) {
        // Case A: biased exponent in top 10 bits of G, coefficient prefix in
        // the low 3 bits of G.
        int biasedExponentE = combination >> 3;
        qExp = biasedExponentE - bias;
        coeffPrefix = (int64_t)(combination & 0x07);
    } else if (top4 != 0xF) {
        // Case B: biased exponent in middle 10 bits of G, coefficient prefix
        // = 8 + low bit of G (IEEE 754-2019 Section 3.5.2 c) 2) ii)).
        int biasedExponentE = (combination >> 1) & ((1 << 10) - 1);
        qExp = biasedExponentE - bias;
        coeffPrefix = 8 + (int64_t)(combination & 1);
    } else if (top5 == 0x1E) {
        return d128_infinity(sign); // Infinity: lower bits ignored.
    } else {
        verify("", top5 == 0x1F);
        // NaN: T is the 50-bit payload; payloads exceeding 10^15 - 1 are
        // canonicalized to zero.
        bool isSignaling = ((combination >> (w5 - 6)) & 1) != 0;
        int64_t payloadCanon;
        if (ucmp_int_64x64(coeffT, PAYLOAD64_MAX) > 0) {
            payloadCanon = 0;
        } else {
            payloadCanon = coeffT;
        }
        return d128_nan_64x64(sign, isSignaling, payloadCanon, 0);
    }

    // Finite: coefficient = prefix (bits 53..50) | T; fits one word, upper word 0.
    int64_t coeff = (int64_t)((uint64_t)coeffPrefix << t) | coeffT;

    // Non-canonical finite coefficient (> 10^16 - 1) is treated as zero.
    if (coeff == 0 || ucmp_int_64x64(coeff, COEFF64_MAX) > 0) {
        return d128_zero(sign, qExp);
    }
    return decimalFNZ_64x64(sign, qExp, coeff, 0);
}

// Decode a `D128` from a 64-bit BID-encoded decimal64 value, its bit pattern
// taken as one 64-bit word, mirroring the seam of `d128_from_bid128`.
D128 d128_from_bid64(int64_t bid64) {
    return bid64Decode(bid64);
}
