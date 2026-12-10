#pragma once
#include <cstdint>
#include <string>

namespace rl {

struct RateLimitResult {
    bool allowed;
    int64_t remaining;
    int64_t retryAfterMs;
};

class RateLimiter {
public:
    virtual ~RateLimiter() = default;
    virtual RateLimitResult allow(const std::string& clientId, int64_t nowMs) = 0;
};

}  // namespace rl