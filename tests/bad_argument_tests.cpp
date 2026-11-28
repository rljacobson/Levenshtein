/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests for a bad or NULL third argument (the limit or the similarity threshold) to the six
three-argument functions:

    bounded_edit_dist, bounded_edit_dist_t, min_edit_dist, min_edit_dist_t,
    similarity_t, min_similarity_t

The row function is called the way MySQL calls it: `error` points to a single byte that MySQL uses
as a flag, and `is_null` points to another. A guard region after the error flag shows whether
anything wrote past it, without needing AddressSanitizer.

What a bad value should give is selected in CMakeLists.txt:

    RETURN_ZERO_ON_BAD_MAX  (default) return 0
    RETURN_NULL_ON_BAD_MAX  return NULL

A NULL third argument always gives NULL. Neither case may set the error flag, because MySQL would
then return NULL for that row and every later row of the query.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

#include "../src/common.h"

UDF_SIGNATURES(bounded_edit_dist)
UDF_SIGNATURES(bounded_edit_dist_t)
UDF_SIGNATURES(min_edit_dist)
UDF_SIGNATURES(min_edit_dist_t)
UDF_SIGNATURES_TYPE(similarity_t, double)
UDF_SIGNATURES_TYPE(min_similarity_t, double)

namespace {

constexpr unsigned char GUARD_BYTE = 0xA5;
constexpr size_t        GUARD_SIZE = 2 * MYSQL_ERRMSG_SIZE;

/// The one-byte error flag MySQL passes to the row function, followed by a guard region.
struct ErrorFlag {
    char          flag;
    unsigned char guard[GUARD_SIZE];
};

struct Result {
    double value;
    bool   is_null;
    char   error;
    bool   guard_intact;
};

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

        error_.flag = 0;
        std::memset(error_.guard, GUARD_BYTE, GUARD_SIZE);

        char message[MYSQL_ERRMSG_SIZE + 1] = {0};
        if (init(&initid_, &args_, message) != 0) {
            std::printf("init failed: %s\n", message);
            std::exit(2);
        }
        maybe_null_ = initid_.maybe_null;
    }

    ~Query() { deinit_(&initid_); }

    Query(const Query &)            = delete;
    Query &operator=(const Query &) = delete;

    bool maybe_null() const { return maybe_null_ != 0; }

    /// Calls the row function. `third` is nullptr for a NULL third argument.
    Result row(const std::string &a, const std::string &b, const Third *third) {
        values_[0]  = const_cast<char *>(a.data());
        values_[1]  = const_cast<char *>(b.data());
        lengths_[0] = static_cast<unsigned long>(a.size());
        lengths_[1] = static_cast<unsigned long>(b.size());
        if (third) {
            third_      = *third;
            values_[2]  = reinterpret_cast<char *>(&third_);
            lengths_[2] = sizeof(Third);
        } else {
            values_[2]  = nullptr;
            lengths_[2] = 0;
        }

        // MySQL clears the NULL flag for every row, but not the error flag.
        char is_null = 0;
        const double value = static_cast<double>(function_(&initid_, &args_, &is_null, &error_.flag));

        bool guard_intact = true;
        for (unsigned char byte: error_.guard) {
            if (byte != GUARD_BYTE) guard_intact = false;
        }
        return {value, is_null != 0, error_.flag, guard_intact};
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
    ErrorFlag     error_{};
    char          maybe_null_ = 0;
};

int failures = 0;

void fail(const char *name, const std::string &what, const Result &got) {
    failures++;
    std::printf("FAIL %s, %s: returned %g%s, error flag %d%s\n",
                name, what.c_str(), got.value, got.is_null ? " (NULL)" : "",
                static_cast<int>(got.error), got.guard_intact ? "" : ", wrote past the error flag");
}

/// The error flag is never set and nothing is written past it.
bool flags_clean(const Result &got) {
    return got.error == 0 && got.guard_intact;
}

void expect_value(const char *name, const std::string &what, const Result &got, double want) {
    if (!flags_clean(got) || got.is_null || std::fabs(got.value - want) > 1e-9) {
        fail(name, what + " (expected " + std::to_string(want) + ")", got);
    }
}

void expect_null(const char *name, const std::string &what, const Result &got) {
    if (!flags_clean(got) || !got.is_null) {
        fail(name, what + " (expected NULL)", got);
    }
}

/// The result for a bad limit or threshold, following the policy in CMakeLists.txt.
void expect_bad_value_policy(const char *name, const std::string &what, const Result &got) {
#ifdef RETURN_ZERO_ON_BAD_MAX
    expect_value(name, what, got, 0.0);
#else
    expect_null(name, what, got);
#endif
}

template<typename Return>
using Distance = Query<Return, long long>;
template<typename Return>
using Similarity = Query<Return, double>;

#define DISTANCE_QUERY(name)   Distance<long long>(name##_init, name, name##_deinit, INT_RESULT)
#define SIMILARITY_QUERY(name) Similarity<double>(name##_init, name, name##_deinit, REAL_RESULT)

// ---- Distance functions ----

