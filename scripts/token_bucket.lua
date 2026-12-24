-- Token bucket for ONE client.
-- KEYS[1] = the key that stores this client's bucket (for example "rl:alice")
-- ARGV[1] = capacity (largest burst)
-- ARGV[2] = refill rate, in tokens per second
-- ARGV[3] = current time in milliseconds, or -1 to use Redis's own clock
-- Returns three numbers: allowed (1 or 0), remaining tokens, retry-after in ms.

local capacity = tonumber(ARGV[1])
local rate     = tonumber(ARGV[2])
local now      = tonumber(ARGV[3])

-- A negative time means "use the clock inside Redis".
if now < 0 then
    local t = redis.call('TIME')     -- gives two strings: seconds, microseconds
    now = tonumber(t[1]) * 1000 + math.floor(tonumber(t[2]) / 1000)
end

-- Step 1: read the saved state. A missing key gives nil values.
local data   = redis.call('HMGET', KEYS[1], 'tokens', 'ts')
local tokens = tonumber(data[1])
local ts     = tonumber(data[2])

if tokens == nil then       -- a brand-new client starts with a full bucket
    tokens = capacity
    ts = now
end

-- Step 2: refill for the time that has passed (but never above the capacity).
local elapsed = now - ts
if elapsed > 0 then
    tokens = math.min(capacity, tokens + elapsed * rate / 1000)
    ts = now
end

-- Step 3: spend a token if we can.
local allowed  = 0
local retry_ms = 0
if tokens >= 1 then
    tokens = tokens - 1
    allowed = 1
else
    -- how long until the missing part of one token has refilled
    retry_ms = math.ceil((1 - tokens) * 1000 / rate)
end

-- Step 4: save the state, and let Redis delete it when it would be full anyway.
redis.call('HSET', KEYS[1], 'tokens', tokens, 'ts', ts)
local ttl_ms = math.ceil(capacity / rate * 1000 * 2)
redis.call('PEXPIRE', KEYS[1], ttl_ms)

return { allowed, math.floor(tokens), retry_ms }