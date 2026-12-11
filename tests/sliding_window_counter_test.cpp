#include <gtest/gtest.h>
#include "ratelimiter/sliding_window_counter_limiter.h"

using rl::SlidingWindowCounterLimiter;

TEST(SlidingWindowCounter, AllowsUpToLimitThenRejects) {
    SlidingWindowCounterLimiter limiter(3, 1000);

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
    EXPECT_EQ(r4.retryAfterMs, 700);  // window ends at 1000; now is 300
}

TEST(SlidingWindowCounter, PreviousWindowCountsWithDecreasingWeight) {
    SlidingWindowCounterLimiter limiter(10, 1000);

    for (int i = 0; i < 8; ++i) EXPECT_TRUE(limiter.allow("alice", 500).allowed);

    // At t=1500 we are halfway through window 1, so the 8 old requests weigh 0.5 = 4.
    // That leaves room for 6 more (4 + 6 = 10). A fixed window would allow all 10.
    for (int i = 0; i < 6; ++i) EXPECT_TRUE(limiter.allow("alice", 1500).allowed);
    EXPECT_FALSE(limiter.allow("alice", 1500).allowed);
}

TEST(SlidingWindowCounter, BlocksMostOfTheBoundaryBurst) {
    SlidingWindowCounterLimiter limiter(3, 1000);

    for (int i = 0; i < 3; ++i) EXPECT_TRUE(limiter.allow("alice", 999).allowed);

    // At t=1000 the old window still has full weight (3), so nothing fits.
    for (int i = 0; i < 3; ++i) EXPECT_FALSE(limiter.allow("alice", 1000).allowed);

    // By t=1999 the old requests have almost fully left the window.
    EXPECT_TRUE(limiter.allow("alice", 1999).allowed);
}

TEST(SlidingWindowCounter, ClientsAreIndependent) {
    SlidingWindowCounterLimiter limiter(1, 1000);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 1).allowed);
    EXPECT_TRUE(limiter.allow("bob", 1).allowed);
}

TEST(SlidingWindowCounter, IdleForMoreThanOneWindowForgetsOldRequests) {
    SlidingWindowCounterLimiter limiter(2, 1000);

    EXPECT_TRUE(limiter.allow("alice", 100).allowed);
    EXPECT_TRUE(limiter.allow("alice", 100).allowed);

    // Window 2 starts at 2000. Window 1 (the one directly before) was empty, so the
    // old count must not carry over: both of these fit, then the limit is reached.
    EXPECT_TRUE(limiter.allow("alice", 2500).allowed);
    EXPECT_TRUE(limiter.allow("alice", 2500).allowed);
    EXPECT_FALSE(limiter.allow("alice", 2500).allowed);
}