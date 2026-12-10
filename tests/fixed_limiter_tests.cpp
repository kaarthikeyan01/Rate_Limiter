#include <gtest/gtest.h>
#include "ratelimiter/fixed_window_limiter.h"

using rl::FixedWindowLimiter;

TEST(FixedWindow, AllowsUpToLimitThenRejects) {
    FixedWindowLimiter limiter(3, 1000);

    auto r1 = limiter.allow("alice", 0);
    auto r2 = limiter.allow("alice", 0);
    auto r3 = limiter.allow("alice", 0);
    auto r4 = limiter.allow("alice", 0);

    EXPECT_TRUE(r1.allowed);
    EXPECT_EQ(r1.remaining, 2);
    EXPECT_TRUE(r2.allowed);
    EXPECT_EQ(r2.remaining, 1);
    EXPECT_TRUE(r3.allowed);
    EXPECT_EQ(r3.remaining, 0);
    EXPECT_FALSE(r4.allowed);
}

TEST(FixedWindow, RejectedRequestReportsRetryAfter) {
    FixedWindowLimiter limiter(1, 1000);

    limiter.allow("alice", 100);
    auto r = limiter.allow("alice", 300);

    EXPECT_FALSE(r.allowed);
    EXPECT_EQ(r.retryAfterMs, 700);  // window ends at 1000, now is 300
}

TEST(FixedWindow, CountResetsInNextWindow) {
    FixedWindowLimiter limiter(1, 1000);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 999).allowed);   // same window
    EXPECT_TRUE(limiter.allow("alice", 1000).allowed);   // new window
}

TEST(FixedWindow, ClientsAreIndependent) {
    FixedWindowLimiter limiter(1, 1000);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 1).allowed);
    EXPECT_TRUE(limiter.allow("bob", 1).allowed);  // bob has his own count
}

TEST(FixedWindow, BoundaryBurstLetsDoubleTheLimitThrough) {
    FixedWindowLimiter limiter(3, 1000);

    // 3 requests at the very end of window 0...
    for (int i = 0; i < 3; ++i) EXPECT_TRUE(limiter.allow("alice", 999).allowed);
    // ...and 3 more one millisecond later, at the start of window 1.
    for (int i = 0; i < 3; ++i) EXPECT_TRUE(limiter.allow("alice", 1000).allowed);
}