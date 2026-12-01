/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests the `min_` functions with a different limit (or threshold) on each row of a query, as when the limit
comes from a column:

    min_edit_dist, min_edit_dist_t, min_similarity_t

Within a query each of them keeps the best result it has returned exactly so far: the smallest distance S, or
the largest similarity P. A row's result must be

  - for the distance functions, with this row's limit k: the distance d if d <= min(k, S), and otherwise a
    number greater than min(k, S);
  - for min_similarity_t, with this row's threshold t: the similarity s = 1 - d/(length of the longer string)
    if s >= max(t, P), and otherwise a number less than max(t, P);

and only an exact result may change S or P. A row that is farther away than its own limit must not lower S to
that limit, or a later row that is within a larger limit of its own would get a number below its distance.

The queries are a few named sequences and many random ones, compared with a full-matrix reference.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/common.h"

UDF_SIGNATURES(min_edit_dist)
UDF_SIGNATURES(min_edit_dist_t)
UDF_SIGNATURES_TYPE(min_similarity_t, double)

namespace {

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

/// One query: `_init` once, the row function once per `row`, `_deinit` at the end, as MySQL does.
template<typename Return, typename Third>
class Query {
public:
    using Init     = int (*)(UDF_INIT *, UDF_ARGS *, char *);
    using Function = Return (*)(UDF_INIT *, UDF_ARGS *, char *, char *);
    using Deinit   = void (*)(UDF_INIT *);

    Query(Init init, Function function, Deinit deinit, Item_result third_type)
        : function_(function), deinit_(deinit) {
        types_[0] = STRING_RESULT;
        types_[1] = STRING_RESULT;
        types_[2] = third_type;
        args_.arg_count = 3;
        args_.arg_type  = types_;
        args_.args      = values_;
        args_.lengths   = lengths_;

        char message[MYSQL_ERRMSG_SIZE + 1] = {0};
        if (init(&initid_, &args_, message) != 0) {
            std::printf("init failed: %s\n", message);
            std::exit(2);
        }
    }

    ~Query() { deinit_(&initid_); }

    Query(const Query &)            = delete;
    Query &operator=(const Query &) = delete;

