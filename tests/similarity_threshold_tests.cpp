/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests that `similarity_t` and `min_similarity_t` never return the threshold, or anything above
it, for a pair whose similarity is below the threshold. The number of edits allowed is computed
from the threshold with floating-point arithmetic, and rounding error there used to allow one edit
too few, so that the value returned for "below the threshold" was equal to the threshold.

The checks:

  - the examples from the bug report;
  - for every longest length L in 1..40 and every number of edits k in 0..L, with the threshold
    p = 1 - k/L (computed as a double) and also the literals 0.8, 0.9 and 0.75: on random pairs,
    the result is >= p exactly when the true similarity is >= p, and in that case the result is
    the true similarity;
  - `min_similarity_t` called on many rows after a single init: a row whose true similarity is
    below the best found so far never gets a result at or above that best.

The true similarity comes from an independent full-matrix reference (restricted Damerau-Levenshtein,
also called optimal string alignment).

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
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

/// The similarity the functions document: 1 - distance / (length of the longer string).
double reference_similarity(const std::string &a, const std::string &b) {
    const size_t longest = std::max(a.size(), b.size());
    if (longest == 0) return 1.0;
    return 1.0 - static_cast<double>(reference_distance(a, b)) / static_cast<double>(longest);
}

using Init     = int (*)(UDF_INIT *, UDF_ARGS *, char *);
using Function = double (*)(UDF_INIT *, UDF_ARGS *, char *, char *);
using Deinit   = void (*)(UDF_INIT *);

/// One UDF instance: init once, then call it on as many rows as you like, as MySQL does.
class Udf {
public:
    Udf(Init init, Function function, Deinit deinit, double threshold)
            : function_(function), deinit_(deinit), threshold_(threshold) {
        args_.arg_count = 3;
        args_.arg_type  = types_;
        args_.args      = values_;
        args_.lengths   = lengths_;
        values_[2]      = reinterpret_cast<char *>(&threshold_);
        lengths_[2]     = sizeof(double);
        char message[MYSQL_ERRMSG_SIZE + 1] = {0};
        if (init(&initid_, &args_, message) != 0) {
            std::printf("init failed: %s\n", message);
            std::exit(2);
        }
    }

    ~Udf() { deinit_(&initid_); }

    Udf(const Udf &) = delete;
    Udf &operator=(const Udf &) = delete;

    double operator()(const std::string &a, const std::string &b) {
        char error[MYSQL_ERRMSG_SIZE + 1] = {0};
        char is_null                      = 0;
        values_[0]  = const_cast<char *>(a.data());
        values_[1]  = const_cast<char *>(b.data());
        lengths_[0] = static_cast<unsigned long>(a.size());
        lengths_[1] = static_cast<unsigned long>(b.size());
        return function_(&initid_, &args_, &is_null, error);
    }

private:
    Function      function_;
    Deinit        deinit_;
    double        threshold_;
    UDF_INIT      initid_{};
    UDF_ARGS      args_{};
    Item_result   types_[3]   = {STRING_RESULT, STRING_RESULT, REAL_RESULT};
    char         *values_[3]  = {nullptr, nullptr, nullptr};
    unsigned long lengths_[3] = {0, 0, 0};
};

struct Named {
    const char *name;
    Init        init;
    Function    function;
    Deinit      deinit;
};

const Named FUNCTIONS[] = {
        {"similarity_t",     similarity_t_init,     similarity_t,     similarity_t_deinit},
        {"min_similarity_t", min_similarity_t_init, min_similarity_t, min_similarity_t_deinit},
};

/// Calls a function once, with its own init and deinit so that no state is carried between calls.
double call_once(const Named &f, const std::string &a, const std::string &b, double threshold) {
    Udf udf(f.init, f.function, f.deinit, threshold);
    return udf(a, b);
}

int failures = 0;
int checks   = 0;

void fail(const char *name, const std::string &a, const std::string &b, double threshold,
          double got, double expected, const char *what) {
    if (++failures <= 25) {
        std::printf("FAIL %s('%s', '%s', %.17g) returned %.17g; true similarity %.17g: %s\n",
                    name, a.c_str(), b.c_str(), threshold, got, expected, what);
    }
}

/// The result is >= threshold exactly when the true similarity is, and is then the true similarity.
void check_against_threshold(const Named &f, const std::string &a, const std::string &b, double threshold) {
    const double got      = call_once(f, a, b, threshold);
    const double expected = reference_similarity(a, b);
    checks++;
    if (!(got >= 0.0 && got <= 1.0)) {
        fail(f.name, a, b, threshold, got, expected, "result is not in [0, 1]");
    } else if (expected >= threshold && got != expected) {
        fail(f.name, a, b, threshold, got, expected, "should be the true similarity");
    } else if (expected < threshold && got >= threshold) {
        fail(f.name, a, b, threshold, got, expected, "should be below the threshold");
    }
}

