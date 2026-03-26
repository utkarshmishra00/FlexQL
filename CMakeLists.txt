cmake_minimum_required(VERSION 3.10)
project(FlexQL VERSION 1.0 LANGUAGES CXX)

# Require C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Enable compiler warnings for strictness
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")

# --- NEW: Find the system's threading library (pthreads) ---
find_package(Threads REQUIRED)

# Tell CMake where to look for header files
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/parser
    ${CMAKE_SOURCE_DIR}/storage
    ${CMAKE_SOURCE_DIR}/index
    ${CMAKE_SOURCE_DIR}/cache
    ${CMAKE_SOURCE_DIR}/concurrency
    ${CMAKE_SOURCE_DIR}/network
    ${CMAKE_SOURCE_DIR}/utils
)

add_library(flexql SHARED client/api.cpp)
# --- TARGETS ---

# 1. The Server Daemon
add_executable(flexqld server/main.cpp)
# --- NEW: Link the threading library to the server ---
target_link_libraries(flexqld PRIVATE Threads::Threads)

# 2. The Client REPL
add_executable(flexql-cli client/main.cpp)

# 3.
target_link_libraries(flexql-cli PRIVATE flexql)

# 4. Performance Testing Suite
add_executable(perf_test tests/perf_test.cpp)
target_link_libraries(perf_test PRIVATE flexql)

add_executable(benchmark_flexql tests/benchmark_flexql.cpp)
target_link_libraries(benchmark_flexql PRIVATE flexql Threads::Threads)