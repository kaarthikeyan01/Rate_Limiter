#include <gtest/gtest.h>
#include "ratelimiter/sliding_window_log_limiter.h"

using rl::SlidingWindowLogLimiter;

TEST(SlidingWindowLog, AllowsUpToLimitThenRejects) {
    SlidingWindowLogLimiter limiter(3, 1000);

    auto r1 = limiter.allow("alice", 0);
    auto r2 = limiter.allow("alice", 100);
    auto r3 = limiter.allow("alice", 200);
    auto r4 = limiter.allow("alice", 300);

    EXPECT_TRUE(r1.allowed);
    EXPECT_EQ(r1.remaining, 2);
    EXPECT_TRUE(r2.allowed);
    EXPECT_EQ(r2.remaining, 1);
    EXPECT_TRUE(r3.allowed);
    EXPECT_EQ(r3.remaining, 0);
    EXPECT_FALSE(r4.allowed);
    EXPECT_EQ(r4.retryAfterMs, 700);  // oldest request (t=0) leaves at 1000; now is 300
}

TEST(SlidingWindowLog, RequestsExpireExactlyAtWindowBoundary) {
    SlidingWindowLogLimiter limiter(3, 1000);
    limiter.allow("alice", 0);
    limiter.allow("alice", 100);
    limiter.allow("alice", 200);

    EXPECT_FALSE(limiter.allow("alice", 999).allowed);   // t=0 is still inside the window
    EXPECT_TRUE(limiter.allow("alice", 1000).allowed);   // t=0 has just left it
    EXPECT_FALSE(limiter.allow("alice", 1000).allowed);  // log is [100, 200, 1000], full again
}

TEST(SlidingWindowLog, ClientsAreIndependent) {
    SlidingWindowLogLimiter limiter(1, 1000);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 1).allowed);
    EXPECT_TRUE(limiter.allow("bob", 1).allowed);  // bob has his own log
}

TEST(SlidingWindowLog, BlocksTheBoundaryBurstThatFixedWindowAllows) {
    SlidingWindowLogLimiter limiter(3, 1000);

    for (int i = 0; i < 3; ++i) EXPECT_TRUE(limiter.allow("alice", 999).allowed);
    // A fixed window would start a fresh count at t=1000. The log still sees all three.
    for (int i = 0; i < 3; ++i) EXPECT_FALSE(limiter.allow("alice", 1000).allowed);
    // They only expire once a full window has passed since t=999.
    EXPECT_TRUE(limiter.allow("alice", 1999).allowed);
}

TEST(SlidingWindowLog, RejectedRequestsAreNotRecorded) {
    SlidingWindowLogLimiter limiter(1, 1000);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 500).allowed);
    EXPECT_FALSE(limiter.allow("alice", 900).allowed);
    // If rejections were logged, the t=900 entry would still block this request.
    EXPECT_TRUE(limiter.allow("alice", 1000).allowed);
}