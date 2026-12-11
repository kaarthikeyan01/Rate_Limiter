#include <gtest/gtest.h>
#include "ratelimiter/token_bucket_limiter.h"

using rl::TokenBucketLimiter;

TEST(TokenBucket, StartsFullAndAllowsBurstUpToCapacity) {
    TokenBucketLimiter limiter(3, 1.0);  // capacity 3, 1 token per second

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
    EXPECT_EQ(r4.retryAfterMs, 1000);  // an empty bucket needs a full second for 1 token
}

TEST(TokenBucket, RefillsOverTime) {
    TokenBucketLimiter limiter(3, 1.0);
    for (int i = 0; i < 3; ++i) limiter.allow("alice", 0);  // drain the bucket

    auto early = limiter.allow("alice", 500);               // only half a token so far
    EXPECT_FALSE(early.allowed);
    EXPECT_EQ(early.retryAfterMs, 500);

    EXPECT_TRUE(limiter.allow("alice", 1000).allowed);      // one full token earned
    EXPECT_FALSE(limiter.allow("alice", 1000).allowed);     // and it is spent again
}

TEST(TokenBucket, NeverHoldsMoreThanCapacity) {
    TokenBucketLimiter limiter(2, 1.0);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);         // 2 -> 1

    // Idle for 100 seconds would earn 100 tokens, but the bucket only holds 2.
    EXPECT_TRUE(limiter.allow("alice", 100000).allowed);
    EXPECT_TRUE(limiter.allow("alice", 100000).allowed);
    EXPECT_FALSE(limiter.allow("alice", 100000).allowed);
}

TEST(TokenBucket, ClientsAreIndependent) {
    TokenBucketLimiter limiter(1, 1.0);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 1).allowed);
    EXPECT_TRUE(limiter.allow("bob", 1).allowed);           // bob starts with a full bucket
}

TEST(TokenBucket, AllowsBurstThenEnforcesAverageRate) {
    TokenBucketLimiter limiter(5, 2.0);  // capacity 5, 2 tokens per second

    for (int i = 0; i < 5; ++i) EXPECT_TRUE(limiter.allow("alice", 0).allowed);  // the burst
    EXPECT_FALSE(limiter.allow("alice", 0).allowed);

    EXPECT_TRUE(limiter.allow("alice", 500).allowed);       // 0.5 s * 2/s = 1 token
    EXPECT_FALSE(limiter.allow("alice", 750).allowed);      // only 0.5 token earned since
    EXPECT_TRUE(limiter.allow("alice", 1000).allowed);      // 0.5 + 0.5 = 1 token
}