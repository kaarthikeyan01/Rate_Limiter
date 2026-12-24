#include <gtest/gtest.h>
#include <hiredis/hiredis.h>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include "ratelimiter/redis_token_bucket_limiter.h"

using namespace rl;

// ---------- helpers ----------

// A key prefix that no earlier run has used, so every test starts with empty buckets.
static std::string uniquePrefix(const std::string& testName) {
    static int counter = 0;   // keeps its value between calls
    ++counter;
    const auto now = std::chrono::system_clock::now().time_since_epoch().count();
    return "rltest:" + std::to_string(now) + ":" + std::to_string(counter) + ":" +
           testName + ":";
}

// Settings for a test: made-up times (useRedisClock = false), like the C++ tests.
static RedisLimiterOptions makeOptions(const std::string& testName, int64_t capacity,
                                       double refillPerSecond) {
    RedisLimiterOptions o;
    o.keyPrefix = uniquePrefix(testName);
    o.capacity = capacity;
    o.refillPerSecond = refillPerSecond;
    o.useRedisClock = false;
    return o;
}

// Asks Redis how many milliseconds a key has left before it is deleted.
static long long ttlMs(const std::string& key) {
    redisContext* conn = redisConnect("127.0.0.1", 6379);
    if (conn == nullptr || conn->err) {
        if (conn != nullptr) redisFree(conn);
        return -3;
    }
    redisReply* reply = static_cast<redisReply*>(redisCommand(conn, "PTTL %s", key.c_str()));
    long long result = -3;
    if (reply != nullptr) {
        if (reply->type == REDIS_REPLY_INTEGER) result = reply->integer;
        freeReplyObject(reply);
    }
    redisFree(conn);
    return result;
}

static const int kThreads = 8;
static const int kCallsPerThread = 20;
static const int64_t kCapacity = 50;   // 8 threads * 20 calls = 160 requests, only 50 may pass

// ---------- the same scenarios as the C++ token bucket ----------

TEST(RedisTokenBucket, StartsFullAndAllowsBurstUpToCapacity) {
    RedisTokenBucketLimiter limiter(makeOptions("burst", 3, 1.0));
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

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
    EXPECT_EQ(r4.retryAfterMs, 1000);   // an empty bucket needs a full second for 1 token
}

TEST(RedisTokenBucket, RefillsOverTime) {
    RedisTokenBucketLimiter limiter(makeOptions("refill", 3, 1.0));
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

    for (int i = 0; i < 3; ++i) limiter.allow("alice", 0);   // drain the bucket

    auto early = limiter.allow("alice", 500);                // only half a token so far
    EXPECT_FALSE(early.allowed);
    EXPECT_EQ(early.retryAfterMs, 500);

    EXPECT_TRUE(limiter.allow("alice", 1000).allowed);       // one full token earned
    EXPECT_FALSE(limiter.allow("alice", 1000).allowed);      // and it is spent again
}

TEST(RedisTokenBucket, NeverHoldsMoreThanCapacity) {
    RedisTokenBucketLimiter limiter(makeOptions("cap", 2, 1.0));
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);          // 2 -> 1

    // 100 seconds idle would earn 100 tokens, but the bucket only holds 2.
    EXPECT_TRUE(limiter.allow("alice", 100000).allowed);
    EXPECT_TRUE(limiter.allow("alice", 100000).allowed);
    EXPECT_FALSE(limiter.allow("alice", 100000).allowed);
}

TEST(RedisTokenBucket, ClientsAreIndependent) {
    RedisTokenBucketLimiter limiter(makeOptions("clients", 1, 1.0));
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.allow("alice", 1).allowed);
    EXPECT_TRUE(limiter.allow("bob", 1).allowed);            // bob starts with a full bucket
}

// ---------- features specific to Redis ----------

TEST(RedisTokenBucket, CanUseRedisOwnClock) {
    RedisLimiterOptions o = makeOptions("clock", 3, 1.0);
    o.useRedisClock = true;                                  // the time given to allow() is ignored
    RedisTokenBucketLimiter limiter(o);
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

    for (int i = 0; i < 3; ++i) EXPECT_TRUE(limiter.allow("alice", 0).allowed);

    auto r = limiter.allow("alice", 0);
    EXPECT_FALSE(r.allowed);
    EXPECT_GT(r.retryAfterMs, 0);       // a little real time has passed, so a bit under 1000
    EXPECT_LE(r.retryAfterMs, 1000);
}

