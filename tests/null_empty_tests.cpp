/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests NULL and empty strings for all eight functions:

  - a NULL first or second string gives SQL NULL (`*is_null` is set);
  - an empty string compared with a string longer than the limit gives max+1 (for the similarity
    functions, a result below the threshold), and `edit_dist`/`edit_dist_t`, which have no limit,
    give the length of the other string;
  - an empty string compared with a string within the limit gives that string's length (similarity
    0.0);
  - two empty strings give 0 (similarity 1.0);
  - in a query, the distance of an empty string to a string within the limit is exact, so it lowers the
    running minimum of `min_edit_dist` and `min_edit_dist_t` like any other exact distance.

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

struct Result {
    double value;
    bool   is_null;
    bool   maybe_null;
};

/// Calls a UDF once with its own init and deinit. A null `a` or `b` is passed as a NULL string.
/// `third` is the limit (a long long) or the threshold (a double), or null for two arguments.
template<typename Return, typename Third>
Result call_udf(int (*init)(UDF_INIT *, UDF_ARGS *, char *),
                Return (*function)(UDF_INIT *, UDF_ARGS *, char *, char *),
                void (*deinit)(UDF_INIT *),
                const char *a, const char *b, Item_result third_type, const Third *third) {
    UDF_INIT initid{};
    UDF_ARGS args{};
    char message[MYSQL_ERRMSG_SIZE + 1] = {0};
    char error[MYSQL_ERRMSG_SIZE + 1]   = {0};
    char is_null                        = 0;

    Third         third_value = third ? *third : Third{};
    Item_result   types[3]    = {STRING_RESULT, STRING_RESULT, third_type};
    char         *values[3]   = {const_cast<char *>(a), const_cast<char *>(b),
                                 reinterpret_cast<char *>(&third_value)};
    unsigned long lengths[3]  = {a ? static_cast<unsigned long>(std::string(a).size()) : 0,
                                 b ? static_cast<unsigned long>(std::string(b).size()) : 0,
                                 sizeof(Third)};

    args.arg_count = third ? 3 : 2;
    args.arg_type  = types;
    args.args      = values;
    args.lengths   = lengths;

    if (init(&initid, &args, message) != 0) {
        std::printf("init failed: %s\n", message);
        std::exit(2);
    }
    const double value = static_cast<double>(function(&initid, &args, &is_null, error));
    const bool   maybe = initid.maybe_null != 0;
    deinit(&initid);
    return {value, is_null != 0, maybe};
}

int failures = 0;
int checks   = 0;

const char *show(const char *s) { return s ? s : "NULL"; }

void fail(const char *name, const char *a, const char *b, const char *what, const Result &got) {
    failures++;
    std::printf("FAIL %s(%s%s%s, %s%s%s): %s, got %g%s\n", name,
                a ? "'" : "", show(a), a ? "'" : "", b ? "'" : "", show(b), b ? "'" : "",
                what, got.value, got.is_null ? " (NULL)" : "");
}

/// A NULL string in either position gives NULL.
template<typename Call>
void check_null(const char *name, Call call, bool check_maybe_null) {
    const char *other[] = {"abc", ""};
    for (const char *s: other) {
        for (int position = 0; position < 2; position++) {
            const char *a      = position == 0 ? nullptr : s;
            const char *b      = position == 0 ? s : nullptr;
            const Result got   = call(a, b);
            checks++;
            if (!got.is_null) fail(name, a, b, "should be NULL", got);
            if (check_maybe_null && !got.maybe_null) fail(name, a, b, "init should set maybe_null", got);
        }
    }
    const Result both = call(nullptr, nullptr);
    checks++;
    if (!both.is_null) fail(name, nullptr, nullptr, "should be NULL", both);
}

/// Checks `call(a, b)` and `call(b, a)` against `expected`, which must not be NULL.
template<typename Call>
void check_value(const char *name, Call call, const char *a, const char *b, double expected) {
    for (int order = 0; order < 2; order++) {
        const char  *x   = order == 0 ? a : b;
        const char  *y   = order == 0 ? b : a;
        const Result got = call(x, y);
        checks++;
        if (got.is_null || got.value != expected) {
            char what[64];
            std::snprintf(what, sizeof what, "should be %g", expected);
            fail(name, x, y, what, got);
        }
    }
}

/// Checks that `call(a, b)` and `call(b, a)` are below `threshold` and not NULL.
template<typename Call>
void check_below(const char *name, Call call, const char *a, const char *b, double threshold) {
    for (int order = 0; order < 2; order++) {
        const char  *x   = order == 0 ? a : b;
        const char  *y   = order == 0 ? b : a;
        const Result got = call(x, y);
        checks++;
        if (got.is_null || !(got.value >= 0.0 && got.value < threshold)) {
            char what[64];
            std::snprintf(what, sizeof what, "should be in [0, %g)", threshold);
            fail(name, x, y, what, got);
        }
    }
}

