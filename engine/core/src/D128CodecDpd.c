// SPDX-License-Identifier: MIT
#include "D128CodecDpd.h"

#include "U128DivRem.h" // divRem_q128r64_128x64, Quot128Rem64

static const int64_t EIGHTEEN_NINES = INT64_C(999999999999999999);  // 10^18 - 1
static const int64_t TEN_POW_15_U64 = INT64_C(1000000000000000);
static const int64_t TEN_POW_18_U64 = INT64_C(1000000000000000000);

// MARK: - Declet codec (Cowlishaw's tables, branchless)

static int encodeSignAndGCombinationFieldDpd128(D128 d, int mostSigBcd4);
static int64_t binFromDecletsUpTo7(int64_t declets7);
static int64_t declets6FromBin(int64_t bin);

D128 dpd128Decode(int64_t dpdHi, int64_t dpdLo) {
    const int bias = 6176;
    const int w = 12;   // exponent continuation width for decimal128
    const int w5 = 17;  // total combination field width
    const int t = 110;  // trailing field width

    bool sign = ushr_64_64(dpdHi, 63) != 0;
    int combination = (int)(ushr_64_64(dpdHi, t - 64) & 0x1FFFF);
    int expContinuation = combination & 0x0FFF; // G5..G16

    int64_t d0;
    int qExp;
    bool isNaN = false;

    int top2 = combination >> (w5 - 2);
    int top4 = combination >> (w5 - 4);
    int top5 = combination >> (w5 - 5);

    if (top2 != 0x3) {
        // Case A: leading digit 0..7.
        int expMSB = top2;
        int biasedExponent = (expMSB << w) | expContinuation;
        qExp = biasedExponent - bias;
        d0 = (int64_t)((combination >> w) & 0x7); // d0 = G2 G3 G4
    } else if (top4 != 0xF) {
        // Case B: leading digit 8 or 9.
        int expMSB = (combination >> (w5 - 4)) & 0x3;
        int biasedExponent = (expMSB << w) | expContinuation;
        qExp = biasedExponent - bias;
        d0 = 8 + (int64_t)((combination >> w) & 0x1); // d0 = 8 + G4
    } else if (top5 == 0x1E) {
        return d128_infinity(sign);
    } else {
        verify("", top5 == 0x1F);
        isNaN = true;
        d0 = 0;
        qExp = 0;
    }

    // Hi 6 declets: d0 prepended above 5 declets' worth of declet data; the low
    // 6 declets live entirely in dpdLo.
    int64_t decletsHi6 =
        (int64_t)((uint64_t)d0 << 50)
        | (int64_t)((uint64_t)(dpdHi & INT64_C(0x3FFFFFFFFFFF)) << 4)
        | ushr_64_64(dpdLo, 60);
    int64_t decletsLo6 = dpdLo & INT64_C(0x0FFFFFFFFFFFFFFF); // 60 bits

    int64_t binHi = binFromDecletsUpTo7(decletsHi6);
    int64_t binLo = binFromDecletsUpTo7(decletsLo6);

    // coeff = binHi * 10^18 + binLo. binHi < 10^16 < 2^54, so the total stays
    // below 10^34 < 2^113.
    int64_t coeffLo;
    int64_t coeffHi;
    if (binHi == 0) {
        coeffLo = binLo;
        coeffHi = 0;
    } else {
        U128 prodHi = mul_128_64x64(binHi, TEN_POW_18_U64);
        U128 sum = add_128_128x128(prodHi.dw0, prodHi.dw1, binLo, 0);
        coeffLo = sum.dw0;
        coeffHi = sum.dw1;
    }

    if (isNaN) {
        bool isSignaling = ((combination >> (w5 - 6)) & 1) != 0;
        return d128_nan_64x64(sign, isSignaling, coeffLo, coeffHi);
    }

    // Finite. A zero coefficient preserves the cohort exponent.
    if (isZero_bool_128(coeffLo, coeffHi)) {
        return d128_zero(sign, qExp);
    }
    return decimalFNZ_64x64(sign, qExp, coeffLo, coeffHi);
}

