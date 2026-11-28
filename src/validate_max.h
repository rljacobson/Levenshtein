/*
Validate max distance and update.
This code is common to algorithms with limits.

Before including this file, declare `int max` and set it to the largest limit the algorithm accepts.
This file reads the third argument and lowers `max` to it.

In the row function `error` points to a single byte that MySQL uses as a flag, so nothing here
writes a message to it. Setting it would also make MySQL return NULL for this row and every later
row of the query.
*/

    // A NULL limit gives a NULL result, as with any SQL function. `_init` sets `maybe_null`.
    if (args->args[2] == nullptr) {
        *is_null = 1;
        return 0;
    }
    {
        // Compare as long long before narrowing to int, so that a limit such as 2^32 does not wrap.
        const long long user_max = *(reinterpret_cast<long long *>(args->args[2]));
        if (user_max < 0) {
            // We can either return 0 or return null if given a bad max edit distance. This policy is configurable
            // in CMakeLists.txt.
#ifndef RETURN_ZERO_ON_BAD_MAX
            *is_null = 1;
#endif
            return 0;
        }
        max = static_cast<int>(std::min(user_max, static_cast<long long>(max)));
    }
