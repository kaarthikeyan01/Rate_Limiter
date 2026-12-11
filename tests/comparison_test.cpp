#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "ratelimiter/fixed_window_limiter.h"
#include "ratelimiter/rate_limiter.h"
#include "ratelimiter/sliding_window_counter_limiter.h"
#include "ratelimiter/sliding_window_log_limiter.h"
#include "ratelimiter/token_bucket_limiter.h"

using namespace rl;

// Sends one client's requests at the given times and returns how many were allowed.
// It takes a RateLimiter&, so it works with any of the four algorithms.
static int countAllowed(RateLimiter& limiter, const std::vector<int64_t>& times) {
    int allowed = 0;
    for (int64_t t : times) {
        if (limiter.allow("alice", t).allowed) ++allowed;
    }
    return allowed;
}

TEST(Comparison, BoundaryBurst) {
    // 3 requests at the very end of one window, 3 more right after it starts.
    const std::vector<int64_t> times = {999, 999, 999, 1000, 1000, 1000};

    FixedWindowLimiter fixed(3, 1000);
    SlidingWindowLogLimiter log(3, 1000);
    SlidingWindowCounterLimiter counter(3, 1000);
    TokenBucketLimiter bucket(3, 3.0);

    EXPECT_EQ(countAllowed(fixed, times), 6);   // the loophole: double the limit
    EXPECT_EQ(countAllowed(log, times), 3);
    EXPECT_EQ(countAllowed(counter, times), 3);
    EXPECT_EQ(countAllowed(bucket, times), 3);
}

TEST(Comparison, WellBehavedTrafficIsNeverRejected) {
    // One request every 500 ms is 2 per second, under the limit of 3.
    std::vector<int64_t> times;
    for (int64_t t = 0; t < 5000; t += 500) times.push_back(t);  // 10 requests

    FixedWindowLimiter fixed(3, 1000);
    SlidingWindowLogLimiter log(3, 1000);
    SlidingWindowCounterLimiter counter(3, 1000);
    TokenBucketLimiter bucket(3, 3.0);

    EXPECT_EQ(countAllowed(fixed, times), 10);
    EXPECT_EQ(countAllowed(log, times), 10);
    EXPECT_EQ(countAllowed(counter, times), 10);
    EXPECT_EQ(countAllowed(bucket, times), 10);
}

TEST(Comparison, SustainedOverload) {
    // 50 requests over 5 seconds (10 per second) against a limit of 3 per second.
    std::vector<int64_t> times;
    for (int64_t t = 0; t < 5000; t += 100) times.push_back(t);

    FixedWindowLimiter fixed(3, 1000);
    SlidingWindowLogLimiter log(3, 1000);
    SlidingWindowCounterLimiter counter(3, 1000);
    TokenBucketLimiter bucket(3, 3.0);

    EXPECT_EQ(countAllowed(fixed, times), 15);    // 3 in each of the 5 windows
    EXPECT_EQ(countAllowed(log, times), 15);      // exactly 3 in every sliding second
    EXPECT_EQ(countAllowed(counter, times), 11);  // the estimate is stricter here

    // Bucket: starts with 3, then earns 3 per second. By t=4900 it has had at most
    // 3 + 14.7 = 17.7 tokens, so at most 17 requests. The lower bound leaves
    // room for floating-point rounding at an exact boundary.
    const int bucketAllowed = countAllowed(bucket, times);
    EXPECT_GE(bucketAllowed, 16);
    EXPECT_LE(bucketAllowed, 17);
}