/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests all eight functions built with the smallest buffer the library accepts, BUFFER_SIZE=2 (set for this
test in tests/CMakeLists.txt, whatever the library's own BUFFER_SIZE is). The functions without
transpositions can then hold strings of 1 byte and the `_t` functions only empty strings, so almost
every call goes through the buffer exceeded policy selected in CMakeLists.txt:

    TRUNCATE_ON_BUFFER_EXCEEDED     (default) compare the part of each string that fits
    RETURN_ZERO_ON_BUFFER_EXCEEDED  return 0
    RETURN_NULL_ON_BUFFER_EXCEEDED  return NULL

Every pair of strings of up to 3 letters over {a, b} is compared with a full-matrix reference applied to
what the policy says.

A buffer of 1 would give the `_t` functions a longest string of -1 bytes, which let every string through to
overflow the buffer. common.h refuses to compile with it (a static_assert), and CMakeLists.txt refuses
BUFFER_SIZE=1 when it configures the build, so that case cannot be a test here.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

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

/// Full-matrix reference. With `transpositions`, a swap of two adjacent characters is one edit, and no
/// substring is edited twice (optimal string alignment), as in the `_t` functions.
int reference_distance(const std::string &a, const std::string &b, bool transpositions) {
    const int n = static_cast<int>(a.size());
    const int m = static_cast<int>(b.size());
    std::vector<std::vector<int>> d(n + 1, std::vector<int>(m + 1));

    for (int i = 0; i <= n; i++) d[i][0] = i;
    for (int j = 0; j <= m; j++) d[0][j] = j;

    for (int i = 1; i <= n; i++) {
        for (int j = 1; j <= m; j++) {
            const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost});
            if (transpositions && i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
            }
        }
    }
    return d[n][m];
}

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
    unsigned long lengths[3] = {static_cast<unsigned long>(a.size()), static_cast<unsigned long>(b.size()),
                                static_cast<unsigned long>(third_type == REAL_RESULT ? sizeof(double)
                                                                                     : sizeof(long long))};

    args.arg_count = third ? 3 : 2;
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

#define CALL_UNBOUNDED(name, a, b) call_udf(name##_init, name, name##_deinit, a, b, INT_RESULT, nullptr)
#define CALL_DISTANCE(name, a, b, max) call_udf(name##_init, name, name##_deinit, a, b, INT_RESULT, &max)
#define CALL_SIMILARITY(name, a, b, similarity) \
    call_udf(name##_init, name, name##_deinit, a, b, REAL_RESULT, &similarity)

/// Every string of length at most `max_length` over {a, b}.
std::vector<std::string> all_strings(int max_length) {
    std::vector<std::string> strings{""};
    for (size_t k = 0; k < strings.size(); k++) {
        if (static_cast<int>(strings[k].size()) >= max_length) continue;
        strings.push_back(strings[k] + 'a');
        strings.push_back(strings[k] + 'b');
    }
    return strings;
}

int failures = 0;
int checks   = 0;

/// What a function whose buffer holds strings of up to `max_length` bytes should return for `a` and `b`,
/// given `exact`, the result for strings that fit. Returns false if the result should be NULL.
template<typename Exact>
bool expected(const std::string &a, const std::string &b, int max_length, Exact exact, double &want) {
    const size_t fits = static_cast<size_t>(max_length);
    if (a.size() <= fits && b.size() <= fits) {
        want = exact(a, b);
        return true;
    }
#if defined(RETURN_NULL_ON_BUFFER_EXCEEDED)
    return false;
#elif defined(RETURN_ZERO_ON_BUFFER_EXCEEDED)
    want = 0.0;
    return true;
#else
    want = exact(a.substr(0, fits), b.substr(0, fits));
    return true;
#endif
}

template<typename Exact>
void check(const char *name, const std::string &a, const std::string &b, double third, int max_length,
           const Result &got, Exact exact) {
    double want      = 0.0;
    const bool value = expected(a, b, max_length, exact, want);
    checks++;
    if (value ? (got.is_null || std::fabs(got.value - want) > 1e-12) : !got.is_null) {
        if (++failures <= 20) {
            std::printf("FAIL %s('%s', '%s', %g) returned %g%s, expected ", name, a.c_str(), b.c_str(), third,
                        got.value, got.is_null ? " (NULL)" : "");
            if (value) std::printf("%g\n", want); else std::printf("NULL\n");
        }
    }
}

void exhaustive_tests() {
    const std::vector<std::string> strings = all_strings(3);
    for (const std::string &a: strings) {
        for (const std::string &b: strings) {
            const auto levenshtein = [](const std::string &x, const std::string &y) {
                return static_cast<double>(reference_distance(x, y, false));
            };
            const auto osa = [](const std::string &x, const std::string &y) {
                return static_cast<double>(reference_distance(x, y, true));
            };
            check("edit_dist", a, b, 0, ONE_ROW_MAX_LENGTH, CALL_UNBOUNDED(edit_dist, a, b), levenshtein);
            check("edit_dist_t", a, b, 0, TWO_ROW_MAX_LENGTH, CALL_UNBOUNDED(edit_dist_t, a, b), osa);

            for (long long max = 0; max <= 3; max++) {
                const auto bounded = [max](double distance) {
                    return std::min(distance, static_cast<double>(max + 1));
                };
                const auto bounded_levenshtein = [&](const std::string &x, const std::string &y) {
                    return bounded(levenshtein(x, y));
                };
                const auto bounded_osa = [&](const std::string &x, const std::string &y) {
                    return bounded(osa(x, y));
                };
                const double limit = static_cast<double>(max);
                check("bounded_edit_dist", a, b, limit, ONE_ROW_MAX_LENGTH,
                      CALL_DISTANCE(bounded_edit_dist, a, b, max), bounded_levenshtein);
                check("bounded_edit_dist_t", a, b, limit, TWO_ROW_MAX_LENGTH,
                      CALL_DISTANCE(bounded_edit_dist_t, a, b, max), bounded_osa);
                check("min_edit_dist", a, b, limit, ONE_ROW_MAX_LENGTH,
                      CALL_DISTANCE(min_edit_dist, a, b, max), bounded_levenshtein);
                check("min_edit_dist_t", a, b, limit, TWO_ROW_MAX_LENGTH,
                      CALL_DISTANCE(min_edit_dist_t, a, b, max), bounded_osa);
            }

            // With a threshold of 0 the similarity is always exact: 1 - distance/(longer length), and 1 for
            // two empty strings.
            double zero = 0.0;
            const auto similarity = [&](const std::string &x, const std::string &y) {
                const size_t longest = std::max(x.size(), y.size());
                if (longest == 0) return 1.0;
                return 1.0 - osa(x, y) / static_cast<double>(longest);
            };
            check("similarity_t", a, b, zero, TWO_ROW_MAX_LENGTH,
                  CALL_SIMILARITY(similarity_t, a, b, zero), similarity);
            check("min_similarity_t", a, b, zero, TWO_ROW_MAX_LENGTH,
                  CALL_SIMILARITY(min_similarity_t, a, b, zero), similarity);
        }
    }
}

} // namespace

int main() {
    // Print each failure at once, so that the output is not lost if a call crashes.
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    exhaustive_tests();

    if (failures > 0) {
        std::printf("%d of %d checks failed.\n", failures, checks);
        return 1;
    }
    std::printf("All %d checks with a buffer of %d passed.\n", checks, DAMLEV_BUFFER_SIZE);
    return 0;
}
