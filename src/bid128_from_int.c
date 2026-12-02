// SPDX-License-Identifier: MIT
#include "bid128_internal.h"

BID_UINT128 __bid128_from_int32(int x);
BID_UINT128 __bid128_from_uint32(unsigned int x);
BID_UINT128 __bid128_from_int64(long long x);
BID_UINT128 __bid128_from_uint64(unsigned long long x);

BID_UINT128 __bid128_from_int32(int x) { return shim_encode(d128_fromInt64(x)); }
BID_UINT128 __bid128_from_uint32(unsigned int x) { return shim_encode(d128_fromUInt64(x)); }
BID_UINT128 __bid128_from_int64(long long x) { return shim_encode(d128_fromInt64(x)); }
BID_UINT128 __bid128_from_uint64(unsigned long long x) { return shim_encode(d128_fromUInt64(x)); }
