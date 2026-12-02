// SPDX-License-Identifier: MIT
#include "U256Sqrt.h"

#include <math.h> // sqrt

#include "MulPow10.h"   // mulPow10_256_128
#include "U128Arith.h"  // isZero_bool_128
#include "U256.h"       // cmp_int_256x256
#include "U256AddSub.h" // add/sub_256_256x256
#include "U256Div.h"    // u256DivRem128
#include "U256Double.h" // u128FromDouble, u256ToFloorDouble
#include "U256Mul.h"    // mul_256_256x256
#include "U256.h"
#include "Verify.h"

// MARK: - U256 spellings

static U256 sqrU(U256 x);
static U256 addU(U256 x, U256 y);
static U256 subU(U256 x, U256 y);
static U256 shr1U(U256 x);
static int cmpU(U256 a, U256 b);
static U256 u256_zero(void);
static U256 u256_one(void);
static U256 divU(U256 R, U256 x);

SqrtFloor sqrtFloorScaled(U128 coeff, int qExp, int digitLen) {
    int scaleUp = 76 - digitLen;
    if (((scaleUp - qExp) & 1) != 0) {
        scaleUp -= 1; // keep (scaleUp - qExp) even
    }
    U256 R = mulPow10_256_128(coeff.dw0, coeff.dw1, scaleUp);

    U256 s = isqrtFloor(R);              // exact: s^2 <= R < (s+1)^2
    U256 rem = subU(R, sqrU(s));         // exact remainder, 0 <= rem <= 2s

    // rem == 0 -> exact; rem <= s -> below half; else above half. A HALF tie is
    // impossible (rem is an integer, the half-point is at s+1/4).
    Residue residue;
    if (cmpU(rem, u256_zero()) == 0) {
        residue = RESIDUE_EXACT;
    } else if (cmpU(rem, s) <= 0) {
        residue = RESIDUE_LT_HALF;
    } else {
        residue = RESIDUE_GT_HALF;
    }

    int resultQExp = (qExp - scaleUp) >> 1; // (qExp - scaleUp) even -> exact
    SqrtFloor f = {.resultQExp = resultQExp, .s = s, .residue = residue};
    return f;
}

U256 isqrtFloor(U256 r) {
    // Double-seeded integer Newton; the unconditional first step makes x an
    // overestimate, then it descends, with a bidirectional +-1 pin for exactness.
    U128 seedLo = u128FromDouble(sqrt(u256ToFloorDouble(r)));
    U256 seed = {.dw0 = seedLo.dw0, .dw1 = seedLo.dw1, .dw2 = 0, .dw3 = 0};
    U256 one = u256_one();
    U256 x = (cmpU(seed, one) < 0) ? one : seed;
    x = shr1U(addU(x, divU(r, x))); // now x >= floor(sqrt(R))
    while (1) {
        U256 y = shr1U(addU(x, divU(r, x)));
        if (cmpU(y, x) >= 0) {
            break;
        }
        x = y;
    }
    while (cmpU(sqrU(x), r) > 0) {
        x = subU(x, one);
    }
    while (cmpU(sqrU(addU(x, one)), r) <= 0) {
        x = addU(x, one);
    }
    return x;
}

static U256 sqrU(U256 x) {
    return mul_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, x.dw0, x.dw1, x.dw2, x.dw3);
}
static U256 addU(U256 x, U256 y) {
    return add_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3);
}
static U256 subU(U256 x, U256 y) {
    return sub_256_256x256(x.dw0, x.dw1, x.dw2, x.dw3, y.dw0, y.dw1, y.dw2, y.dw3);
}
static U256 shr1U(U256 x) {
    return shr1_256_256(x.dw0, x.dw1, x.dw2, x.dw3);
}
static int cmpU(U256 a, U256 b) {
    return cmp_int_256x256(a.dw0, a.dw1, a.dw2, a.dw3, b.dw0, b.dw1, b.dw2, b.dw3);
}
static U256 u256_zero(void) {
    U256 z = {0, 0, 0, 0};
    return z;
}
static U256 u256_one(void) {
    U256 o = {.dw0 = 1, .dw1 = 0, .dw2 = 0, .dw3 = 0};
    return o;
}

// `R / x` where `x = floor(sqrtR)` is <=38 digits < 2^127 -- it always fits U128, so
// this takes the 256/128 path instead of general 256/256 Knuth. The seed
// widens a U128 (hi==0) and every iterate stays ~= sqrtR, so the invariant holds.
static U256 divU(U256 R, U256 x) {
    verify("", isZero_bool_128(x.dw2, x.dw3));
    U128 lo = {.dw0 = x.dw0, .dw1 = x.dw1};
    Quot256Rem128 qr = u256DivRem128(R, lo);
    U256 q = {.dw0 = qr.quotDw0, .dw1 = qr.quotDw1, .dw2 = qr.quotDw2, .dw3 = qr.quotDw3};
    return q;
}
