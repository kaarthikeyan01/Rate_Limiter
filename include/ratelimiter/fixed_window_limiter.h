#pragma once 

#include<string>
#include<unordered_map>
#include"rate_limiter.h"

namespace rl{

    class FixedWindowLimiter : public RateLimiter{

        public:
            FixedWindowLimiter(int64_t limit,int64_t windowMs);
            RateLimitResult allow(const std::string& clientId,int64_t nowMs) override;

        private:
            
            struct clientState{
                int64_t windowStart=0;
                int64_t count=0;
            };

            int64_t limit;
            int64_t windowMs;

            std:: unordered_map<std::string,clientState> clients;


    };
};