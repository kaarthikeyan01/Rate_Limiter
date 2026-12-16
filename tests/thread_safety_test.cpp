#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "ratelimiter/fixed_window_limiter.h"
#include "ratelimiter/locked_limiter.h"
#include "ratelimiter/sliding_window_counter_limiter.h"
#include "ratelimiter/sliding_window_log_limiter.h"
#include "ratelimiter/token_bucket_limiter.h"

using namespace rl;

static const int kThreads = 8;
static const int kCallsPerThread = 25000;
static const int64_t kLimit = 100000;   // fewer than the 8 * 25000 = 200000 requests sent

// All threads hit one client at time 0 and the total number allowed is returned.
static int64_t hammerOneClient(RateLimiter& limiter) {
    std::vector<int64_t> allowedPerThread(kThreads, 0);
    std::vector<std::thread> threads;
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&limiter, &allowedPerThread, i]() {
            int64_t allowed = 0;
            for (int c = 0; c < kCallsPerThread; ++c) {
                if (limiter.allow("alice", 0).allowed) ++allowed;
            }
            allowedPerThread[i] = allowed;
        });
    }
    for (std::thread& t : threads) t.join();

    int64_t total = 0;
    for (int64_t a : allowedPerThread) total += a;
    return total;
}

TEST(ThreadSafety, FixedWindowAllowsExactlyLimit) {
    LockedLimiter limiter(std::make_unique<FixedWindowLimiter>(kLimit, 1000000));
    EXPECT_EQ(hammerOneClient(limiter), kLimit);
}

TEST(ThreadSafety, SlidingLogAllowsExactlyLimit) {
    LockedLimiter limiter(std::make_unique<SlidingWindowLogLimiter>(kLimit, 1000000));
    EXPECT_EQ(hammerOneClient(limiter), kLimit);
}

TEST(ThreadSafety, SlidingCounterAllowsExactlyLimit) {
    LockedLimiter limiter(std::make_unique<SlidingWindowCounterLimiter>(kLimit, 1000000));
    EXPECT_EQ(hammerOneClient(limiter), kLimit);
}

TEST(ThreadSafety, TokenBucketAllowsExactlyCapacity) {
    LockedLimiter limiter(std::make_unique<TokenBucketLimiter>(kLimit, 1.0));
    EXPECT_EQ(hammerOneClient(limiter), kLimit);
}

// The dangerous case: many threads inserting NEW clients into the map at the same time.
TEST(ThreadSafety, ConcurrentInsertsOfNewClients) {
    LockedLimiter limiter(std::make_unique<FixedWindowLimiter>(2, 1000));
    std::vector<int64_t> allowedPerThread(kThreads, 0);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&limiter, &allowedPerThread, i]() {
            int64_t allowed = 0;
            for (int j = 0; j < 1000; ++j) {
                const std::string id = "t" + std::to_string(i) + "-c" + std::to_string(j);
                for (int k = 0; k < 3; ++k) {          // 3 requests per client, limit is 2
                    if (limiter.allow(id, 0).allowed) ++allowed;
                }
            }
            allowedPerThread[i] = allowed;
        });
    }
    for (std::thread& t : threads) t.join();

    for (int64_t a : allowedPerThread) EXPECT_EQ(a, 2000);  // 1000 clients * 2 allowed each
}