// SPDX-License-Identifier: MIT
#ifndef DECIMAL128C_CORE_PARSESTATUS_H
#define DECIMAL128C_CORE_PARSESTATUS_H

// Internal status returned by the numeric parser, mapped to an InvalidCause / result
// by the caller. A diagnostic tag only; the integer values are not load-bearing.
//
// In C: a plain int (CrossPlatformArchitecture.md Section 6.3).

typedef int ParseStatus;

enum {
    PARSE_STATUS_EMPTY_STRING,
    PARSE_STATUS_FAILURE_PARSING_INFINITY,
    PARSE_STATUS_FAILURE_PARSING_NAN,
    PARSE_STATUS_DOUBLE_DOT,
    PARSE_STATUS_NO_COEFFICIENT_DIGIT,
    PARSE_STATUS_NO_EXPONENT_DIGIT,
    PARSE_STATUS_UNEXPECTED_CHAR,
    PARSE_STATUS_INVALID_UNDERSCORE_LOCATION,
    PARSE_STATUS_INVALID_FORMAT,
    PARSE_STATUS_SUCCESS
};

#endif
