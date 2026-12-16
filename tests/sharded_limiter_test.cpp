#include <gtest/gtest.h>

#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "ratelimiter/fixed_window_limiter.h"
#include "ratelimiter/sharded_limiter.h"
#include "ratelimiter/sliding_window_counter_limiter.h"
#include "ratelimiter/sliding_window_log_limiter.h"
#include "ratelimiter/token_bucket_limiter.h"

using namespace rl;

static const int kThreads = 8;
static const int kCallsPerThread = 25000;
static const int64_t kLimit = 100000;

struct NamedFactory {
    std::string name;
    ShardedLimiter::Factory make;
};

static std::vector<NamedFactory> allAlgorithms() {
    return {
        {"fixed",        [] { return std::make_unique<FixedWindowLimiter>(kLimit, 1000000); }},
        {"sliding-log",  [] { return std::make_unique<SlidingWindowLogLimiter>(kLimit, 1000000); }},
        {"sliding-ctr",  [] { return std::make_unique<SlidingWindowCounterLimiter>(kLimit, 1000000); }},
        {"token-bucket", [] { return std::make_unique<TokenBucketLimiter>(kLimit, 1.0); }},
    };
}

// Sharding must not change what a single client sees.
TEST(Sharded, MatchesUnshardedForSingleThreadedTraffic) {
    FixedWindowLimiter plain(5, 1000);
    ShardedLimiter sharded(16, [] { return std::make_unique<FixedWindowLimiter>(5, 1000); });

    std::mt19937 rng(7);
    for (int i = 0; i < 20000; ++i) {
        const std::string id = "c" + std::to_string(rng() % 50);
        const auto a = plain.allow(id, i);       // time advances 1 ms per request
        const auto b = sharded.allow(id, i);
        ASSERT_EQ(a.allowed, b.allowed) << "request " << i;
        ASSERT_EQ(a.remaining, b.remaining) << "request " << i;
        ASSERT_EQ(a.retryAfterMs, b.retryAfterMs) << "request " << i;
    }
}

// All threads hit ONE client, so they all land in one shard: the count must still be exact.
TEST(Sharded, OneClientStaysExactUnderManyThreads) {
    for (const NamedFactory& algo : allAlgorithms()) {
        SCOPED_TRACE(algo.name);
        ShardedLimiter limiter(64, algo.make);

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
        EXPECT_EQ(total, kLimit);
    }
}

// Many threads, many different clients, spread across shards.
TEST(Sharded, ManyClientsAcrossShardsStayExact) {
    ShardedLimiter limiter(64, [] { return std::make_unique<FixedWindowLimiter>(2, 1000); });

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

    for (int64_t a : allowedPerThread) EXPECT_EQ(a, 2000);  // 1000 clients * 2 each
}

// The same client ID must always be answered by the same shard's state.
TEST(Sharded, SameClientAlwaysSharesOneCount) {
    ShardedLimiter limiter(64, [] { return std::make_unique<FixedWindowLimiter>(3, 1000); });

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 0).allowed);   // the 4th is rejected, whichever shard
}