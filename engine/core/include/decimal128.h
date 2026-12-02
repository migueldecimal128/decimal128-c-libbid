// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_DECIMAL128_H
#define DECIMAL128C_DECIMAL128_H

// decimal128.h -- the public umbrella header for the decimal128-c library.
//
// Include THIS header and link the `core` target; everything a consumer needs
// is reachable through it. The granular `D128*.h` headers are the engine's
// internal compilation units -- including them directly is unsupported and
// their contents may change without notice.
//
//   #include "decimal128.h"
//
//   Flags   flags = flags_make();
//   Context ctx   = context_ieee754(&flags);
//   D128 a, b;
//   d128_parse("1.5", &a);
//   d128_parse("0.25", &b);
//   D128 sum = d128_add_ctx(a, b, &ctx);     // 1.75, flags accumulate in `flags`
//   char buf[64];
//   d128_format(sum, FORMAT_AUTO, buf);      // "1.75"
//
// Unlike the Swift/Kotlin/Java/Rust ports, decimal128-c needs no class-shaped
// wrapper: the Core was designed to a C-idiomatic seam (value structs, Int
// codes, bool + out-param returns, no exceptions), so the public API is just
// these free `d128_*` functions over the `D128` value struct. This header's job
// is purely curation -- one include, one documented public surface.
//
// THE PUBLIC / INTERNAL CONTRACT
//   Public:   the `d128_*` functions, the `D128` value struct, the boundary
//             code enums (ROUND_*, EXC754_*, CMP754_*, CLASS_*, FORMAT_*), and
//             the Context / Flags facade -- all re-exported below.
//   Internal: the D48 intermediate type, the division engines (DivBarrett /
//             U256DivMG / DivPow10 / U256Div), Finalize, the *Constants tables,
//             IntegerParsePrint, and the helper functions that ride along in
//             the headers below (e.g. cmpMagFnzFnz, bid128Encode, d48_padeEval,
//             *Impl bodies). These are not part of the stable API; do not rely
//             on them even though some are visible through the includes.
//
// MODIFIER-AS-RECEIVER EQUIVALENCE (HLL wrappers)
//   The Swift/Kotlin/Java/Rust wrappers host the rounding/context forms of
//   arithmetic ON the Rounding / DecimalContext types as the receiver, e.g.
//   `ctx.add(a, b)` or `Rounding.towardZero.divide(a, b)`. decimal128-c does not
//   yet host a wrapper class — a C wrapper layer is PLANNED but not yet
//   implemented. Until it lands, those forms are the trailing-modifier free
//   functions here, which ARE the canonical flattened form (operands first,
//   modifier last) that every HLL `ctx.add(a, b)` compiles down to, and that the
//   planned C wrapper will build on. The mapping (WrapperLayer.md Section 11.5):
//
//     ctx.add(a, b)            ==  d128_add_ctx(a, b, &ctx)        // Context *ctx
//     rnd.divide(a, b)         ==  d128_divide_rnd(a, b, rnd)      // Round  rnd
//     ctx.fma(a, b, c)         ==  d128_fma_ctx(a, b, c, &ctx)     // a*b + c
//     ctx.convertToInteger(x)  ==  d128_toInt64<Dir>(x, &ctx)      // Dir in the name,
//                                                                   // ctx is the flags sink
//
//   These free functions were already the flattened form and needed no changes
//   for the modifier-as-receiver redesign; the planned C wrapper will build on
//   them, not replace them. This note records the equivalence.
//
// Codes are plain ints (C `enum` == `int`); their values are load-bearing and
// mirror the other ports' rawValues (CrossPlatformArchitecture.md Section 6.4).

// --- The value type, classification, factories, well-known constants ---------
// D128 (two int64 limbs), sign/exponent/coefficient accessors, the is* family
// (isNaN/isFinite/isZero/...), the IEEE class codes (CLASS_*) and d128_ieeeClass,
// the non-finite/finite factories, and the canonical constants
// D128_QNAN0 / D128_SNAN0 / D128_POS_INFINITY / D128_NEG_INFINITY.
#include "D128.h"

// --- Rounding, exceptions, flags, context ------------------------------------
#include "Round.h"          // Round + ROUND_* (the five IEEE directions)
#include "Exception754.h"   // Exception754 + EXC754_* (the five exception bits)
#include "Flags.h"          // Flags: caller-owned, accumulating exception sink
#include "Context.h"        // Context: rounding + shared Flags sink (the _ctx seam)
#include "Comparison754.h"  // Comparison754 + CMP754_* (LT/EQ/GT/UNORDERED)

// --- Parsing -----------------------------------------------------------------
// bool d128_parse(s, &out) and its _ctx / _ctxnull / OrNaN siblings.
#include "D128Parse.h"

// --- Arithmetic --------------------------------------------------------------
// Each op comes in four rungs: bare _tte (ties-to-even, quiet), _rnd (explicit
// rounding), _ctx (rounding + flags via Context), and the _rnd_ctxnull body.
#include "D128ArithAdd.h"    // add
#include "D128ArithSub.h"    // subtract
#include "D128ArithMul.h"    // multiply / square
#include "D128ArithDiv.h"    // divide / divideInteger / remainderTrunc / remainderNear
#include "D128ArithFma.h"    // fused multiply-add

// --- Comparison and ordering -------------------------------------------------
#include "D128ArithCompare.h" // tri-state compare + the 22 IEEE predicates (quiet/signaling)
#include "D128TotalOrder.h"   // IEEE 754 Section 5.10 totalOrder / totalOrderMag

// --- Selection ---------------------------------------------------------------
#include "D128MinMax.h"       // minimum/maximum {Number,Magnitude} variants
#include "D128CtxMinMax.h"    // their _ctx forms

// --- Exponent, quantum, and integral operations ------------------------------
#include "D128NextUpDown.h"       // nextUp / nextDown
#include "D128ToIntegral.h"       // roundToIntegral* + convertToInteger64
#include "D128StripTrailingZeros.h"
#include "D128LogBScaleB.h"       // logB / scaleB / quantize / sameQuantum / quantum

// --- Sign manipulation (never signals) ---------------------------------------
#include "D128NonComputational.h" // negate / negateIf / abs / copy / copySign
#include "D128HashKey.h"          // hashKey: canonical key consistent with IEEE ==

// --- Elementary functions (IEEE 754-2019 Section 9.2) ------------------------
#include "D128Sqrt.h"
#include "D128Exp.h"      // exp / exp10
#include "D128Log.h"      // ln / log10
#include "D128Pow.h"      // pow(x, y)
#include "D128Pown.h"     // pown(x, n)
#include "D128Rootn.h"    // rootn(x, n)
#include "D128LogP1ExpM1.h" // lnp1, log2p1, log10p1, expm1, exp10m1
#include "D128Compound.h" // compound(x, n) = (1+x)^n

// --- Formatting --------------------------------------------------------------
// int d128_format(x, style, out) with FORMAT_AUTO / EXPONENTIAL / ENGINEERING /
// COEFFICIENT_QEXP.
#include "D128Print.h"

// --- Interchange formats (128-bit encodings) ---------------------------------
#include "D128CodecBid.h" // d128_to_bid128 / d128_from_bid128 (Binary Integer Decimal)
#include "D128CodecDpd.h" // d128_to_dpd128 / d128_from_dpd128 (Densely Packed Decimal)

// --- Financial functions (compositions over the Core, all ties-to-even) ------
// Convenience layer (simple/compound interest, annuities, NPV/IRR, amortization);
// not IEEE operations, so no rounding/flag ladder.
#include "BasicFinance.h"

#endif
