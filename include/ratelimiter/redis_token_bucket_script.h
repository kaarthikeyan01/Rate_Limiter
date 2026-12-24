#pragma once

namespace rl {

// The Lua token bucket script, stored as text inside the program.
// (A const variable at namespace level is private to each file that includes it,
// so this is safe in a header.)
const char* const kTokenBucketScript = R"LUA(
-- Token bucket for ONE client.
-- KEYS[1] = the key that stores this client's bucket (for example "rl:alice")
-- ARGV[1] = capacity (largest burst)
-- ARGV[2] = refill rate, in tokens per second
-- ARGV[3] = current time in milliseconds, or -1 to use Redis's own clock
-- Returns three numbers: allowed (1 or 0), remaining tokens, retry-after in ms.

local capacity = tonumber(ARGV[1])
local rate     = tonumber(ARGV[2])
local now      = tonumber(ARGV[3])

if now < 0 then
    local t = redis.call('TIME')
    now = tonumber(t[1]) * 1000 + math.floor(tonumber(t[2]) / 1000)
end

local data   = redis.call('HMGET', KEYS[1], 'tokens', 'ts')
local tokens = tonumber(data[1])
local ts     = tonumber(data[2])

if tokens == nil then
    tokens = capacity
    ts = now
end

local elapsed = now - ts
if elapsed > 0 then
    tokens = math.min(capacity, tokens + elapsed * rate / 1000)
    ts = now
end

local allowed  = 0
local retry_ms = 0
if tokens >= 1 then
    tokens = tokens - 1
    allowed = 1
else
    retry_ms = math.ceil((1 - tokens) * 1000 / rate)
end

redis.call('HSET', KEYS[1], 'tokens', tokens, 'ts', ts)
local ttl_ms = math.ceil(capacity / rate * 1000 * 2)
redis.call('PEXPIRE', KEYS[1], ttl_ms)

return { allowed, math.floor(tokens), retry_ms }
)LUA";

}  