U128 dpd128Encode(D128 d) {
    // Source coefficient: finite -> raw binary coefficient; NaN -> raw payload;
    // Inf -> 0. One finite-style declet split then handles all three.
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
    verify("", isLt_pow10_34_bool_128(coeff.dw0, coeff.dw1));

    int dlen = digitLen_int_128(coeff.dw0, coeff.dw1);
    verify("", dlen <= 34);

    int mostSigBcd4 = 0;
    int64_t declets5Hi = 0;
    int64_t binLo;

    if (dlen > 18) {
        // Peel off the low 18 digits into binLo.
        Quot128Rem64 qr = divRem_q128r64_128x64(coeff.dw0, coeff.dw1, TEN_POW_18_U64);
        binLo = qr.remDw0;
        verify("", qr.quotDw1 == 0);
        int64_t binHi = qr.quotDw0;
        // qHi holds the upper (dlen - 18) digits, at most 16; if >= 16 digits
        // peel the top digit into mostSigBcd4.
        if (ucmp_int_64x64(binHi, TEN_POW_15_U64) >= 0) {
            int64_t tq = udiv_64_64x64(binHi, TEN_POW_15_U64);
            binHi = binHi - (tq * TEN_POW_15_U64);
            mostSigBcd4 = (int)tq;
            verify("", mostSigBcd4 >= 0 && mostSigBcd4 <= 9);
        }
        verify("", ucmp_int_64x64(binHi, TEN_POW_15_U64) < 0);
        declets5Hi = declets6FromBin(binHi);
    } else {
        // <= 18 digits -- entire coefficient fits in the low 64 bits.
        verify("", coeff.dw1 == 0);
        binLo = coeff.dw0;
    }

    int64_t declets6Lo = declets6FromBin(binLo);
    int signCombo = encodeSignAndGCombinationFieldDpd128(d, mostSigBcd4);
    // declets5Hi is 50 bits: its low 4 bits land at the top of dpdLo (the
    // << 60 keeps only those 4 via the 64-bit wrap), the high 46 in dpdHi.
    int64_t dpdLo = (int64_t)((uint64_t)declets5Hi << 60) | declets6Lo;
    int64_t dpdHi = (int64_t)((uint64_t)(uint32_t)signCombo << 46) | ushr_64_64(declets5Hi, 4);
    return fromLoHi_128_64x64(dpdLo, dpdHi);
}

// Encodes the sign bit and 17-bit G (combination) field for a DPD-128 value.
//
// The combination field encodes the sign, exponent MSBs, and most significant
// digit according to the IEEE 754-2019 DPD rules:
// - Case A (digit 0-7): `0ee ddd` or `10e eee` -- exponent MSBs in G0-G1, digit in G2-G4
// - Case B (digit 8-9): `110e ed` or `111e ed` -- exponent MSBs in G2-G3, digit low bit in G4
// - Infinity: G0-G4 = `11110`
// - NaN: G0-G4 = `11111`, G5 = signaling flag
//
// Returns an 18-bit value: bit 17 is the sign, bits 16-0 are the G field.
static int encodeSignAndGCombinationFieldDpd128(D128 d, int mostSigBcd4) {
    int sBit = d128_signBit(d);
    int gField;

    if (d128_isFIN(d)) {
        // Both zero and finite-non-zero take the same encoding path.
        verify("", mostSigBcd4 >= 0 && mostSigBcd4 <= 9);
        int biasedQExp = d128_qExp(d) + 6176;
        int expMSB = (biasedQExp >> 12) & 0x3;
        int expLSB = biasedQExp & 0x0FFF;

        int gPrefix;
        if (mostSigBcd4 <= 7) {
            gPrefix = (expMSB << 3) | (mostSigBcd4 & 0x7); // Case A: 0xxxx or 10xxx
        } else {
            gPrefix = 0x18 | (expMSB << 1) | (mostSigBcd4 & 0x1); // Case B: 110xx or 1110x
        }
        gField = (gPrefix << 12) | expLSB;
    } else if (d128_isINF(d)) {
        gField = 0x1E << 12; // G0-G4 = 11110
    } else {
        verify("", d128_isNAN(d));
        int isSignaling = (d128_isSNAN(d)) ? 1 : 0;
        gField = (0x1F << 12) | (isSignaling << 11); // G0-G4 = 11111, G5 = signaling
    }
    return (sBit << 17) | gField;
}