/// The examples from the bug report. Each pair is far below its threshold.
void report_examples() {
    struct Example {
        const char *a;
        const char *b;
        double      threshold;
    };
    const Example examples[] = {
            {"abcde",      "vwxyz",      0.8},
            {"abcdefghij", "zzzzzzzzzz", 0.9},
            {"acac",       "ccbaba",     1.0 - 2.0 / 6.0},
    };
    for (const Example &e: examples) {
        for (const Named &f: FUNCTIONS) {
            const double got = call_once(f, e.a, e.b, e.threshold);
            checks++;
            if (got >= e.threshold) {
                fail(f.name, e.a, e.b, e.threshold, got, reference_similarity(e.a, e.b),
                     "should be below the threshold");
            }
        }
    }

    // After a best of 0.8, a row with similarity 0.2 must not come back as 0.8.
    Udf udf(min_similarity_t_init, min_similarity_t, min_similarity_t_deinit, 0.5);
    const double first  = udf("abcde", "abcdx");
    const double second = udf("abcde", "axxxx");
    checks += 2;
    if (first != 0.8) fail("min_similarity_t", "abcde", "abcdx", 0.5, first, 0.8, "should be the true similarity");
    if (second >= 0.8) {
        fail("min_similarity_t", "abcde", "axxxx", 0.8, second, 0.2, "should be below the best so far (0.8)");
    }
}

std::mt19937 rng(20241127);

int random_int(int low, int high) { // inclusive
    return std::uniform_int_distribution<int>(low, high)(rng);
}

std::string random_string(int length, int alphabet_size) {
    std::string s;
    for (int i = 0; i < length; i++) s += static_cast<char>('a' + random_int(0, alphabet_size - 1));
    return s;
}

/// Applies `edits` random edits to `s` without making it longer than `longest`.
std::string mutate(std::string s, int edits, int alphabet_size, int longest) {
    for (int e = 0; e < edits; e++) {
        const int kind = random_int(0, 3);
        if (kind == 0 && !s.empty()) {
            s[random_int(0, static_cast<int>(s.size()) - 1)] = static_cast<char>('a' + random_int(0, alphabet_size - 1));
        } else if (kind == 1 && !s.empty()) {
            s.erase(static_cast<size_t>(random_int(0, static_cast<int>(s.size()) - 1)), 1);
        } else if (kind == 2 && static_cast<int>(s.size()) < longest) {
            s.insert(static_cast<size_t>(random_int(0, static_cast<int>(s.size()))), 1,
                     static_cast<char>('a' + random_int(0, alphabet_size - 1)));
        } else if (s.size() >= 2) {
            const size_t i = static_cast<size_t>(random_int(0, static_cast<int>(s.size()) - 2));
            std::swap(s[i], s[i + 1]);
        }
    }
    return s;
}

/// A random pair whose longer string has length `longest`, usually close to each other.
std::pair<std::string, std::string> random_pair(int longest) {
    const int alphabet_size = random_int(2, 6);
    std::string a = random_string(longest, alphabet_size);
    std::string b = random_int(0, 4) == 0 ? random_string(random_int(0, longest), alphabet_size)
                                          : mutate(a, random_int(0, longest), alphabet_size, longest);
    if (random_int(0, 1) == 0) std::swap(a, b);
    return {a, b};
}

void threshold_tests() {
    for (int longest = 1; longest <= 40; longest++) {
        std::vector<double> thresholds{0.8, 0.9, 0.75};
        for (int k = 0; k <= longest; k++) {
            thresholds.push_back(1.0 - static_cast<double>(k) / static_cast<double>(longest));
        }
        for (double threshold: thresholds) {
            for (int trial = 0; trial < 12; trial++) {
                const auto pair = random_pair(longest);
                for (const Named &f: FUNCTIONS) check_against_threshold(f, pair.first, pair.second, threshold);
            }
        }
    }
}

/// `min_similarity_t` over many rows after a single init.
void running_best_tests() {
    for (double initial: {0.0, 0.5, 0.75, 0.8, 0.9}) {
        for (int sequence = 0; sequence < 200; sequence++) {
            const int         alphabet_size = random_int(2, 5);
            const std::string query         = random_string(random_int(1, 30), alphabet_size);
            Udf               udf(min_similarity_t_init, min_similarity_t, min_similarity_t_deinit, initial);
            double            best          = initial;

            for (int row = 0; row < 60; row++) {
                const int   longest = random_int(1, 40);
                std::string subject = random_int(0, 3) == 0
                                      ? random_string(random_int(1, longest), alphabet_size)
                                      : mutate(query, random_int(0, 8), alphabet_size, longest);
                const double expected = reference_similarity(query, subject);
                const double got      = udf(query, subject);
                checks++;
                if (expected < best && got >= best) {
                    fail("min_similarity_t (running)", query, subject, best, got, expected,
                         "should be below the best similarity so far");
                } else if (expected >= best && got != expected) {
                    fail("min_similarity_t (running)", query, subject, best, got, expected,
                         "should be the true similarity");
                }
                best = std::max(best, expected);
            }
        }
    }
}

} // namespace

int main() {
    report_examples();
    threshold_tests();
    running_best_tests();

    if (failures > 0) {
        std::printf("%d of %d checks failed.\n", failures, checks);
        return 1;
    }
    std::printf("All %d similarity threshold checks passed.\n", checks);
    return 0;
}
