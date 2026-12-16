#include "ratelimiter/token_bucket_limiter.h"

#include <algorithm>
#include <cmath>

namespace rl {

TokenBucketLimiter::TokenBucketLimiter(int64_t capacity, double refillPerSecond)
    : capacity(capacity), refillPerSecond(refillPerSecond) {}

RateLimitResult TokenBucketLimiter::allow(const std::string& clientId, int64_t nowMs) {
    
    auto it = clients.find(clientId);
    if (it == clients.end()) {
        it = clients.emplace(clientId,
                             clientState{static_cast<double>(capacity), nowMs}).first;
    }
    clientState& state = it->second;

    const int64_t elapsedMs = nowMs - state.lastRefillMs;
    if (elapsedMs > 0) {
        const double refill = static_cast<double>(elapsedMs) * refillPerSecond / 1000.0;
        state.tokens = std::min(static_cast<double>(capacity), state.tokens + refill);
        state.lastRefillMs = nowMs;
    }

    if (state.tokens >= 1.0) {
        state.tokens -= 1.0;
        return {true, static_cast<int64_t>(state.tokens), 0};
    }

    const double missing = 1.0 - state.tokens;
    const int64_t retryMs =
        static_cast<int64_t>(std::ceil(missing * 1000.0 / refillPerSecond));
    return {false, 0, retryMs};
}

}