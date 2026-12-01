/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Common definitions needed for every algorithm:
  - includes
  - macros
  - sanity limits on BUFFER_SIZE, DAMLEV_MAX_EDIT_DIST
  - UDF_SIGNATURES macro

*/

#pragma once

#define NOMINMAX // msvc++ incompatibility

#include <algorithm>
#include <vector>
#include <string>
#include <string_view>
#include <cstring>
#include <iterator>
#include <numeric>
#include <limits>
#include <climits>
#include <cstdint>
#include <mysql.h>

#ifdef CAPTURE_METRICS
#include "metrics.hpp"
#include "benchtime.hpp"
#endif

/// Concatenate preprocessor tokens A and B without expanding macro definitions
/// (however, if invoked from a macro, macro arguments are expanded).
#ifndef MACRO_CONCAT_NO_EXPAND
#define MACRO_CONCAT_NO_EXPAND(A, B) A ## B
#endif

/// Concatenate preprocessor tokens A and B after macro-expanding them.
#ifndef MACRO_CONCAT
#define MACRO_CONCAT(A, B) MACRO_CONCAT_NO_EXPAND(A, B)
#endif

#define STRINGIFY(x) #x
#define AS_STRING(x) STRINGIFY(x)

/// Limits. These are set elsewhere, but we include this here for any use case that doesn't care about these details and
/// just wants to use the code.
#ifndef DAMLEV_BUFFER_SIZE
// 640k should be good enough for anybody.
#define DAMLEV_BUFFER_SIZE 4096
#endif
constexpr int DAMLEV_MAX_EDIT_DIST = std::max(0, std::min(16384, DAMLEV_BUFFER_SIZE));
// The functions that count transpositions keep two rows of m+1 ints, so their longest string is
// DAMLEV_MAX_EDIT_DIST/2 - 1 bytes. Below 2 that is negative, and the length check in prealgorithm.h,
// which compares as size_t, would let every string through to overflow the buffer.
static_assert(DAMLEV_MAX_EDIT_DIST >= 2, "DAMLEV_BUFFER_SIZE (BUFFER_SIZE in CMake) must be at least 2");

/// True if `value` is a number in the interval [0.0, 1.0]. The library is built with `-Ofast`, which lets the
/// compiler assume that NaN and infinity never occur and drop a plain comparison that would reject them, so
/// they are recognised from the bits instead: an all-ones exponent means NaN or infinity.
inline bool is_in_unit_interval(double value) {
    std::uint64_t bits;
    std::memcpy(&bits, &value, sizeof bits);
    constexpr std::uint64_t exponent_mask = 0x7ff0000000000000ULL;
    if ((bits & exponent_mask) == exponent_mask) {
        return false;
    }
    return value >= 0.0 && value <= 1.0;
}

#ifdef PRINT_DEBUG
#include <iostream>
#endif

/// Windows does not export a function from a DLL unless it is marked for export, and MySQL looks the UDF functions up
/// by name. Without this, `CREATE FUNCTION` fails with "Can't find symbol ... in library".
#ifdef _WIN32
#define DAMLEV_EXPORT __declspec(dllexport)
#else
#define DAMLEV_EXPORT
#endif

#define UDF_SIGNATURES_TYPE(algorithm, type) \
    extern "C" { \
        [[maybe_unused]] DAMLEV_EXPORT int MACRO_CONCAT(algorithm, _init)(UDF_INIT *initid, UDF_ARGS *args, char *message); \
        [[maybe_unused]] DAMLEV_EXPORT type algorithm(UDF_INIT *initid, UDF_ARGS *args, char *is_null, char *error);        \
        [[maybe_unused]] DAMLEV_EXPORT void MACRO_CONCAT(algorithm, _deinit)(UDF_INIT *initid);                             \
    }

#define UDF_SIGNATURES(algorithm) UDF_SIGNATURES_TYPE(algorithm, long long)
