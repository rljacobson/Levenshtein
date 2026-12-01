# root directory CMakeLists.txt
cmake_minimum_required(VERSION 3.14)

project(Levenshtein)

# We use C++17 features.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED YES)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(MSVC)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W3")
else()
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Ofast -Wall -pedantic -Wextra")
endif()

# Dynamic linking of shared libraries at runtime.
add_definitions("-DHAVE_DLOPEN")

# START CONFIGURATION
#
# The options below can be set on the command line, for example
#     cmake -DBUFFER_SIZE=8192 -DBAD_MAX_POLICY=RETURN_NULL_ON_BAD_MAX ..

# The size of the work buffer, as a number of ints (4 bytes each), not bytes. It limits the length of
# the strings that can be compared: for a longest string of m bytes, edit_dist, bounded_edit_dist and
# min_edit_dist need m+1 ints, and the functions that count transpositions (the _t functions,
# including the similarity functions) need 2(m+1). Longer strings are handled by
# BUFFER_EXCEEDED_POLICY. Values above 16384 (64 KB) are treated as 16384; the smallest is 2.
# Smaller is generally not faster. This is the wrong tool for the job if you are using it for
# strings that large.
set(BUFFER_SIZE 4096 CACHE STRING "Buffer size as a number of ints (not bytes). Limits the length of the strings that can be compared.")
if(NOT BUFFER_SIZE MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "BUFFER_SIZE must be a positive whole number of ints, not '${BUFFER_SIZE}'.")
endif()
# The functions that count transpositions keep two rows of the buffer, so 1 would leave them no room at all.
if(BUFFER_SIZE LESS 2)
    message(FATAL_ERROR "BUFFER_SIZE must be at least 2, not ${BUFFER_SIZE}.")
endif()

# The policy for handling a negative max edit distance.
set(BAD_MAX_POLICIES RETURN_ZERO_ON_BAD_MAX RETURN_NULL_ON_BAD_MAX)
set(BAD_MAX_POLICY RETURN_ZERO_ON_BAD_MAX CACHE STRING "Policy for a negative max edit distance: ${BAD_MAX_POLICIES}")
set_property(CACHE BAD_MAX_POLICY PROPERTY STRINGS ${BAD_MAX_POLICIES})
if(NOT BAD_MAX_POLICY IN_LIST BAD_MAX_POLICIES)
    message(FATAL_ERROR "Unknown BAD_MAX_POLICY '${BAD_MAX_POLICY}'. Use one of: ${BAD_MAX_POLICIES}")
endif()

# The policy for handling strings that require a buffer size greater than the allocated buffer.
# TRUNCATE_ON_BUFFER_EXCEEDED truncates the strings to fit within the buffer.
set(BUFFER_EXCEEDED_POLICIES TRUNCATE_ON_BUFFER_EXCEEDED RETURN_ZERO_ON_BUFFER_EXCEEDED RETURN_NULL_ON_BUFFER_EXCEEDED)
set(BUFFER_EXCEEDED_POLICY TRUNCATE_ON_BUFFER_EXCEEDED CACHE STRING "Policy for strings too long for the buffer: ${BUFFER_EXCEEDED_POLICIES}")
set_property(CACHE BUFFER_EXCEEDED_POLICY PROPERTY STRINGS ${BUFFER_EXCEEDED_POLICIES})
if(NOT BUFFER_EXCEEDED_POLICY IN_LIST BUFFER_EXCEEDED_POLICIES)
    message(FATAL_ERROR "Unknown BUFFER_EXCEEDED_POLICY '${BUFFER_EXCEEDED_POLICY}'. Use one of: ${BUFFER_EXCEEDED_POLICIES}")
endif()

# The source tests for these names with #ifdef. Applies to the library and the tests.
add_compile_definitions(${BAD_MAX_POLICY} ${BUFFER_EXCEEDED_POLICY})

# Building the tests downloads GoogleTest, which needs git and network access.
option(BUILD_TESTING "Build the tests and the benchmark" ON)

# If you know the plugin directory of your MySQL installation, you can uncomment
# the following line and set it here. Otherwise, we attempt to get the path by
# executing `mysql_config --include`.
#set(MYSQL_PLUGIN_DIR "/opt/homebrew/opt/mysql/lib/plugin/")

# Likewise for the location of `mysql.h`, the MySQL include directory.
#set(MYSQL_INCLUDE "/opt/homebrew/include/mysql/")

# Use this file for a list of words for testing/benchmarking.
set(WORDS_FILE ${CMAKE_CURRENT_SOURCE_DIR}/tests/taxanames)
#set(WORDS_FILE "/usr/share/dict/words")

