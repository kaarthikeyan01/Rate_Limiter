#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include "rate_limiter.h"

namespace rl {

class LockedLimiter : public RateLimiter {
public:
    explicit LockedLimiter(std::unique_ptr<RateLimiter> wrapped)
        : inner(std::move(wrapped)) {}

    RateLimitResult allow(const std::string& clientId, int64_t nowMs) override {
        std::lock_guard<std::mutex> lock(mutex);  
        return inner->allow(clientId, nowMs);
    }

private:
    std::unique_ptr<RateLimiter> inner;
    std::mutex mutex;
};

} 