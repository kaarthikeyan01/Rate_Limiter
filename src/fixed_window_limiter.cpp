#include "../include/ratelimiter/fixed_window_limiter.h"

namespace rl{

    FixedWindowLimiter::FixedWindowLimiter(int64_t limit,int64_t windowMs):limit(limit),windowMs(windowMs){}

    RateLimitResult FixedWindowLimiter::allow(const std::string& clientId,int64_t nowMs){

        int64_t windowStart=(nowMs/windowMs)*windowMs;

        clientState& state = clients[clientId];

        if(state.windowStart!=windowStart){
            state.windowStart=windowStart;
            state.count=0;
        }

        if(state.count<limit){
            state.count++;
            return {true,limit-state.count,0};
        }

        return {false,0,windowStart+windowMs-nowMs};
    }


};