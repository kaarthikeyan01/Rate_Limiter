#pragma once

#include <hiredis/hiredis.h>

#include <cstdint>
#include <mutex>
#include <string>

#include "rate_limiter.h"

namespace rl {

// All the settings for the Redis token bucket. Every field has a default value.
struct RedisLimiterOptions {
    std::string host = "127.0.0.1";   // where Redis runs
    int port = 6379;                  // Redis's usual port
    std::string keyPrefix = "rl:";    // put in front of every client's name to make its Redis key
    int64_t capacity = 10;            // largest burst
    double refillPerSecond = 1.0;     // tokens added per second
    bool useRedisClock = true;        // true: Redis's clock. false: the nowMs given to allow()
    bool failOpen = false;            // Redis unreachable: true = allow, false = reject
    int timeoutMs = 200;              // give up on Redis after this many milliseconds
};

// A token bucket whose state lives in Redis, so many programs can share one limit.
class RedisTokenBucketLimiter : public RateLimiter {
public:
    explicit RedisTokenBucketLimiter(const RedisLimiterOptions& settings);
    ~RedisTokenBucketLimiter();   // closes the connection

    // Copying is not allowed: two copies would both close the same connection.
    RedisTokenBucketLimiter(const RedisTokenBucketLimiter&) = delete;
    RedisTokenBucketLimiter& operator=(const RedisTokenBucketLimiter&) = delete;

    RateLimitResult allow(const std::string& clientId, int64_t nowMs) override;

    // True if we can reach Redis right now. Tests use this to skip when Redis is off.
    bool isHealthy();

private:
    bool ensureConnected();                  // connect if we are not connected
    RateLimitResult failureResult() const;   // the answer to give when Redis cannot help

    RedisLimiterOptions options;
    std::mutex mutex;                        // only one thread may use the connection at a time
    redisContext* conn = nullptr;            // the connection (nullptr = not connected)
};

}  // namespace rl