    double row(const std::string &a, const std::string &b, Third third) {
        values_[0]  = const_cast<char *>(a.data());
        values_[1]  = const_cast<char *>(b.data());
        values_[2]  = reinterpret_cast<char *>(&third_);
        lengths_[0] = static_cast<unsigned long>(a.size());
        lengths_[1] = static_cast<unsigned long>(b.size());
        lengths_[2] = sizeof(Third);
        third_      = third;

        char is_null = 0;
        char error   = 0;
        const double value = static_cast<double>(function_(&initid_, &args_, &is_null, &error));
        if (is_null || error) {
            std::printf("unexpected NULL or error\n");
            std::exit(2);
        }
        return value;
    }

private:
    Function      function_;
    Deinit        deinit_;
    UDF_INIT      initid_{};
    UDF_ARGS      args_{};
    Item_result   types_[3]{};
    char         *values_[3]{};
    unsigned long lengths_[3]{};
    Third         third_{};
};

int failures = 0;
int checks   = 0;

void report(const char *name, int query, int row, const std::string &a, const std::string &b, double third,
            double got, const char *want) {
    if (++failures <= 20) {
        std::printf("FAIL %s, query %d row %d: ('%s', '%s', %g) returned %g, expected %s\n",
                    name, query, row, a.c_str(), b.c_str(), third, got, want);
    }
}

struct DistanceRow { std::string a; std::string b; long long limit; };
/// The threshold is numerator/denominator.
struct SimilarityRow { std::string a; std::string b; long long numerator; long long denominator; };

/// Runs one query of `min_edit_dist` or `min_edit_dist_t` and checks every row against the model above.
template<typename Make>
void check_distance_query(const char *name, Make make, bool transpositions, const std::vector<DistanceRow> &rows,
                          int query_number) {
    auto query = make();
    long long best = LLONG_MAX; // S: the smallest distance returned exactly so far
    int row_number = 0;
    for (const DistanceRow &row: rows) {
        row_number++;
        const double got      = query.row(row.a, row.b, row.limit);
        const long long bound = std::min(row.limit, best);
        const int distance    = reference_distance(row.a, row.b, transpositions);
        checks++;
        if (distance <= bound) {
            if (got != distance) {
                char want[64];
                std::snprintf(want, sizeof want, "the distance, %d", distance);
                report(name, query_number, row_number, row.a, row.b, static_cast<double>(row.limit), got, want);
            }
            best = distance;
        } else if (!(got > static_cast<double>(bound))) {
            char want[64];
            std::snprintf(want, sizeof want, "more than %lld (distance %d)", bound, distance);
            report(name, query_number, row_number, row.a, row.b, static_cast<double>(row.limit), got, want);
        }
    }
}

/// Runs one query of `min_similarity_t` and checks every row against the model above. The strings are not
/// empty. Which similarities are at least the threshold is decided with fractions, so that it does not depend on
/// how the compiler rounds.
void check_similarity_query(const std::vector<SimilarityRow> &rows, int query_number) {
    const char *name = "min_similarity_t";
    Query<double, double> query(min_similarity_t_init, min_similarity_t, min_similarity_t_deinit, REAL_RESULT);
    // P, the largest similarity returned exactly so far, as a fraction and as the value returned.
    long long best_numerator = 0, best_denominator = 1;
    double    best_value     = 0.0;
    int row_number = 0;
    for (const SimilarityRow &row: rows) {
        row_number++;
        const double threshold = static_cast<double>(row.numerator) / static_cast<double>(row.denominator);
        const double got       = query.row(row.a, row.b, threshold);

        // The larger of the threshold and P, as a fraction and as a double.
        long long bound_numerator = row.numerator, bound_denominator = row.denominator;
        if (best_numerator * bound_denominator > bound_numerator * best_denominator) {
            bound_numerator   = best_numerator;
            bound_denominator = best_denominator;
        }
        const double bound = std::max(threshold, best_value);

        // The similarity is (longest - distance)/longest.
        const long long longest  = static_cast<long long>(std::max(row.a.size(), row.b.size()));
        const long long distance = reference_distance(row.a, row.b, true);
        const double similarity  = 1.0 - static_cast<double>(distance) / static_cast<double>(longest);
        checks++;
        if ((longest - distance) * bound_denominator >= bound_numerator * longest) {
            if (std::fabs(got - similarity) > 1e-12) {
                char want[64];
                std::snprintf(want, sizeof want, "the similarity, %g", similarity);
                report(name, query_number, row_number, row.a, row.b, threshold, got, want);
            }
            best_numerator   = longest - distance;
            best_denominator = longest;
            best_value       = got;
        } else if (!(got < bound)) {
            char want[64];
            std::snprintf(want, sizeof want, "less than %g (similarity %g)", bound, similarity);
            report(name, query_number, row_number, row.a, row.b, threshold, got, want);
        }
    }
}

#define DISTANCE_QUERY(name) \
    [] { return Query<long long, long long>(name##_init, name, name##_deinit, INT_RESULT); }

/// The first row is farther away than its limit of 0. The second is within its limit of 4 and the closest so
/// far, so it must return its distance, 2. min_edit_dist_t used to return 1.
void named_distance_queries() {
    const std::vector<DistanceRow> rows = {{"b", "a", 0}, {"a", "aba", 4}};
    check_distance_query("min_edit_dist", DISTANCE_QUERY(min_edit_dist), false, rows, 0);
    check_distance_query("min_edit_dist_t", DISTANCE_QUERY(min_edit_dist_t), true, rows, 0);
}

/// The first row is less similar than its threshold of 0.95. The second is above its threshold of 0.1 and the
/// most similar so far, so it must return its similarity, 0.5 (it used to return 0.75), and the third, with
/// similarity 0, must return less than 0.5 (it used to return 0.9).
void named_similarity_queries() {
    const std::vector<SimilarityRow> rows = {{"abcdefghijklmnopq", "abcdefghijklmnopz", 95, 100},
                                             {"abcd", "abxy", 10, 100},
                                             {std::string(20, 'a'), std::string(20, 'b'), 10, 100}};
    check_similarity_query(rows, 0);
}

/// A small, portable pseudo-random generator, so that every platform runs the same queries.
class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed) {}
    int below(int n) {
        state_ = state_ * 1664525u + 1013904223u;
        return static_cast<int>((state_ >> 8) % static_cast<std::uint32_t>(n));
    }

private:
    std::uint32_t state_;
};

/// A string of 1 to 7 letters over {a, b, c}. Empty strings are left out: they are tested in null_empty_tests.
std::string random_string(Random &random) {
    std::string s(static_cast<size_t>(1 + random.below(7)), 'a');
    for (char &c: s) c = static_cast<char>('a' + random.below(3));
    return s;
}

void random_queries() {
    Random random(20261129u);
    for (int query = 1; query <= 3000; query++) {
        std::vector<DistanceRow> distance_rows;
        std::vector<SimilarityRow> similarity_rows;
        for (int row = 0; row < 20; row++) {
            const std::string a = random_string(random);
            const std::string b = random_string(random);
            distance_rows.push_back({a, b, random.below(6)});
            // A threshold of 0, 1/8, ..., 1: these are exact as doubles.
            similarity_rows.push_back({a, b, random.below(9), 8});
        }
        check_distance_query("min_edit_dist", DISTANCE_QUERY(min_edit_dist), false, distance_rows, query);
        check_distance_query("min_edit_dist_t", DISTANCE_QUERY(min_edit_dist_t), true, distance_rows, query);
        check_similarity_query(similarity_rows, query);
    }
}

} // namespace

int main() {
    named_distance_queries();
    named_similarity_queries();
    random_queries();

    if (failures > 0) {
        std::printf("%d of %d checks failed.\n", failures, checks);
        return 1;
    }
    std::printf("All %d checks with a different limit on each row passed.\n", checks);
    return 0;
}