// Decodes up to 7 DPD declets packed into an `int64_t` into a binary integer.
//
// Declets are packed 10 bits each from least significant to most significant.
// The topmost declet may use fewer than 10 bits (at most 4), corresponding to
// the leading digit of a 34-digit decimal128 coefficient (0-9).
static int64_t binFromDecletsUpTo7(int64_t declets7) {
    int64_t bin = 0;
    int64_t decletsT = declets7;
    int64_t multiplier = 1;
    while (decletsT != 0) {
        int64_t declet = decletsT & 0x3FF;
        int64_t bin1 = dpdDecodeDeclet(declet);
        bin = bin + (bin1 * multiplier);
        multiplier = multiplier * 1000;
        decletsT = ushr_64_64(decletsT, 10);
    }
    return bin;
}

// Encodes a binary integer into 6 DPD declets.
//
// Repeatedly extracts the least significant 3 decimal digits via a
// magic-constant reciprocal multiply, encodes each as a 10-bit DPD declet,
// and packs them from least significant to most significant.
//
// - parameter bin: 0..999_999_999_999_999_999 (at most 18 decimal digits).
// - returns: 60-bit value: 6 packed DPD declets, 10 bits each, LSB-first.
static int64_t declets6FromBin(int64_t bin) {
    verify("", ucmp_int_64x64(bin, EIGHTEEN_NINES) <= 0);
    int64_t t = bin;
    int64_t declets6 = 0;
    int shift = 0;
    while (t != 0) {
        // q = t / 1000 via magic-constant reciprocal multiply (exact for t < 2^60).
        int64_t q = ushr_64_64(umulHi_64_64x64(t, INT64_C(0x020C49BA5E353F7D)), 3);
        int64_t r = t - (q * 1000);
        int64_t declet = dpdEncodeDeclet(r);
        declets6 |= (int64_t)((uint64_t)declet << shift);
        shift += 10;
        t = q;
    }
    return declets6;
}

// Decode a 10-bit IEEE-754 DPD declet (bits 9..0) into 0..999.
// Mapping: bit9..bit0 -> p q r s t u v w x y
// Equations: Cowlishaw's dpd2bcd (handles canonical and non-canonical forms).
int64_t dpdDecodeDeclet(int64_t declet) {
    verify("", ucmp_int_64x64(declet, 1023) <= 0);

    if (declet == 0) { return 0; }

    int64_t p = ushr_64_64(declet, 9) & 1;
    int64_t q = ushr_64_64(declet, 8) & 1;
    int64_t r = ushr_64_64(declet, 7) & 1;
    int64_t s = ushr_64_64(declet, 6) & 1;
    int64_t t = ushr_64_64(declet, 5) & 1;
    int64_t u = ushr_64_64(declet, 4) & 1;
    int64_t v = ushr_64_64(declet, 3) & 1;
    int64_t w = ushr_64_64(declet, 2) & 1;
    int64_t x = ushr_64_64(declet, 1) & 1;
    int64_t y = declet & 1;

    int64_t ns = s ^ 1;
    int64_t nx = x ^ 1;
    int64_t nv = v ^ 1;
    int64_t nw = w ^ 1;
    int64_t nt = t ^ 1;

    int64_t a = (v & w) & (ns | t | nx);
    int64_t b = p & (nv | nw | (s & (t ^ 1) & x));
    int64_t c = q & (nv | nw | (s & (t ^ 1) & x));
    int64_t d = r;

    int64_t e = v & ((nw & x) | ((t ^ 1) & x) | (s & x));
    int64_t f = (s & (nv | nx)) | (p & ns & t & v & w & x);
    int64_t g = (t & (nv | nx)) | (q & ns & t & w);
    int64_t h = u;

    int64_t i = v & ((nw & nx) | (w & x & (s | t)));
    int64_t j =
        (nv & w)
        | (s & v & nw & x)
        | (p & w & (nx | (ns & (t ^ 1))));
    int64_t k = (nv & x) | (t & nw & x) | (q & v & w & (nx | (ns & nt)));
    int64_t m = y;

    int64_t d2 = (a << 3) | (b << 2) | (c << 1) | d;
    int64_t d1 = (e << 3) | (f << 2) | (g << 1) | h;
    int64_t d0 = (i << 3) | (j << 2) | (k << 1) | m;

    verify("", d2 <= 9);
    verify("", d1 <= 9);
    verify("", d0 <= 9);

    return d2 * 100 + d1 * 10 + d0;
}

