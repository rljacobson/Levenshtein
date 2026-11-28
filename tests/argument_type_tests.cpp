/*
Copyright (C) 2024 Robert Jacobson
Distributed under the MIT License. See License.txt for details.

Tests which argument types `similarity_t` and `min_similarity_t` accept for their third argument,
the similarity.

MySQL passes a literal such as `0.5` as DECIMAL_RESULT and `1` as INT_RESULT. Both functions must
accept these as well as REAL_RESULT, and must ask MySQL to convert the value to a double, because
that is how they read it. A string must still be rejected.

This file needs neither GoogleTest nor Boost. It exits with a nonzero status if any check fails.
*/

#include <cstdio>

#include "../src/common.h"

UDF_SIGNATURES_TYPE(similarity_t, double)
UDF_SIGNATURES_TYPE(min_similarity_t, double)

namespace {

int failures = 0;

void check(bool condition, const char *function, const char *type, const char *what) {
    if (condition) return;
    failures++;
    std::printf("FAILED: %s with a %s third argument: %s\n", function, type, what);
}

template <typename Init, typename Deinit>
void test_function(const char *function, Init init, Deinit deinit) {
    struct Case { Item_result type; const char *name; bool accepted; };
    const Case cases[] = {
            {REAL_RESULT,    "REAL",    true},
            {DECIMAL_RESULT, "DECIMAL", true},
            {INT_RESULT,     "INT",     true},
            {STRING_RESULT,  "STRING",  false},
    };

    for (const Case &c : cases) {
        UDF_INIT initid{};
        UDF_ARGS args{};
        Item_result types[3] = {STRING_RESULT, STRING_RESULT, c.type};
        char message[MYSQL_ERRMSG_SIZE] = {0};
        args.arg_count = 3;
        args.arg_type  = types;

        const int result = init(&initid, &args, message);

        if (c.accepted) {
            check(result == 0, function, c.name, "rejected, but it should be accepted");
            check(types[2] == REAL_RESULT, function, c.name, "not converted to REAL_RESULT");
        } else {
            check(result != 0, function, c.name, "accepted, but it should be rejected");
        }
        if (result == 0) deinit(&initid);
    }
}

} // namespace

int main() {
    test_function("similarity_t", similarity_t_init, similarity_t_deinit);
    test_function("min_similarity_t", min_similarity_t_init, min_similarity_t_deinit);

    if (failures > 0) {
        std::printf("%d checks failed.\n", failures);
        return 1;
    }
    std::printf("All argument type tests passed.\n");
    return 0;
}
