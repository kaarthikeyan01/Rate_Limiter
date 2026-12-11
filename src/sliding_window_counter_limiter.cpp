#include "ratelimiter/sliding_window_counter_limiter.h"

namespace rl {

SlidingWindowCounterLimiter::SlidingWindowCounterLimiter(int64_t limit, int64_t windowMs)
    : limit(limit), windowMs(windowMs) {}

RateLimitResult SlidingWindowCounterLimiter::allow(const std::string& clientId, int64_t nowMs) {
    const int64_t currentWindowStart = (nowMs / windowMs) * windowMs;
    clientState& state = clients[clientId];

    if (state.windowStart != currentWindowStart) {
        if (currentWindowStart - state.windowStart == windowMs) {
            state.previousCount = state.currentCount;
        } else {
            state.previousCount = 0;
        }
        state.currentCount = 0;
        state.windowStart = currentWindowStart;
    }

    const int64_t elapsed = nowMs - currentWindowStart;

    const int64_t scaledAfter =
        state.previousCount * (windowMs - elapsed) + (state.currentCount + 1) * windowMs;

    if (scaledAfter <= limit * windowMs) {
        ++state.currentCount;
        return {true, (limit * windowMs - scaledAfter) / windowMs, 0};
    }

    return {false, 0, currentWindowStart + windowMs - nowMs};
}

}  
