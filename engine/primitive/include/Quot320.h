// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_PRIMITIVE_QUOT320_H
#define DECIMAL128C_PRIMITIVE_QUOT320_H

// The 320-bit quotient aggregates of the D48 domain, stored as dword limbs
// (PrimitiveLayer.md D23) and returned by value (CrossPlatformArchitecture.md Section
// 5). Quot320Residue: a 320-bit quotient with the residue of the discarded digits, for
// the divPow10_q320res_* family. Quot320Rem160: the quotient and remainder (below the
// <= 160-bit divisor) of divRem_320_160_mg.

#include <stdint.h>

#include "Compiler.h" // PRIM_ALWAYS_INLINE
#include "Residue.h"
#include "U320.h"

// Result aggregate for the D48 divPow10 family (divPow10_q320res_*): a 320-bit
// quotient with the Residue of the discarded digits. Dword fields, role-major,
// ascending (D23), as Swift's Quot320Residue. Returned by value.
typedef struct {
    int64_t quotDw0;
    int64_t quotDw1;
    int64_t quotDw2;
    int64_t quotDw3;
    int64_t quotDw4;
    Residue residue;
} Quot320Residue;

PRIM_ALWAYS_INLINE Quot320Residue quot320Residue_make(U320 quot, Residue residue) {
    Quot320Residue r = {.quotDw0 = quot.dw0, .quotDw1 = quot.dw1, .quotDw2 = quot.dw2,
                        .quotDw3 = quot.dw3, .quotDw4 = quot.dw4, .residue = residue};
    return r;
}

// The quotient as a U320 (Swift: .quot).
PRIM_ALWAYS_INLINE U320 quot320Residue_quot(Quot320Residue q) {
    U320 r = {.dw0 = q.quotDw0, .dw1 = q.quotDw1, .dw2 = q.quotDw2, .dw3 = q.quotDw3, .dw4 = q.quotDw4};
    return r;
}

// Result aggregate for divRem_320_160_mg: a 320-bit quotient and a remainder
// below the (<= 160-bit) divisor. Dword fields, role-major, ascending (D23), as
// Swift's Quot320Rem160. Returned by value.
typedef struct {
    int64_t quotDw0;
    int64_t quotDw1;
    int64_t quotDw2;
    int64_t quotDw3;
    int64_t quotDw4;
    int64_t remDw0;
    int64_t remDw1;
    int64_t remDw2;
} Quot320Rem160;

PRIM_ALWAYS_INLINE Quot320Rem160 quot320Rem160_make(U320 quot, U192 rem) {
    Quot320Rem160 r = {.quotDw0 = quot.dw0, .quotDw1 = quot.dw1, .quotDw2 = quot.dw2, .quotDw3 = quot.dw3,
                       .quotDw4 = quot.dw4, .remDw0 = rem.dw0, .remDw1 = rem.dw1, .remDw2 = rem.dw2};
    return r;
}

// The quotient as a U320 (Swift: .quot).
PRIM_ALWAYS_INLINE U320 quot320Rem160_quot(Quot320Rem160 q) {
    U320 r = {.dw0 = q.quotDw0, .dw1 = q.quotDw1, .dw2 = q.quotDw2, .dw3 = q.quotDw3, .dw4 = q.quotDw4};
    return r;
}

// The remainder as a U192 (Swift: .rem).
PRIM_ALWAYS_INLINE U192 quot320Rem160_rem(Quot320Rem160 q) {
    U192 r = {.dw0 = q.remDw0, .dw1 = q.remDw1, .dw2 = q.remDw2};
    return r;
}

#endif