// Encode 0..999 into a 10-bit IEEE-754 DPD declet.
int64_t dpdEncodeDeclet(int64_t n) {
    verify("", ucmp_int_64x64(n, 999) <= 0);

    if (n == 0) { return 0; }

    int64_t q10 = ushr_64_64(n * 205, 11);  // n / 10
    int64_t q100 = ushr_64_64(n * 41, 12);   // n / 100

    int64_t d2 = q100;
    int64_t d1 = q10 - (q100 * 10);
    int64_t d0 = n - (q10 * 10);

    int64_t a = ushr_64_64(d2, 3) & 1;
    int64_t b = ushr_64_64(d2, 2) & 1;
    int64_t c = ushr_64_64(d2, 1) & 1;
    int64_t d = d2 & 1;

    int64_t e = ushr_64_64(d1, 3) & 1;
    int64_t f = ushr_64_64(d1, 2) & 1;
    int64_t g = ushr_64_64(d1, 1) & 1;
    int64_t h = d1 & 1;

    int64_t i = ushr_64_64(d0, 3) & 1;
    int64_t j = ushr_64_64(d0, 2) & 1;
    int64_t k = ushr_64_64(d0, 1) & 1;
    int64_t m = d0 & 1;

    int64_t na = a ^ 1;
    int64_t ne = e ^ 1;
    int64_t ni = i ^ 1;

    int64_t p = b | ((a & j) | ((a & f) & i));
    int64_t q = c | ((a & k) | ((a & g) & i));
    int64_t r = d;
    int64_t s = (f & (na | ni)) | ((na & (e & j)) | (e & i));
    int64_t t = g | ((na & (e & k)) | (a & i));
    int64_t u = h;
    int64_t v = a | (e | i);
    int64_t w = a | ((e & i) | (ne & j));
    int64_t x = e | ((a & i) | (na & k));
    int64_t y = m;

    return (p << 9) | (q << 8) | (r << 7) | (s << 6)
        | (t << 5) | (u << 4) | (v << 3) | (w << 2)
        | (x << 1) | y;
}

// MARK: - D128 convenience surface

D128 d128_from_dpd128(U128 dpd) {
    return dpd128Decode(dpd.dw1, dpd.dw0);
}

U128 d128_to_dpd128(D128 x) {
    return dpd128Encode(x);
}

// MARK: - Decimal64 (DPD) decode

