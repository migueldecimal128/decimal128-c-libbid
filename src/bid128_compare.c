// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

#include "D128ArithCompare.h"

#define COMPARE(name, op)                                                      \
    int name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf);                \
    int name(BID_UINT128 x, BID_UINT128 y, _IDEC_flags *pfpsf) {               \
        Flags flags = flags_make();                                            \
        Context ctx = context_make(ROUND_TIES_TO_EVEN, &flags);                \
        bool r = op(shim_decode(x), shim_decode(y), &ctx);                     \
        *pfpsf |= shim_flags(flags);                                           \
        return r;                                                              \
    }

COMPARE(__bid128_quiet_equal, d128_isEqual_ctx)
COMPARE(__bid128_quiet_greater, d128_isGreater_ctx)
COMPARE(__bid128_quiet_greater_equal, d128_isGreaterEqual_ctx)
COMPARE(__bid128_quiet_greater_unordered, d128_isGreaterUnordered_ctx)
COMPARE(__bid128_quiet_less, d128_isLess_ctx)
COMPARE(__bid128_quiet_less_equal, d128_isLessEqual_ctx)
COMPARE(__bid128_quiet_less_unordered, d128_isLessUnordered_ctx)
COMPARE(__bid128_quiet_not_equal, d128_isNotEqual_ctx)
COMPARE(__bid128_quiet_not_greater, d128_isNotGreater_ctx)
COMPARE(__bid128_quiet_not_less, d128_isNotLess_ctx)
COMPARE(__bid128_quiet_ordered, d128_isOrdered_ctx)
COMPARE(__bid128_quiet_unordered, d128_isUnordered_ctx)

COMPARE(__bid128_signaling_greater, d128_isGreaterSignaling_ctx)
COMPARE(__bid128_signaling_greater_equal, d128_isGreaterEqualSignaling_ctx)
COMPARE(__bid128_signaling_greater_unordered, d128_isGreaterUnorderedSignaling_ctx)
COMPARE(__bid128_signaling_less, d128_isLessSignaling_ctx)
COMPARE(__bid128_signaling_less_equal, d128_isLessEqualSignaling_ctx)
COMPARE(__bid128_signaling_less_unordered, d128_isLessUnorderedSignaling_ctx)
COMPARE(__bid128_signaling_not_greater, d128_isNotGreaterSignaling_ctx)
COMPARE(__bid128_signaling_not_less, d128_isNotLessSignaling_ctx)
