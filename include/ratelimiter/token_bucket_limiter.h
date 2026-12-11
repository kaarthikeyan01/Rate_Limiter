#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include "rate_limiter.h"

namespace rl {

class TokenBucketLimiter : public RateLimiter {
public:
    
    TokenBucketLimiter(int64_t capacity, double refillPerSecond);
    RateLimitResult allow(const std::string& clientId, int64_t nowMs) override;

private:
    struct clientState {
        double tokens = 0.0;         
        int64_t lastRefillMs = 0;    
    };

    int64_t capacity;
    double refillPerSecond;
    std::unordered_map<std::string, clientState> clients;
};

}  