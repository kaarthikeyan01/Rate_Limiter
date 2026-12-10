cmake_minimum_required(VERSION 3.20)
project(HPRateLimiter CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Your limiter code, built as a library
add_library(ratelimiter src/fixed_window_limiter.cpp)
target_include_directories(ratelimiter PUBLIC include)

# GoogleTest, downloaded automatically by CMake
include(FetchContent)
FetchContent_Declare(googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(googletest)

# Tests
enable_testing()

add_executable(fixed_limiter_tests tests/fixed_limiter_tests.cpp)
target_link_libraries(fixed_limiter_tests PRIVATE ratelimiter GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(fixed_limiter_tests)