#define TWO_ARGUMENTS(name) \
    [](const char *a, const char *b) { \
        return call_udf<long long, long long>(name##_init, name, name##_deinit, a, b, INT_RESULT, nullptr); \
    }

#define WITH_LIMIT(name, limit) \
    [](const char *a, const char *b) { \
        const long long max = (limit); \
        return call_udf(name##_init, name, name##_deinit, a, b, INT_RESULT, &max); \
    }

#define WITH_THRESHOLD(name, threshold) \
    [](const char *a, const char *b) { \
        const double similarity = (threshold); \
        return call_udf(name##_init, name, name##_deinit, a, b, REAL_RESULT, &similarity); \
    }

/// `edit_dist` and `edit_dist_t` have no limit: an empty string is as far as the other's length.
#define TEST_UNBOUNDED(name) \
    check_null(#name, TWO_ARGUMENTS(name), true); \
    check_value(#name, TWO_ARGUMENTS(name), "", "abcdefgh", 8); \
    check_value(#name, TWO_ARGUMENTS(name), "", "ab", 2); \
    check_value(#name, TWO_ARGUMENTS(name), "", "", 0);

/// The functions with a limit. `init` setting `maybe_null` is checked elsewhere for these.
#define TEST_BOUNDED(name) \
    check_null(#name, WITH_LIMIT(name, 1), false); \
    check_null(#name, WITH_LIMIT(name, 6), false); \
    check_value(#name, WITH_LIMIT(name, 2), "", "abcdef", 3); \
    check_value(#name, WITH_LIMIT(name, 0), "", "a", 1); \
    check_value(#name, WITH_LIMIT(name, 2), "", "ab", 2); \
    check_value(#name, WITH_LIMIT(name, 5), "", "abc", 3); \
    check_value(#name, WITH_LIMIT(name, 2), "", "", 0); \
    check_value(#name, WITH_LIMIT(name, 0), "", "", 0);

/// One query, as MySQL runs it: `_init` once, then the row function for each row with limit 5. The first row
/// has an empty string within the limit, so its distance, 2, is the smallest so far, and a later row that is
/// farther away must return 2 + 1, not its own distance.
template<typename Return>
void check_min_query_after_empty(const char *name, int (*init)(UDF_INIT *, UDF_ARGS *, char *),
                                 Return (*function)(UDF_INIT *, UDF_ARGS *, char *, char *),
                                 void (*deinit)(UDF_INIT *)) {
    struct Row { const char *a; const char *b; double expected; };
    const Row rows[] = {
            {"",     "ab",   2}, // exact: the running minimum becomes 2
            {"abcd", "wxyz", 3}, // distance 4: running minimum + 1
            {"abcd", "abce", 1}, // closer: exact, and the running minimum becomes 1
            {"",     "abc",  2}, // distance 3: running minimum + 1
    };

    UDF_INIT initid{};
    UDF_ARGS args{};
    char message[MYSQL_ERRMSG_SIZE + 1] = {0};
    char error[MYSQL_ERRMSG_SIZE + 1]   = {0};
    long long     limit      = 5;
    Item_result   types[3]   = {STRING_RESULT, STRING_RESULT, INT_RESULT};
    char         *values[3]  = {nullptr, nullptr, reinterpret_cast<char *>(&limit)};
    unsigned long lengths[3] = {0, 0, sizeof(limit)};
    args.arg_count = 3;
    args.arg_type  = types;
    args.args      = values;
    args.lengths   = lengths;

    if (init(&initid, &args, message) != 0) {
        std::printf("init failed: %s\n", message);
        std::exit(2);
    }
    for (const Row &row: rows) {
        values[0]  = const_cast<char *>(row.a);
        values[1]  = const_cast<char *>(row.b);
        lengths[0] = static_cast<unsigned long>(std::string(row.a).size());
        lengths[1] = static_cast<unsigned long>(std::string(row.b).size());
        char is_null = 0;
        const Result got = {static_cast<double>(function(&initid, &args, &is_null, error)), is_null != 0, true};
        checks++;
        if (got.is_null || got.value != row.expected) {
            char what[64];
            std::snprintf(what, sizeof what, "in a query with limit 5 should be %g", row.expected);
            fail(name, row.a, row.b, what, got);
        }
    }
    deinit(&initid);
}

/// The similarity functions. An empty string has similarity 0.0 to a nonempty one, 1.0 to another.
#define TEST_SIMILARITY(name) \
    check_null(#name, WITH_THRESHOLD(name, 0.5), false); \
    check_below(#name, WITH_THRESHOLD(name, 0.5), "", "abcdef", 0.5); \
    check_below(#name, WITH_THRESHOLD(name, 0.9), "", "a", 0.9); \
    check_value(#name, WITH_THRESHOLD(name, 0.0), "", "ab", 0.0); \
    check_value(#name, WITH_THRESHOLD(name, 0.5), "", "", 1.0); \
    check_value(#name, WITH_THRESHOLD(name, 1.0), "", "", 1.0);

} // namespace

int main() {
    TEST_UNBOUNDED(edit_dist)
    TEST_UNBOUNDED(edit_dist_t)
    TEST_BOUNDED(bounded_edit_dist)
    TEST_BOUNDED(bounded_edit_dist_t)
    TEST_BOUNDED(min_edit_dist)
    TEST_BOUNDED(min_edit_dist_t)
    TEST_SIMILARITY(similarity_t)
    TEST_SIMILARITY(min_similarity_t)
    check_min_query_after_empty("min_edit_dist", min_edit_dist_init, min_edit_dist, min_edit_dist_deinit);
    check_min_query_after_empty("min_edit_dist_t", min_edit_dist_t_init, min_edit_dist_t, min_edit_dist_t_deinit);

    if (failures > 0) {
        std::printf("%d of %d checks failed.\n", failures, checks);
        return 1;
    }
    std::printf("All %d NULL and empty string checks passed.\n", checks);
    return 0;
}
