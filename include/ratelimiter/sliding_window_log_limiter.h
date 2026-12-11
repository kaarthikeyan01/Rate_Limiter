#pragma once

#include "rate_limiter.h"
#include <cstdint>
#include <string>
#include <deque>
#include <unordered_map>

namespace rl{

    class SlidingWindowLogLimiter : public RateLimiter{
    
        public :
            
            SlidingWindowLogLimiter(int64_t limit,int64_t windowMs);
            RateLimitResult allow(const std::string& clientId,int64_t nowMs) override;

        private:

            int64_t limit;
            int64_t windowMs;

            std::unordered_map<std::string, std::deque<int64_t>> logs; 
    };
        
}