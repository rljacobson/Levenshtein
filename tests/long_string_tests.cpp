/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests for strings that are too long for the buffer. What should happen is selected in
CMakeLists.txt:

    TRUNCATE_ON_BUFFER_EXCEEDED     (default) compare the part of each string that fits
    RETURN_ZERO_ON_BUFFER_EXCEEDED  return 0
    RETURN_NULL_ON_BUFFER_EXCEEDED  return NULL

In particular, with the default policy two long strings with nothing in common must not come
back as distance 0.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <cstdio>
#include <cstdlib>
#include <string>

#include "../src/common.h"

UDF_SIGNATURES(edit_dist)
UDF_SIGNATURES(edit_dist_t)
UDF_SIGNATURES(bounded_edit_dist)
UDF_SIGNATURES(bounded_edit_dist_t)
UDF_SIGNATURES(min_edit_dist)
UDF_SIGNATURES(min_edit_dist_t)
UDF_SIGNATURES_TYPE(similarity_t, double)
UDF_SIGNATURES_TYPE(min_similarity_t, double)

namespace {

// The longest string each kind of algorithm can hold: one row of m+1 cells, or two rows.
constexpr int ONE_ROW_MAX_LENGTH = DAMLEV_MAX_EDIT_DIST - 1;
constexpr int TWO_ROW_MAX_LENGTH = DAMLEV_MAX_EDIT_DIST/2 - 1;

constexpr long long MAX_EDITS  = 2;
constexpr double    SIMILARITY = 0.9;

struct Result {
    double value;
    bool   is_null;
};

/// Calls a UDF once with its own init/deinit. `third` is null for the two-argument functions.
template<typename Return>
Result call_udf(int (*init)(UDF_INIT *, UDF_ARGS *, char *),
                Return (*function)(UDF_INIT *, UDF_ARGS *, char *, char *),
                void (*deinit)(UDF_INIT *),
                const std::string &a, const std::string &b, Item_result third_type, void *third) {
    UDF_INIT initid{};
    UDF_ARGS args{};
    char message[MYSQL_ERRMSG_SIZE + 1] = {0};
    char error[MYSQL_ERRMSG_SIZE + 1]   = {0};
    char is_null                        = 0;

    Item_result   types[3]   = {STRING_RESULT, STRING_RESULT, third_type};
    char         *values[3]  = {const_cast<char *>(a.data()), const_cast<char *>(b.data()),
                                static_cast<char *>(third)};
    unsigned long lengths[3] = {static_cast<unsigned long>(a.size()), static_cast<unsigned long>(b.size()), 8};

    args.arg_count = (third == nullptr) ? 2 : 3;
    args.arg_type  = types;
    args.args      = values;
    args.lengths   = lengths;

    if (init(&initid, &args, message) != 0) {
        std::printf("init failed: %s\n", message);
        std::exit(2);
    }
    const double value = static_cast<double>(function(&initid, &args, &is_null, error));
    deinit(&initid);
    return {value, is_null != 0};
}

enum Kind { UNBOUNDED, BOUNDED, SIMILAR };

int failures = 0;

void fail(const char *name, const char *what, size_t length_a, size_t length_b, Result got) {
    failures++;
    std::printf("FAIL %s, %s (lengths %zu and %zu): returned %g%s\n",
                name, what, length_a, length_b, got.value, got.is_null ? " (NULL)" : "");
}

/// Checks one function on strings around and beyond the longest length it can hold.
template<typename Call>
void check_function(const char *name, Kind kind, int max_length, Call call) {
    const size_t lengths[] = {
            static_cast<size_t>(max_length),      // the longest string that fits
            static_cast<size_t>(max_length) + 1,  // one too many
            2*static_cast<size_t>(max_length) + 5,
            5*static_cast<size_t>(max_length),
    };

    for (size_t length: lengths) {
        const bool        too_long = length > static_cast<size_t>(max_length);
        const std::string all_a(length, 'a');
        const std::string all_b(length, 'b');

        // Nothing in common.
        Result different = call(all_a, all_b);
        // Nothing in common, and one string is short.
        Result short_one = call(std::string("bbb"), all_a);
        // Identical.
        Result identical = call(all_a, all_a);

#if defined(RETURN_NULL_ON_BUFFER_EXCEEDED)
        if (too_long) {
            if (!different.is_null) fail(name, "different strings should give NULL", length, length, different);
            if (!short_one.is_null) fail(name, "long and short strings should give NULL", 3, length, short_one);
            if (!identical.is_null) fail(name, "identical strings should give NULL", length, length, identical);
            continue;
        }
#elif defined(RETURN_ZERO_ON_BUFFER_EXCEEDED)
        if (too_long) {
            if (different.value != 0) fail(name, "different strings should give 0", length, length, different);
            if (short_one.value != 0) fail(name, "long and short strings should give 0", 3, length, short_one);
            if (identical.value != 0) fail(name, "identical strings should give 0", length, length, identical);
            continue;
        }
#endif
        // Either the strings fit, or they are truncated to `max_length` characters.
        (void)too_long;
        const double compared_length = static_cast<double>(std::min(length, static_cast<size_t>(max_length)));
        switch (kind) {
            case UNBOUNDED:
                if (different.value != compared_length) fail(name, "different strings", length, length, different);
                if (short_one.value != compared_length) fail(name, "long and short strings", 3, length, short_one);
                if (identical.value != 0)               fail(name, "identical strings", length, length, identical);
                break;
            case BOUNDED:
                if (different.value != MAX_EDITS + 1) fail(name, "different strings", length, length, different);
                if (short_one.value != MAX_EDITS + 1) fail(name, "long and short strings", 3, length, short_one);
                if (identical.value != 0)             fail(name, "identical strings", length, length, identical);
                break;
            case SIMILAR:
                if (!(different.value >= 0 && different.value < SIMILARITY)) {
                    fail(name, "different strings", length, length, different);
                }
                if (identical.value != 1.0) fail(name, "identical strings", length, length, identical);
                break;
        }
    }
}

#define TWO_ARGUMENT(name) \
    [](const std::string &a, const std::string &b) { \
        return call_udf(name##_init, name, name##_deinit, a, b, INT_RESULT, nullptr); \
    }
#define WITH_MAX(name) \
    [](const std::string &a, const std::string &b) { \
        long long max = MAX_EDITS; \
        return call_udf(name##_init, name, name##_deinit, a, b, INT_RESULT, &max); \
    }
#define WITH_SIMILARITY(name) \
    [](const std::string &a, const std::string &b) { \
        double similarity = SIMILARITY; \
        return call_udf(name##_init, name, name##_deinit, a, b, REAL_RESULT, &similarity); \
    }

} // namespace

int main() {
    check_function("edit_dist",           UNBOUNDED, ONE_ROW_MAX_LENGTH, TWO_ARGUMENT(edit_dist));
    check_function("edit_dist_t",         UNBOUNDED, TWO_ROW_MAX_LENGTH, TWO_ARGUMENT(edit_dist_t));
    check_function("bounded_edit_dist",   BOUNDED,   ONE_ROW_MAX_LENGTH, WITH_MAX(bounded_edit_dist));
    check_function("bounded_edit_dist_t", BOUNDED,   TWO_ROW_MAX_LENGTH, WITH_MAX(bounded_edit_dist_t));
    check_function("min_edit_dist",       BOUNDED,   ONE_ROW_MAX_LENGTH, WITH_MAX(min_edit_dist));
    check_function("min_edit_dist_t",     BOUNDED,   TWO_ROW_MAX_LENGTH, WITH_MAX(min_edit_dist_t));
    check_function("similarity_t",        SIMILAR,   TWO_ROW_MAX_LENGTH, WITH_SIMILARITY(similarity_t));
    check_function("min_similarity_t",    SIMILAR,   TWO_ROW_MAX_LENGTH, WITH_SIMILARITY(min_similarity_t));

    if (failures > 0) {
        std::printf("%d checks failed.\n", failures);
        return 1;
    }
    std::printf("All long string tests passed.\n");
    return 0;
}
