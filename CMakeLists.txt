# root directory CMakeLists.txt
cmake_minimum_required(VERSION 3.10)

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

# Modify the following to set the buffer size to something other than the given
# default. Smaller is generally not faster. Make this twice your largest string.
# There is a hard max set at ~16KB. This is the wrong tool for the job if you
# are using it for strings that large.
set(BUFFER_SIZE 4096)
#set(BUFFER_SIZE 256)

# Select exactly one policy for handling negative max edit distance
add_compile_definitions(RETURN_ZERO_ON_BAD_MAX)
#add_compile_definitions(RETURN_NULL_ON_BAD_MAX)

# Select exactly one policy for handling strings that require a buffer size greater than the allocated buffer.
add_compile_definitions(TRUNCATE_ON_BUFFER_EXCEEDED) # Truncates the strings to fit within the buffer.
#add_compile_definitions(RETURN_ZERO_ON_BUFFER_EXCEEDED)
#add_compile_definitions(RETURN_NULL_ON_BUFFER_EXCEEDED)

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
if(RETURN_ZERO_ON_BAD_MAX)
    message(STATUS "Policy for handling negative max edit distance: RETURN_ZERO_ON_BAD_MAX")
elseif(RETURN_NULL_ON_BAD_MAX)
    message(STATUS "Policy for handling negative max edit distance: RETURN_NULL_ON_BAD_MAX")
endif()

if(TRUNCATE_ON_BUFFER_EXCEEDED)
    message(STATUS "Policy for handling buffer size exceeded: TRUNCATE_ON_BUFFER_EXCEEDED")
elseif(RETURN_ZERO_ON_BUFFER_EXCEEDED)
    message(STATUS "Policy for handling buffer size exceeded: RETURN_ZERO_ON_BUFFER_EXCEEDED")
elseif(RETURN_NULL_ON_BUFFER_EXCEEDED)
    message(STATUS "Policy for handling buffer size exceeded: RETURN_NULL_ON_BUFFER_EXCEEDED")
endif()


# Lets `ctest` find the tests defined in the tests directory.
enable_testing()

# Add subdirectories
add_subdirectory(src)
add_subdirectory(tests)
