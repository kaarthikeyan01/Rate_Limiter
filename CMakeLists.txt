cmake_minimum_required(VERSION 3.20)
project(HPRateLimiter CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Needed by anything that uses std::thread
find_package(Threads REQUIRED)

# Limiter code, built once as a library
add_library(ratelimiter
  src/fixed_window_limiter.cpp
  src/sliding_window_log_limiter.cpp
  src/sliding_window_counter_limiter.cpp
  src/token_bucket_limiter.cpp)
target_include_directories(ratelimiter PUBLIC include)

# Redis-backed limiter, kept in its own library so programs that do not
# use Redis do not have to link hiredis.
# find_library searches the usual system folders for libhiredis and stores
# its location in HIREDIS_LIB.
find_library(HIREDIS_LIB hiredis REQUIRED)

add_library(ratelimiter_redis src/redis_token_bucket_limiter.cpp)
target_link_libraries(ratelimiter_redis PUBLIC ratelimiter ${HIREDIS_LIB} Threads::Threads)

# GoogleTest, downloaded by CMake
include(FetchContent)
FetchContent_Declare(googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

# One test program per area
add_executable(fixed_limiter_tests tests/fixed_limiter_tests.cpp)
target_link_libraries(fixed_limiter_tests PRIVATE ratelimiter GTest::gtest_main)
gtest_discover_tests(fixed_limiter_tests)

add_executable(sliding_window_log_test tests/sliding_window_log_test.cpp)
target_link_libraries(sliding_window_log_test PRIVATE ratelimiter GTest::gtest_main)
gtest_discover_tests(sliding_window_log_test)

add_executable(sliding_window_counter_test tests/sliding_window_counter_test.cpp)
target_link_libraries(sliding_window_counter_test PRIVATE ratelimiter GTest::gtest_main)
gtest_discover_tests(sliding_window_counter_test)

add_executable(token_bucket_test tests/token_bucket_test.cpp)
target_link_libraries(token_bucket_test PRIVATE ratelimiter GTest::gtest_main)
gtest_discover_tests(token_bucket_test)

add_executable(comparison_test tests/comparison_test.cpp)
target_link_libraries(comparison_test PRIVATE ratelimiter GTest::gtest_main)
gtest_discover_tests(comparison_test)

# Concurrency tests: many threads hitting locked and sharded limiters
add_executable(thread_safety_test tests/thread_safety_test.cpp)
target_link_libraries(thread_safety_test PRIVATE ratelimiter GTest::gtest_main Threads::Threads)
gtest_discover_tests(thread_safety_test)

add_executable(sharded_limiter_test tests/sharded_limiter_test.cpp)
target_link_libraries(sharded_limiter_test PRIVATE ratelimiter GTest::gtest_main Threads::Threads)
gtest_discover_tests(sharded_limiter_test)

add_executable(redis_limiter_test tests/redis_limiter_test.cpp)
target_link_libraries(redis_limiter_test PRIVATE ratelimiter_redis GTest::gtest_main)
gtest_discover_tests(redis_limiter_test)

# The race demo and the benchmark (not registered with ctest)
add_executable(race_demo demo/demo.cpp)
target_link_libraries(race_demo PRIVATE ratelimiter Threads::Threads)

add_executable(bench bench/bench.cpp)
target_link_libraries(bench PRIVATE ratelimiter Threads::Threads)