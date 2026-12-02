// SPDX-License-Identifier: MIT
#include "DivPow10RecipMul320.h"

#include <stdbool.h>

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "DivPow10RecipMul320Tables.h" // RMP10_320_M / RMP10_320_S, RMP10_320_BCE
#include "Residue.h"
#include "U320.h"
#include "U320Mul.h"   // mulWide_640_320x320
#include "U320Pow10.h" // cmp_int_320_pow10
#include "Verify.h"

// 320-bit-dividend recipmul divPow10 kernel for the D48 domain: the 256-bit kernel
// (D47) one tier up. Strip k-1 low bits (the 2^(k-1) factor of 10^k), multiply by the
// 5^k reciprocal M = ceil(2^S / 5^k) (<= 320 bits, five dwords) with the 5x5 comba,
// take P >> S = 2q + roundBit, and classify the residue from the product bits.
// Contract: 1 <= k <= 96, x < 10^96 (every D48 intermediate). The tables are in
// DivPow10RecipMul320Tables (generated).
//
// In C: the product's backend split lives in mulWide_640_320x320; everything here is
// limb code.

PRIM_ALWAYS_INLINE Quot320Residue recipmul320(U320 x, int k);

Quot320Residue divPow10_q320res_320_recipmul(U320 x, int k) { return recipmul320(x, k); }

Quot320Residue divPow10_q320res_320_recipmul_48(U320 x) { return recipmul320(x, 48); }

Quot320Residue divPow10_q320res_320_recipmul_47(U320 x) { return recipmul320(x, 47); }

Quot320Residue divPow10_q320res_320_recipmul_1(U320 x) { return recipmul320(x, 1); }

PRIM_ALWAYS_INLINE Quot320Residue recipmul320(U320 x, int k) {
    verify("", (k >= 1) && (k <= 96));
    verify("x >= 10^96", cmp_int_320_pow10(x, 96) < 0);
    int kk = k & RMP10_320_BCE;
    int b = kk * 5;
    U320 m = {.dw0 = RMP10_320_M[b], .dw1 = RMP10_320_M[b + 1], .dw2 = RMP10_320_M[b + 2],
              .dw3 = RMP10_320_M[b + 3], .dw4 = RMP10_320_M[b + 4]};
    int s = RMP10_320_S[kk];
    verify("", (s >= 322) && (s <= 447)); // gen_recipmul320: S - 320 in 2..127

    // Strip k-1 low bits (the 2^(k-1) factor of 10^k); track them as sticky.
    U320 a = shr_320_320(x, k - 1);
    bool stickyAlfa = lowBitsNonZero_320(x, k - 1);

    // P = A * M (640-bit), P >> S = pHi >> (S - 320) = 2q + roundBit: q is pHi
    // shifted one bit further, and the round bit is bit S - 320 of pHi (S - 320
    // is 2..127, so it is in limb 0 or 1).
    U640 p = mulWide_640_320x320(a, m);
    int sh = s - 320;
    U320 q = shr_320_320(p.hi, sh + 1);
    uint64_t roundLimb = (sh < 64) ? (uint64_t)p.hi.dw0 : (uint64_t)p.hi.dw1;
    bool roundBit = ((roundLimb >> (sh & 63)) & 1) != 0;

    // stickyBeta = (P mod 2^S) >= M, without a 640-bit compare: high fraction
    // bits (pHi mod 2^(S-320)) nonzero -> >= 2^320 > M; else compare pLo with M.
    bool stickyBeta = lowBitsNonZero_320(p.hi, sh) || !isLt_bool_320x320(p.lo, m);
    bool sticky = stickyAlfa || stickyBeta;

    Residue residue;
    if (roundBit && sticky) {
        residue = RESIDUE_GT_HALF;
    } else if (roundBit) {
        residue = RESIDUE_HALF;
    } else if (sticky) {
        residue = RESIDUE_LT_HALF;
    } else {
        residue = RESIDUE_EXACT;
    }
    return quot320Residue_make(q, residue);
}

Quot320Residue divPow10_q320res(U320 x, int k) {
    if (k == 0) { return quot320Residue_make(x, RESIDUE_EXACT); }
    return divPow10_q320res_320_recipmul(x, k);
}

Quot320Residue divPow10_checked_q320res(U320 x, int k) {
    verify("", k >= 0);
    if (k <= 96) { return divPow10_q320res(x, k); }
    return quot320Residue_make(u320_fromDw0(0), isZero_bool_320(x) ? RESIDUE_EXACT : RESIDUE_LT_HALF);
}