// Decodes a `D128` from a 64-bit DPD-encoded decimal64 value (IEEE 754-2019
// Section 3.5.2). Every decimal64 value is a strict subset of decimal128, so this decode
// is exact and lossless -- there is no rounding, no context, and no signaling. The
// 16-digit coefficient (< 2^54) and 15-digit NaN payload each fit in a single
// 64-bit word, so unlike `dpd128Decode` this is entirely single-word.
//
// The 50-bit trailing significand T holds 5 DPD declets (the low 15 digits); the
// most significant digit d0 (0..9) comes from the combination field G. Declet
// decoding is shared with `dpd128Decode` via `binFromDecletsUpTo7` /
// `dpdDecodeDeclet`.
//
// The combination field decodes exactly as for decimal128, only narrower:
// - G0-G1 != 11: Case A, leading significand digit 0-7
// - G0-G3 != 1111: Case B, leading significand digit 8-9
// - G0-G4 == 11110: Infinity
// - G0-G4 == 11111: NaN (G5 indicates signaling)
//
// Non-canonical finite coefficients and NaN payloads cannot arise from DPD (every
// declet decodes to 0..999), so d0 + 5 declets tops out at exactly 10^16 - 1;
// canonicalization is handled by the D128 factories.
D128 dpd64Decode(int64_t dpd64) {
    // IEEE 754-2019 Table 3.6 Decimal64 interchange-format parameters.
    const int bias = 398;
    const int w = 8;    // exponent continuation width
    const int w5 = 13;  // combination field width
    const int t = 50;   // trailing significand width (5 declets)

    bool sign = ushr_64_64(dpd64, 63) != 0;
    int combination = (int)(ushr_64_64(dpd64, t) & 0x1FFF);
    int64_t coeffT = dpd64 & ((INT64_C(1) << t) - 1); // low 50 bits: 5 declets
    int expContinuation = combination & 0xFF;         // G5..G12 (8 bits)

    int64_t d0;
    int qExp;
    bool isNaN = false;

    int top2 = combination >> (w5 - 2);
    int top4 = combination >> (w5 - 4);
    int top5 = combination >> (w5 - 5);

    if (top2 != 0x3) {
        // Case A: leading digit 0..7.
        int expMSB = top2;
        int biasedExponent = (expMSB << w) | expContinuation;
        qExp = biasedExponent - bias;
        d0 = (int64_t)((combination >> w) & 0x7); // d0 = G2 G3 G4
    } else if (top4 != 0xF) {
        // Case B: leading digit 8 or 9.
        int expMSB = (combination >> (w5 - 4)) & 0x3;
        int biasedExponent = (expMSB << w) | expContinuation;
        qExp = biasedExponent - bias;
        d0 = 8 + (int64_t)((combination >> w) & 0x1); // d0 = 8 + G4
    } else if (top5 == 0x1E) {
        return d128_infinity(sign); // Infinity: lower bits ignored.
    } else {
        verify("", top5 == 0x1F);
        isNaN = true;
        d0 = 0;
        qExp = 0;
    }

    // Fold d0 into the 6th declet slot (multiplier 10^15): a single digit 0..9
    // decodes to itself, so binFromDecletsUpTo7 prepends d0 above the 5 trailing
    // declets -- the same trick dpd128Decode uses for its leading digit. For a
    // NaN, d0 = 0 and coeffT alone is the raw payload.
    int64_t coeff = binFromDecletsUpTo7((int64_t)((uint64_t)d0 << 50) | coeffT);

    if (isNaN) {
        bool isSignaling = ((combination >> (w5 - 6)) & 1) != 0; // bit 7 = G5
        return d128_nan_64x64(sign, isSignaling, coeff, 0);
    }

    // Finite. A zero coefficient preserves the cohort exponent.
    if (coeff == 0) {
        return d128_zero(sign, qExp);
    }
    return decimalFNZ_64x64(sign, qExp, coeff, 0);
}

// Decode a `D128` from a 64-bit DPD-encoded decimal64 value, its bit pattern
// taken as one 64-bit word, mirroring the seam of `d128_from_bid64`.
D128 d128_from_dpd64(int64_t dpd64) {
    return dpd64Decode(dpd64);
}
