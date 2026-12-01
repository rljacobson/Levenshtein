/*
The pre-algorithm code is the same for all algorithm variants. It handles
    - basic setup & initialization
    - ~trimming of common prefix/suffix~

In my benchmarks, trimming any common prefix/suffix makes no statistically significant difference.

The early exits below know the answer as a number of edits. An algorithm that returns something
else, such as a similarity, defines `PREALGORITHM_RESULT(edits, length)` before including this
file to convert the number of edits for strings of the given (longest) length to its return type.

An algorithm that keeps a running minimum between rows defines `PREALGORITHM_EXACT_EXIT(distance)` to
record the exact distance returned when one string is empty.

*/

#ifndef PREALGORITHM_RESULT
#define PREALGORITHM_RESULT(edits, length) (edits)
#endif

#ifdef CAPTURE_METRICS
    metrics.call_count++;
    Timer call_timer;
    call_timer.start();
#endif

    // A NULL string has no distance to anything, so the result is NULL, as for SQL's own functions.
    // This needs `initid->maybe_null = 1` in the `_init` function, or MySQL ignores `is_null`.
    if (!args->args[0] || !args->args[1]) {
#ifdef CAPTURE_METRICS
        metrics.total_time += call_timer.elapsed();
#endif
        *is_null = 1;
        return 0;
    }

    // Let's make some string views so we can use the STL.
    std::string_view query{args->args[0], args->lengths[0]};
    std::string_view subject{args->args[1], args->lengths[1]};

#ifdef PREALGORITHM_MAX_LENGTH
    // Each algorithm defines `PREALGORITHM_MAX_LENGTH`, the longest string its buffer can hold.
    // A longer string is handled according to the policy selected in CMakeLists.txt.
    if (query.length() > static_cast<size_t>(PREALGORITHM_MAX_LENGTH)
        || subject.length() > static_cast<size_t>(PREALGORITHM_MAX_LENGTH)) {
#ifdef CAPTURE_METRICS
        metrics.buffer_exceeded++;
#endif
#if defined(RETURN_NULL_ON_BUFFER_EXCEEDED)
#ifdef CAPTURE_METRICS
        metrics.total_time += call_timer.elapsed();
#endif
        *is_null = 1;
        return 0;
#elif defined(RETURN_ZERO_ON_BUFFER_EXCEEDED)
#ifdef CAPTURE_METRICS
        metrics.total_time += call_timer.elapsed();
#endif
        return 0;
#else
        // TRUNCATE_ON_BUFFER_EXCEEDED, the default: compare only the part of each string that fits.
        query   = query.substr(0, PREALGORITHM_MAX_LENGTH);
        subject = subject.substr(0, PREALGORITHM_MAX_LENGTH);
#endif
    }
#endif
/*
    // Skip any common prefix.
    auto prefix_mismatch = std::mismatch(subject.begin(), subject.end(), query.begin(), query.end());
    auto start_offset = static_cast<size_t>(std::distance(subject.begin(), prefix_mismatch.first));

    // If one of the strings is a prefix of the other, return the length difference.
    if (subject.length() == start_offset) {
#ifdef CAPTURE_METRICS
        metrics.total_time += call_timer.elapsed();
        metrics.exit_length_difference++;
#endif
        return int(query.length()) - int(start_offset);
    } else if (query.length() == start_offset) {
#ifdef CAPTURE_METRICS
        metrics.total_time += call_timer.elapsed();
        metrics.exit_length_difference++;
#endif
        return int(subject.length()) - int(start_offset);
    }

    // Skip any common suffix.
    auto suffix_mismatch = std::mismatch(subject.rbegin(), std::next(subject.rend(), -int(start_offset)),
                                         query.rbegin(), std::next(query.rend(), -int(start_offset)));
    auto end_offset = std::distance(subject.rbegin(), suffix_mismatch.first);

    // Extract the different part if significant.

    subject = subject.substr(start_offset, subject.length() - start_offset - end_offset);
    query = query.substr(start_offset, query.length() - start_offset - end_offset);
*/


    // Ensure 'subject' is the smaller string for efficiency
    if (query.length() < subject.length()) {
        std::swap(subject, query);
    }

    const int n = static_cast<int>(subject.length()); // Cast size_type to int
    const int m = static_cast<int>(query.length()); // Cast size_type to int

#ifndef SUPPRESS_MAX_CHECK
    // Distance is at least the difference in the lengths of the strings.
    if (m-n > static_cast<int>(max)) {
#ifdef CAPTURE_METRICS
        metrics.exit_length_difference++;
        metrics.total_time += call_timer.elapsed();
#endif
        return PREALGORITHM_RESULT(max + 1, m); // Return max+1 by convention.
    }
#endif

    // It's possible we "trimmed" an entire string. This comes after the check above so that an
    // empty string compared with one longer than the limit gives max+1, like any other string.
    if(n==0) {
#ifdef CAPTURE_METRICS
        metrics.exit_length_difference++;
        metrics.total_time += call_timer.elapsed();
#endif
#ifdef PREALGORITHM_EXACT_EXIT
        // The distance m is exact here (and at most max, when the length check above ran).
        PREALGORITHM_EXACT_EXIT(m);
#endif
        return PREALGORITHM_RESULT(m, m);
    }
    // Re-initialize buffer before calculation
    std::iota(buffer, buffer + m + 1, 0);

#ifdef CAPTURE_METRICS
    Timer algorithm_timer;
    algorithm_timer.start();
#endif
#ifdef PRINT_DEBUG
    std::cout << "subject: " << subject << '\n';
    std::cout << "query:   " << query << '\n';
#ifndef SUPPRESS_MAX_CHECK
    std::cout << "max: " << max << '\n';
#endif
#endif