TEST(RedisTokenBucket, IdleClientsExpireOnTheirOwn) {
    RedisLimiterOptions o = makeOptions("ttl", 3, 1.0);
    RedisTokenBucketLimiter limiter(o);
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

    limiter.allow("alice", 0);

    // The script sets the lifetime to capacity / rate * 2 = 6 seconds.
    const long long ttl = ttlMs(o.keyPrefix + "alice");
    EXPECT_GT(ttl, 5000);
    EXPECT_LE(ttl, 6000);
}

// ---------- the point of Day 4: many "servers", one limit ----------

TEST(RedisTokenBucket, TwoLimiterObjectsShareOneLimit) {
    RedisLimiterOptions o = makeOptions("two-servers", 3, 1.0);
    RedisTokenBucketLimiter serverA(o);   // its own connection
    RedisTokenBucketLimiter serverB(o);   // another connection, same prefix, so the same keys
    if (!serverA.isHealthy() || !serverB.isHealthy()) GTEST_SKIP() << "Redis is not running";

    int allowed = 0;
    for (int i = 0; i < 4; ++i) {
        if (serverA.allow("alice", 0).allowed) ++allowed;
        if (serverB.allow("alice", 0).allowed) ++allowed;
    }
    // 8 requests were sent, but only 3 tokens exist. In-memory limiters would allow 6.
    EXPECT_EQ(allowed, 3);
}

TEST(RedisTokenBucket, ManyThreadsOneObjectStayExact) {
    RedisTokenBucketLimiter limiter(makeOptions("one-object", kCapacity, 1.0));
    if (!limiter.isHealthy()) GTEST_SKIP() << "Redis is not running";

    std::vector<int> allowedPerThread(kThreads, 0);
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&limiter, &allowedPerThread, t]() {
            int allowed = 0;
            for (int c = 0; c < kCallsPerThread; ++c) {
                if (limiter.allow("alice", 0).allowed) ++allowed;
            }
            allowedPerThread[t] = allowed;
        });
    }
    for (std::thread& th : threads) th.join();

    int total = 0;
    for (int a : allowedPerThread) total += a;
    EXPECT_EQ(total, kCapacity);
}

TEST(RedisTokenBucket, ManyThreadsEachWithOwnObjectStayExact) {
    const RedisLimiterOptions o = makeOptions("many-objects", kCapacity, 1.0);

    {   // A quick check in the main thread, so we can skip cleanly if Redis is off.
        RedisTokenBucketLimiter probe(o);
        if (!probe.isHealthy()) GTEST_SKIP() << "Redis is not running";
    }

    std::vector<int> allowedPerThread(kThreads, 0);
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([o, &allowedPerThread, t]() {
            RedisTokenBucketLimiter mine(o);   // each thread gets its own connection
            int allowed = 0;
            for (int c = 0; c < kCallsPerThread; ++c) {
                if (mine.allow("alice", 0).allowed) ++allowed;
            }
            allowedPerThread[t] = allowed;
        });
    }
    for (std::thread& th : threads) th.join();

    int total = 0;
    for (int a : allowedPerThread) total += a;
    EXPECT_EQ(total, kCapacity);   // 8 separate connections, still exactly 50 allowed
}

// ---------- when Redis is not reachable (these need no Redis) ----------

TEST(RedisTokenBucket, FailsClosedWhenRedisIsDown) {
    RedisLimiterOptions o;
    o.port = 6390;          // nothing listens on this port
    o.failOpen = false;
    RedisTokenBucketLimiter limiter(o);

    auto r = limiter.allow("alice", 0);
    EXPECT_FALSE(r.allowed);
    EXPECT_EQ(r.retryAfterMs, 1000);
    EXPECT_FALSE(limiter.isHealthy());
}

TEST(RedisTokenBucket, FailsOpenWhenRedisIsDown) {
    RedisLimiterOptions o;
    o.port = 6390;
    o.failOpen = true;
    RedisTokenBucketLimiter limiter(o);

    EXPECT_TRUE(limiter.allow("alice", 0).allowed);
    EXPECT_FALSE(limiter.isHealthy());
}