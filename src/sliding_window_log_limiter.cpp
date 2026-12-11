#include <cstdint>

#include "../include/ratelimiter//rate_limiter.h"
#include "../include/ratelimiter/sliding_window_log_limiter.h"


namespace rl{

    SlidingWindowLogLimiter::SlidingWindowLogLimiter(int64_t limit, int64_t windowMs)
    : limit(limit), windowMs(windowMs) {}

    RateLimitResult SlidingWindowLogLimiter::allow(const std::string& clientId,int64_t nowMs){

        std::deque<int64_t>& clientLogs=logs[clientId];

        while(!clientLogs.empty() && clientLogs.front() <= nowMs - windowMs){
            clientLogs.pop_front();
        }

        if(static_cast<int64_t>(clientLogs.size()) < limit){
            clientLogs.push_back(nowMs);
            return {true, limit - static_cast<int64_t>(clientLogs.size()), 0};
        }

        if(!clientLogs.empty()){
            return {false, 0, clientLogs.front() + windowMs - nowMs};
        }
        
        return {false, 0, clientLogs.front() + windowMs - nowMs};
    }


}