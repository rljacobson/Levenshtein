/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests for the banded algorithms that count a transposition as one edit:

    bounded_edit_dist_t, min_edit_dist_t, similarity_t, min_similarity_t

Each is compared with a plain full-matrix implementation of the same distance (optimal string
alignment) on every pair of short strings over a small alphabet. A small alphabet makes
transpositions common, and short strings keep the band narrow, which is where the band edges matter.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "../src/common.h"

UDF_SIGNATURES(bounded_edit_dist_t)
UDF_SIGNATURES(min_edit_dist_t)
UDF_SIGNATURES_TYPE(similarity_t, double)
UDF_SIGNATURES_TYPE(min_similarity_t, double)

namespace {

/// Full-matrix reference: edit distance where a transposition of adjacent characters is one edit.
int reference_distance(const std::string &a, const std::string &b) {
    const int n = static_cast<int>(a.size());
    const int m = static_cast<int>(b.size());
    std::vector<std::vector<int>> d(n + 1, std::vector<int>(m + 1));

    for (int i = 0; i <= n; i++) d[i][0] = i;
    for (int j = 0; j <= m; j++) d[0][j] = j;

    for (int i = 1; i <= n; i++) {
        for (int j = 1; j <= m; j++) {
            const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
            }
        }
    }
    return d[n][m];
}

/// Calls a three-argument UDF once, with its own init/deinit so that no state is carried between calls.
template<typename Result, typename Third>
Result call_udf(int (*init)(UDF_INIT *, UDF_ARGS *, char *),
                Result (*function)(UDF_INIT *, UDF_ARGS *, char *, char *),
                void (*deinit)(UDF_INIT *),
                Item_result third_type,
                const std::string &a, const std::string &b, Third third) {
    UDF_INIT initid{};
    UDF_ARGS args{};
    char message[MYSQL_ERRMSG_SIZE + 1] = {0};
    char error[MYSQL_ERRMSG_SIZE + 1]   = {0};
    char is_null                        = 0;

    Item_result   types[3]   = {STRING_RESULT, STRING_RESULT, third_type};
    char         *values[3]  = {const_cast<char *>(a.data()), const_cast<char *>(b.data()),
                                reinterpret_cast<char *>(&third)};
    unsigned long lengths[3] = {static_cast<unsigned long>(a.size()), static_cast<unsigned long>(b.size()),
                                sizeof(Third)};

    args.arg_count = 3;
    args.arg_type  = types;
    args.args      = values;
    args.lengths   = lengths;

    if (init(&initid, &args, message) != 0) {
        std::printf("init failed: %s\n", message);
        std::exit(2);
    }
    Result result = function(&initid, &args, &is_null, error);
    deinit(&initid);
    return result;
}

