/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests that `similarity_t` and `min_similarity_t` always return a similarity, including when the
answer is known before the main algorithm runs (an empty string, or strings whose lengths differ
by more than the number of edits allowed).

For every pair of short strings over a small alphabet:

  - the result is in the interval [0.0, 1.0];
  - identical strings have similarity 1.0;
  - a pair that needs more edits than the given similarity allows gets a result below it.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/common.h"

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

/// Calls a similarity UDF once, with its own init/deinit so that no state is carried between calls.
double call_udf(int (*init)(UDF_INIT *, UDF_ARGS *, char *),
                double (*function)(UDF_INIT *, UDF_ARGS *, char *, char *),
                void (*deinit)(UDF_INIT *),
                const std::string &a, const std::string &b, double similarity) {
    UDF_INIT initid{};
    UDF_ARGS args{};
    char message[MYSQL_ERRMSG_SIZE + 1] = {0};
    char error[MYSQL_ERRMSG_SIZE + 1]   = {0};
    char is_null                        = 0;

    Item_result   types[3]   = {STRING_RESULT, STRING_RESULT, REAL_RESULT};
    char         *values[3]  = {const_cast<char *>(a.data()), const_cast<char *>(b.data()),
                                reinterpret_cast<char *>(&similarity)};
    unsigned long lengths[3] = {static_cast<unsigned long>(a.size()), static_cast<unsigned long>(b.size()),
                                sizeof(double)};

    args.arg_count = 3;
    args.arg_type  = types;
    args.args      = values;
    args.lengths   = lengths;

    if (init(&initid, &args, message) != 0) {
        std::printf("init failed: %s\n", message);
        std::exit(2);
    }
    double result = function(&initid, &args, &is_null, error);
    deinit(&initid);
    return result;
}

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

void check(const char *name, double got, const std::string &a, const std::string &b, double similarity) {
    const int longest  = static_cast<int>(std::max(a.size(), b.size()));
    const int allowed  = static_cast<int>((1.0 - similarity) * static_cast<double>(longest));
    const int distance = reference_distance(a, b);

    const char *problem = nullptr;
    if (!(got >= 0.0 && got <= 1.0)) {
        problem = "is not in [0, 1]";
    } else if (a == b && got != 1.0) {
        problem = "should be 1 for identical strings";
    } else if (distance > allowed && got >= similarity) {
        problem = "should be below the given similarity";
    }

    if (problem != nullptr && ++failures <= 20) {
        std::printf("FAIL %s('%s', '%s', %g) returned %g, which %s (%d edits, %d allowed)\n",
                    name, a.c_str(), b.c_str(), similarity, got, problem, distance, allowed);
    }
}

void exhaustive_tests(int alphabet_size, int max_length) {
    const std::vector<std::string> strings = all_strings(alphabet_size, max_length);
    for (double similarity: {0.9, 0.75, 0.6, 0.5, 0.3}) {
        for (const std::string &a: strings) {
            for (const std::string &b: strings) {
                check("similarity_t",
                      call_udf(similarity_t_init, similarity_t, similarity_t_deinit, a, b, similarity),
                      a, b, similarity);
                check("min_similarity_t",
                      call_udf(min_similarity_t_init, min_similarity_t, min_similarity_t_deinit, a, b, similarity),
                      a, b, similarity);
            }
        }
    }
}

} // namespace

int main() {
    exhaustive_tests(2, 7);
    exhaustive_tests(3, 5);

    if (failures > 0) {
        std::printf("%d checks failed.\n", failures);
        return 1;
    }
    std::printf("All similarity tests passed.\n");
    return 0;
}