# END CONFIGURATION


# MySQL Include Directory
if(NOT MYSQL_INCLUDE)
    execute_process(COMMAND mysql_config --include
            OUTPUT_VARIABLE MYSQL_INCLUDE
            OUTPUT_STRIP_TRAILING_WHITESPACE)

    # Windows has no `mysql_config`. Look in the default install location and
    # take the newest version found there.
    if(WIN32 AND NOT MYSQL_INCLUDE)
        file(GLOB MYSQL_INCLUDE_CANDIDATES "C:/Program Files/MySQL/MySQL Server */include")
        if(MYSQL_INCLUDE_CANDIDATES)
            list(SORT MYSQL_INCLUDE_CANDIDATES)
            list(GET MYSQL_INCLUDE_CANDIDATES -1 MYSQL_INCLUDE)
        endif()
    endif()
endif()

# MYSQL_INCLUDE is either a directory or compiler flags as printed by
# `mysql_config --include` ("-I/some/dir", possibly more than one).
if(MYSQL_INCLUDE MATCHES "^-")
    separate_arguments(MYSQL_INCLUDE_FLAGS NATIVE_COMMAND "${MYSQL_INCLUDE}")
    foreach(MYSQL_INCLUDE_FLAG ${MYSQL_INCLUDE_FLAGS})
        if(MYSQL_INCLUDE_FLAG MATCHES "^-I(.+)$")
            include_directories("${CMAKE_MATCH_1}")
        else()
            add_compile_options("${MYSQL_INCLUDE_FLAG}")
        endif()
    endforeach()
elseif(MYSQL_INCLUDE)
    file(TO_CMAKE_PATH "${MYSQL_INCLUDE}" MYSQL_INCLUDE_DIR)
    include_directories("${MYSQL_INCLUDE_DIR}")
endif()
message(STATUS "CXX_FLAGS: ${CMAKE_CXX_FLAGS}")

# Determine MYSQL_PLUGIN_DIR using mysql_config
if(NOT MYSQL_PLUGIN_DIR)
    if(INSTALL_PLUGINDIR)
        set(MYSQL_PLUGIN_DIR ${INSTALL_PLUGINDIR})
    else()
        # Note: `mysql_config` must be in the PATH for this to work.
        execute_process(COMMAND mysql_config --plugindir
                OUTPUT_VARIABLE MYSQL_PLUGIN_DIR
                OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()

    # Windows has no `mysql_config`. Look in the default install location.
    if(WIN32 AND NOT MYSQL_PLUGIN_DIR)
        file(GLOB MYSQL_PLUGIN_DIR_CANDIDATES "C:/Program Files/MySQL/MySQL Server */lib/plugin")
        if(MYSQL_PLUGIN_DIR_CANDIDATES)
            list(SORT MYSQL_PLUGIN_DIR_CANDIDATES)
            list(GET MYSQL_PLUGIN_DIR_CANDIDATES -1 MYSQL_PLUGIN_DIR)
        endif()
    endif()
endif()
if(MYSQL_PLUGIN_DIR)
    file(TO_CMAKE_PATH "${MYSQL_PLUGIN_DIR}" MYSQL_PLUGIN_DIR)
endif()


# Report configured values.
message(STATUS "Configured BUFFER_SIZE: ${BUFFER_SIZE}")

if(MYSQL_PLUGIN_DIR)
    message(STATUS "Configured MYSQL_PLUGIN_DIR: ${MYSQL_PLUGIN_DIR}")
else()
    message(STATUS "MYSQL_PLUGIN_DIR is not set; installation will likely fail.")
endif()

if(MYSQL_INCLUDE)
    message(STATUS "Configured MYSQL_INCLUDE: ${MYSQL_INCLUDE}")
else()
    message(STATUS "MYSQL_INCLUDE is not set; building will likely fail.")
endif()

message(STATUS "Configured WORDS_FILE for testing/benchmark: ${WORDS_FILE}")

# Report selected policies
message(STATUS "Policy for handling negative max edit distance (BAD_MAX_POLICY): ${BAD_MAX_POLICY}")
message(STATUS "Policy for handling buffer size exceeded (BUFFER_EXCEEDED_POLICY): ${BUFFER_EXCEEDED_POLICY}")
message(STATUS "BUILD_TESTING: ${BUILD_TESTING}")


# Add subdirectories
add_subdirectory(src)
if(BUILD_TESTING)
    # Lets `ctest` find the tests defined in the tests directory.
    enable_testing()
    add_subdirectory(tests)
endif()