#define CALL_DISTANCE(name, a, b, max) \
    call_udf<long long, long long>(name##_init, name, name##_deinit, INT_RESULT, a, b, max)
#define CALL_SIMILARITY(name, a, b, similarity) \
    call_udf<double, double>(name##_init, name, name##_deinit, REAL_RESULT, a, b, similarity)

/// Every string of length at most `max_length` over the first `alphabet_size` lowercase letters.
std::vector<std::string> all_strings(int alphabet_size, int max_length) {
    std::vector<std::string> strings{""};
    for (size_t k = 0; k < strings.size(); k++) {
        if (static_cast<int>(strings[k].size()) >= max_length) continue;
        for (int c = 0; c < alphabet_size; c++) {
            strings.push_back(strings[k] + static_cast<char>('a' + c));
        }
    }
    return strings;
}

int failures = 0;

void report(const char *name, const std::string &a, const std::string &b, double limit, double got, double want) {
    if (++failures <= 20) {
        std::printf("FAIL %s('%s', '%s', %g) returned %g, expected %g\n", name, a.c_str(), b.c_str(), limit, got, want);
    }
}

/// A bounded distance function must return the distance when it is at most `max`, and something
/// greater than `max` otherwise.
void check_distance(const char *name, long long got, const std::string &a, const std::string &b, int max) {
    const int distance = reference_distance(a, b);
    if (distance <= max ? got != distance : got <= max) {
        report(name, a, b, max, static_cast<double>(got), std::min(distance, max + 1));
    }
}

void exhaustive_distance_tests(int alphabet_size, int max_length, int largest_max) {
    const std::vector<std::string> strings = all_strings(alphabet_size, max_length);
    for (int max = 0; max <= largest_max; max++) {
        for (const std::string &a: strings) {
            for (const std::string &b: strings) {
                check_distance("bounded_edit_dist_t", CALL_DISTANCE(bounded_edit_dist_t, a, b, max), a, b, max);
                check_distance("min_edit_dist_t", CALL_DISTANCE(min_edit_dist_t, a, b, max), a, b, max);
            }
        }
    }
}

/// A similarity function must return `1 - distance/length` when the distance is within the number
/// of edits the similarity allows.
void check_similarity(const char *name, double got, const std::string &a, const std::string &b,
                      double similarity, int distance, int longest) {
    const double want = 1.0 - static_cast<double>(distance) / static_cast<double>(longest);
    if (std::fabs(got - want) > 1e-9) {
        report(name, a, b, similarity, got, want);
    }
}

void exhaustive_similarity_tests(int alphabet_size, int max_length) {
    const std::vector<std::string> strings = all_strings(alphabet_size, max_length);
    for (double similarity: {0.85, 0.75, 0.6, 0.5, 0.3}) {
        for (const std::string &a: strings) {
            for (const std::string &b: strings) {
                if (a.empty() || b.empty()) continue;

                const int longest  = static_cast<int>(std::max(a.size(), b.size()));
                const int allowed  = static_cast<int>((1.0 - similarity) * static_cast<double>(longest));
                const int distance = reference_distance(a, b);
                // Only pairs that are similar enough have a single well-defined answer.
                if (distance > allowed) continue;

                check_similarity("similarity_t", CALL_SIMILARITY(similarity_t, a, b, similarity),
                                 a, b, similarity, distance, longest);
                check_similarity("min_similarity_t", CALL_SIMILARITY(min_similarity_t, a, b, similarity),
                                 a, b, similarity, distance, longest);
            }
        }
    }
}

/// Named cases. A single transposition away from the start of the string, with the limit equal to
/// the distance, is the case reported in issue #17.
void regression_tests() {
    struct Case { const char *a; const char *b; int max; int expected; };
    const Case cases[] = {
            {"abc",     "acb",      1, 1},
            {"abcdefg", "abcdegf",  1, 1},
            {"abcdefg", "abdcefg",  1, 1},
            {"abcdefg", "abcdegf",  2, 1},
            {"abc",     "bac",      1, 1}, // transposition at the start
            {"abcdefg", "abdcegf",  2, 2}, // two transpositions
            {"abcdefg", "abcdegfh", 2, 2}, // transposition and insertion
            {"abcdefg", "abcdegf",  0, 1}, // over the limit: returns max + 1
            {"abcdefg", "abcdefg",  1, 0},
    };
    for (const Case &c: cases) {
        // Check both argument orders.
        for (int swapped = 0; swapped < 2; swapped++) {
            const std::string a = swapped ? c.b : c.a;
            const std::string b = swapped ? c.a : c.b;

            long long got = CALL_DISTANCE(bounded_edit_dist_t, a, b, c.max);
            if (got != c.expected) report("bounded_edit_dist_t", a, b, c.max, static_cast<double>(got), c.expected);

            got = CALL_DISTANCE(min_edit_dist_t, a, b, c.max);
            if (got != c.expected) report("min_edit_dist_t", a, b, c.max, static_cast<double>(got), c.expected);
        }
    }
}

} // namespace

int main() {
    regression_tests();
    exhaustive_distance_tests(2, 7, 4);
    exhaustive_distance_tests(3, 5, 4);
    exhaustive_similarity_tests(2, 7);
    exhaustive_similarity_tests(3, 5);

    if (failures > 0) {
        std::printf("%d checks failed.\n", failures);
        return 1;
    }
    std::printf("All transposition tests passed.\n");
    return 0;
}
