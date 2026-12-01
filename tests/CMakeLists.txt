# tests/CMakeLists.txt

# Integrate Google Test

# Disable Google Test installation
set(INSTALL_GTEST OFF CACHE BOOL "Do not install GoogleTest headers")

include(FetchContent)
FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG 58d77fa8070e8cec2dc1ed015d66b454c8d78850  # release-1.12.1, pinned to the commit because a tag can be moved
)

# Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

# Define algorithm variables with default values
set(ALGORITHM "edit_dist_t_2d")

set(WORDS_PATH "/usr/share/dict/words" CACHE STRING "Path to the word list file.")
# The same buffer size as the library (BUFFER_SIZE in the top-level CMakeLists.txt).
set(DAMLEV_BUFFER_SIZE ${BUFFER_SIZE})

# ===============================
# Executable Definitions
# ==============================

add_executable(unittest
        ${CMAKE_CURRENT_SOURCE_DIR}/comparetests.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/edit_operations.cpp
        ../src/edit_dist.cpp
        ../src/bounded_edit_dist.cpp
        print_matrix.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/metrics.cpp
)
target_compile_definitions(unittest PRIVATE
        ALGORITHM_A=edit_dist
        ALGORITHM_A_COUNT=2
        ALGORITHM_B=bounded_edit_dist
        ALGORITHM_B_COUNT=3
        DAMLEV_BUFFER_SIZE=${BUFFER_SIZE}
        WORDS_PATH="${WORDS_PATH}"
        CAPTURE_METRICS
)
target_include_directories(unittest PRIVATE
#        ${PROJECT_SOURCE_DIR}/src/algorithms
        ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(unittest PRIVATE
        gtest_main
)


# Checks which argument types the similarity functions accept. Needs neither GoogleTest nor Boost.
add_executable(argument_type_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/argument_type_tests.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(argument_type_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME argument_type_tests COMMAND argument_type_tests)


add_executable(compareoneoff
        ${CMAKE_CURRENT_SOURCE_DIR}/compareoneoff.cpp
        ../src/bounded_edit_dist.cpp
        ../src/postgres.cpp
        print_matrix.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/metrics.cpp
)
target_compile_definitions(compareoneoff PRIVATE
        ALGORITHM_A=bounded_edit_dist
        ALGORITHM_A_COUNT=3
        ALGORITHM_B=postgres
        ALGORITHM_B_COUNT=3
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
        CAPTURE_METRICS
        PRINT_DEBUG
)
target_include_directories(compareoneoff PRIVATE
        ${PROJECT_SOURCE_DIR}/src/algorithms
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# Tests for strings that are too long for the buffer. Needs neither GoogleTest nor Boost.
add_executable(long_string_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/long_string_tests.cpp
        ../src/edit_dist.cpp
        ../src/edit_dist_t.cpp
        ../src/bounded_edit_dist.cpp
        ../src/bounded_edit_dist_t.cpp
        ../src/min_edit_dist.cpp
        ../src/min_edit_dist_t.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(long_string_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME long_string_tests COMMAND long_string_tests)

# Tests all eight functions built with the smallest buffer allowed, 2, whatever BUFFER_SIZE is. Needs
# neither GoogleTest nor Boost.
add_executable(small_buffer_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/small_buffer_tests.cpp
        ../src/edit_dist.cpp
        ../src/edit_dist_t.cpp
        ../src/bounded_edit_dist.cpp
        ../src/bounded_edit_dist_t.cpp
        ../src/min_edit_dist.cpp
        ../src/min_edit_dist_t.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(small_buffer_tests PRIVATE
        DAMLEV_BUFFER_SIZE=2
)
add_test(NAME small_buffer_tests COMMAND small_buffer_tests)


add_executable(benchmark
        ${CMAKE_CURRENT_SOURCE_DIR}/benchmark.cpp
        ${DAMLEV_SOURCES}
        ../src/noop.cpp
        ../src/postgres.cpp
        print_matrix.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/edit_operations.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/metrics.cpp
)
target_compile_definitions(benchmark PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
        WORDS_PATH="${WORDS_PATH}"
#        CAPTURE_METRICS
        USE_GENERATED_WORDS # Comment this out to use words from WORDS_PATH
        EXCLUDE_PREPROCESSING_FROM_NOOP
)
if(MSVC)
    target_compile_options(benchmark PRIVATE /fp:fast)
else()
    target_compile_options(benchmark PRIVATE -O3 -ffast-math)
endif()
target_include_directories(benchmark PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)


# Tests that the similarity algorithms always return a similarity. Needs neither GoogleTest nor Boost.
add_executable(similarity_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/similarity_tests.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(similarity_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME similarity_tests COMMAND similarity_tests)


add_executable(oneoff
        ${DAMLEV_SOURCES}
        ${CMAKE_CURRENT_SOURCE_DIR}/testoneoff.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/metrics.cpp
)
target_compile_definitions(oneoff PRIVATE
        LEV_FUNCTION=min_edit_dist
        LEV_ALGORITHM_COUNT=3
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
        WORDS_PATH="${WORDS_PATH}"
        CAPTURE_METRICS
)
target_include_directories(oneoff PRIVATE
#        ${PROJECT_SOURCE_DIR}/src/algorithms
        ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(oneoff PRIVATE
        gtest_main
)


# Tests for the banded algorithms with transpositions. Compares them with a full-matrix reference on
# every pair of short strings. Needs neither GoogleTest nor Boost.
add_executable(transposition_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/transposition_tests.cpp
        ../src/bounded_edit_dist_t.cpp
        ../src/min_edit_dist_t.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(transposition_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME transposition_tests COMMAND transposition_tests)

# Tests the min_ functions with a different limit or threshold on each row of a query. Compares them with a
# full-matrix reference. Needs neither GoogleTest nor Boost.
add_executable(per_row_limit_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/per_row_limit_tests.cpp
        ../src/min_edit_dist.cpp
        ../src/min_edit_dist_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(per_row_limit_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME per_row_limit_tests COMMAND per_row_limit_tests)


# Discover and add GoogleTest. This is so we don't have to explicitly
# define all of our tests. We can just add the code and it magically
# works.
include(GoogleTest)
gtest_discover_tests(unittest)


# Tests for a bad or NULL third argument (limit or similarity threshold). Calls the row functions with a
# one-byte error flag, as MySQL does. Needs neither GoogleTest nor Boost.
add_executable(bad_argument_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/bad_argument_tests.cpp
        ../src/bounded_edit_dist.cpp
        ../src/bounded_edit_dist_t.cpp
        ../src/min_edit_dist.cpp
        ../src/min_edit_dist_t.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(bad_argument_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME bad_argument_tests COMMAND bad_argument_tests)

# Tests that a similarity threshold never lets through a pair whose similarity is below it, including
# thresholds such as 0.8 that floating-point rounding used to turn into one edit too few. Compares with
# a full-matrix reference on random pairs. Needs neither GoogleTest nor Boost.
add_executable(similarity_threshold_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/similarity_threshold_tests.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(similarity_threshold_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME similarity_threshold_tests COMMAND similarity_threshold_tests)


# Tests NULL and empty strings for all eight functions: a NULL string gives NULL, and an empty string
# respects the limit. Needs neither GoogleTest nor Boost.
add_executable(null_empty_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/null_empty_tests.cpp
        ../src/edit_dist.cpp
        ../src/edit_dist_t.cpp
        ../src/bounded_edit_dist.cpp
        ../src/bounded_edit_dist_t.cpp
        ../src/min_edit_dist.cpp
        ../src/min_edit_dist_t.cpp
        ../src/similarity_t.cpp
        ../src/min_similarity_t.cpp
)
target_compile_definitions(null_empty_tests PRIVATE
        DAMLEV_BUFFER_SIZE=${DAMLEV_BUFFER_SIZE}
)
add_test(NAME null_empty_tests COMMAND null_empty_tests)
