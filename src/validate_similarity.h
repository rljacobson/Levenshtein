/*

 Code shared by all algorithms that use similarity.

Before including this file, declare `double similarity` and set it to the smallest similarity the
algorithm accepts (0.0, or the best similarity found so far). This file reads the third argument and
raises `similarity` to it.

In the row function `error` points to a single byte that MySQL uses as a flag, so nothing here
writes a message to it. Setting it would also make MySQL return NULL for this row and every later
row of the query.
*/

    // A NULL threshold gives a NULL result, as with any SQL function. `_init` sets `maybe_null`.
    if (args->args[2] == nullptr) {
        *is_null = 1;
        return 0;
    }
    {
        const double user_similarity = *(reinterpret_cast<double *>(args->args[2]));
        // Check the argument itself, before it is combined with `similarity`. NaN and infinity are
        // rejected too, even under -Ofast (see `is_in_unit_interval` in common.h).
        if (!is_in_unit_interval(user_similarity)) {
            // We can either return 0 or return null if given a bad similarity. This policy is configurable
            // in CMakeLists.txt.
#ifndef RETURN_ZERO_ON_BAD_MAX
            *is_null = 1;
#endif
            return 0;
        }
        similarity = std::max(user_similarity, similarity);
    }