template<typename Make>
void distance_tests(const char *name, Make make) {
    {
        auto query = make();
        if (!query.maybe_null()) {
            failures++;
            std::printf("FAIL %s: _init must set maybe_null, since a NULL limit gives NULL\n", name);
        }
    }

    // A limit too large for an int must count as "very large", not wrap to 0 or a negative number.
    for (long long limit: {4294967296LL, 2147483648LL, 4294967299LL, LLONG_MAX}) {
        auto query = make();
        expect_value(name, "'abc' vs 'xyz' with limit " + std::to_string(limit),
                     query.row("abc", "xyz", &limit), 3.0);
    }

    for (long long limit: {-1LL, -4294967296LL, LLONG_MIN}) {
        auto query = make();
        expect_bad_value_policy(name, "limit " + std::to_string(limit), query.row("abc", "xyz", &limit));
    }

    // A NULL limit gives NULL and the query carries on.
    {
        auto query = make();
        long long limit = 5;
        expect_null(name, "NULL limit", query.row("abc", "xyz", nullptr));
        expect_value(name, "'abc' vs 'abd' after a NULL limit", query.row("abc", "abd", &limit), 1.0);
    }
}

/// min_edit_dist and min_edit_dist_t keep the best distance so far. A bad row in the middle of a query
/// must not stop later rows from returning the right values.
template<typename Make>
void min_distance_sequence(const char *name, Make make) {
    auto query = make();
    long long five     = 5;
    long long negative = -1;
    long long huge     = 4294967296LL;

    expect_value(name, "row 1, 'abcd' vs 'abcf'", query.row("abcd", "abcf", &five), 1.0);
    expect_bad_value_policy(name, "row 2, limit -1", query.row("abc", "xyz", &negative));
    expect_null(name, "row 3, NULL limit", query.row("abc", "xyz", nullptr));
    expect_value(name, "row 4, 'abce' vs 'abcd'", query.row("abce", "abcd", &huge), 1.0);
    expect_value(name, "row 5, 'ab' vs 'ab'", query.row("ab", "ab", &five), 0.0);
}

// ---- Similarity functions ----

template<typename Make>
void similarity_tests(const char *name, Make make) {
    {
        auto query = make();
        if (!query.maybe_null()) {
            failures++;
            std::printf("FAIL %s: _init must set maybe_null, since a NULL threshold gives NULL\n", name);
        }
    }

    // The ends of [0, 1] are allowed.
    {
        auto query = make();
        double zero = 0.0;
        expect_value(name, "'abcd' vs 'abxy' with threshold 0", query.row("abcd", "abxy", &zero), 0.5);
    }
    {
        auto query = make();
        double one = 1.0;
        expect_value(name, "'abc' vs 'abc' with threshold 1", query.row("abc", "abc", &one), 1.0);
    }

    const double bad[] = {1.5, -0.5, std::numeric_limits<double>::quiet_NaN(),
                          std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    for (double threshold: bad) {
        auto query = make();
        char what[64];
        std::snprintf(what, sizeof(what), "threshold %g", threshold);
        expect_bad_value_policy(name, what, query.row("abcd", "abxy", &threshold));
    }

    {
        auto query = make();
        double half = 0.5;
        expect_null(name, "NULL threshold", query.row("abcd", "abxy", nullptr));
        expect_value(name, "'abcd' vs 'abxy' after a NULL threshold", query.row("abcd", "abxy", &half), 0.5);
    }
}

/// min_similarity_t keeps the best similarity so far. A bad threshold must be rejected even when it would
/// be hidden by that best-so-far value, and later rows must still return the right values.
void min_similarity_sequence() {
    const char *name = "min_similarity_t";
    auto query = SIMILARITY_QUERY(min_similarity_t);
    double half     = 0.5;
    double negative = -0.5;
    double above    = 1.5;
    double nan      = std::numeric_limits<double>::quiet_NaN();

    expect_value(name, "row 1, 'abcd' vs 'abcf'", query.row("abcd", "abcf", &half), 0.75);
    expect_bad_value_policy(name, "row 2, threshold -0.5", query.row("abcd", "abcf", &negative));
    expect_bad_value_policy(name, "row 3, threshold 1.5", query.row("abcd", "abcf", &above));
    expect_bad_value_policy(name, "row 4, threshold NaN", query.row("abcd", "abcf", &nan));
    expect_null(name, "row 5, NULL threshold", query.row("abcd", "abcf", nullptr));
    expect_value(name, "row 6, 'abce' vs 'abcd'", query.row("abce", "abcd", &half), 0.75);
    expect_value(name, "row 7, 'ab' vs 'ab'", query.row("ab", "ab", &half), 1.0);
}

} // namespace

int main() {
    // Print each failure at once, so that the output is not lost if a call crashes.
    std::setvbuf(stdout, nullptr, _IONBF, 0);

    distance_tests("bounded_edit_dist",   [] { return DISTANCE_QUERY(bounded_edit_dist); });
    distance_tests("bounded_edit_dist_t", [] { return DISTANCE_QUERY(bounded_edit_dist_t); });
    distance_tests("min_edit_dist",       [] { return DISTANCE_QUERY(min_edit_dist); });
    distance_tests("min_edit_dist_t",     [] { return DISTANCE_QUERY(min_edit_dist_t); });
    min_distance_sequence("min_edit_dist",   [] { return DISTANCE_QUERY(min_edit_dist); });
    min_distance_sequence("min_edit_dist_t", [] { return DISTANCE_QUERY(min_edit_dist_t); });

    similarity_tests("similarity_t",     [] { return SIMILARITY_QUERY(similarity_t); });
    similarity_tests("min_similarity_t", [] { return SIMILARITY_QUERY(min_similarity_t); });
    min_similarity_sequence();

    if (failures > 0) {
        std::printf("%d checks failed.\n", failures);
        return 1;
    }
    std::printf("All bad argument tests passed.\n");
    return 0;
}
