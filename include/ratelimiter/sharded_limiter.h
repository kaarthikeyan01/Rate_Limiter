#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "rate_limiter.h"

namespace rl {

class ShardedLimiter : public RateLimiter {
public:
    using Factory = std::function<std::unique_ptr<RateLimiter>()>;

    ShardedLimiter(size_t shardCount, const Factory& makeInner)
        : shards(shardCount == 0 ? 1 : shardCount) {

        for (Shard& s : shards) {
            s.limiter = makeInner();
        }
    }

    RateLimitResult allow(const std::string& clientId, int64_t nowMs) override {
        std::hash<std::string> hasher;
        size_t number = hasher(clientId);

        size_t shardIndex = number % shards.size();
        Shard& s = shards[shardIndex];

        std::lock_guard<std::mutex> lock(s.mutex);

        return s.limiter->allow(clientId, nowMs);
    }

private:
    struct alignas(64) Shard {
        std::mutex mutex;
        std::unique_ptr<RateLimiter> limiter;
    };

    std::vector<Shard> shards;
};

}
