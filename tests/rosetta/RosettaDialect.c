// SPDX-FileCopyrightText: 2026 MiguelDecimal128
// SPDX-License-Identifier: MIT
#include "RosettaDialect.h"

#include <string.h>

D128 rd_decodeOperand(const char *s, Source source, Context *ctx) {
    D128 d;
    if (source == SRC_DECTEST) {
        if (s[0] == '#') {
            demand("bad DPD", dec_from_dpd_hex(s, &d));
            return d;
        }
        return dec_parse(s, ctx, &d) ? d : dec_nan(false);
    }
    if (strcmp(s, "Q") == 0) return dec_nan(false);
    if (strcmp(s, "S") == 0) return dec_nan(true);
    return dec_parse(s, ctx, &d) ? d : dec_nan(false);
}

D128 rd_decodeExpectedDec(const char *s, Source source) {
    Flags unused = flags_make();
    Context ctx = context_make(ROUND_TIES_TO_EVEN, &unused);
    return rd_decodeOperand(s, source, &ctx);
}
