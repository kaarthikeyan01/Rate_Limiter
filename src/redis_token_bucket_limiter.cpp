#include "ratelimiter/redis_token_bucket_limiter.h"

#include <sys/time.h>   // timeval

#include "ratelimiter/redis_token_bucket_script.h"

namespace rl {

RedisTokenBucketLimiter::RedisTokenBucketLimiter(const RedisLimiterOptions& settings)
    : options(settings) {
    ensureConnected();   // try now. If it fails, we try again on the first request.
}

RedisTokenBucketLimiter::~RedisTokenBucketLimiter() {
    if (conn != nullptr) {
        redisFree(conn);   // give the connection back
    }
}

// Connect if needed. Returns true if we have a working connection afterwards.
bool RedisTokenBucketLimiter::ensureConnected() {
    // Already connected and healthy: nothing to do.
    if (conn != nullptr && conn->err == 0) {
        return true;
    }

    // A broken connection: throw it away and start again.
    if (conn != nullptr) {
        redisFree(conn);
        conn = nullptr;
    }

    timeval timeout;
    timeout.tv_sec = options.timeoutMs / 1000;
    timeout.tv_usec = (options.timeoutMs % 1000) * 1000;

    conn = redisConnectWithTimeout(options.host.c_str(), options.port, timeout);
    if (conn == nullptr) {
        return false;
    }
    if (conn->err) {           // connecting failed (for example, Redis is not running)
        redisFree(conn);
        conn = nullptr;
        return false;
    }

    redisSetTimeout(conn, timeout);   // also apply the timeout to every later command
    return true;
}

// What to answer when Redis cannot help us.
RateLimitResult RedisTokenBucketLimiter::failureResult() const {
    if (options.failOpen) {
        return {true, 0, 0};       // let the request through
    }
    return {false, 0, 1000};       // reject it, and suggest retrying in 1 second
}

bool RedisTokenBucketLimiter::isHealthy() {
    std::lock_guard<std::mutex> lock(mutex);
    return ensureConnected();
}

RateLimitResult RedisTokenBucketLimiter::allow(const std::string& clientId, int64_t nowMs) {
    // Build the pieces of the command as text.
    const std::string key = options.keyPrefix + clientId;
    const std::string capacity = std::to_string(options.capacity);
    const std::string rate = std::to_string(options.refillPerSecond);
    const std::string time = options.useRedisClock ? "-1" : std::to_string(nowMs);

    std::lock_guard<std::mutex> lock(mutex);   // one thread at a time uses the connection

    if (!ensureConnected()) {
        return failureResult();
    }

    // EVAL <script> <number of keys> <key> <capacity> <rate> <time>
    redisReply* reply = static_cast<redisReply*>(redisCommand(
        conn, "EVAL %s 1 %s %s %s %s",
        kTokenBucketScript, key.c_str(), capacity.c_str(), rate.c_str(), time.c_str()));

    if (reply == nullptr) {
        // The connection broke or timed out. conn->err is now set, so the next
        // call to ensureConnected() will reconnect.
        return failureResult();
    }

    // Start with the failure answer. Overwrite it only if the reply looks right.
    RateLimitResult result = failureResult();
    if (reply->type == REDIS_REPLY_ARRAY && reply->elements == 3) {
        result.allowed = (reply->element[0]->integer == 1);
        result.remaining = static_cast<int64_t>(reply->element[1]->integer);
        result.retryAfterMs = static_cast<int64_t>(reply->element[2]->integer);
    }

    freeReplyObject(reply);   // always give the reply back
    return result;
}

}  // namespace rl