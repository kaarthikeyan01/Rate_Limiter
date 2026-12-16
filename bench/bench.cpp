#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <latch>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "ratelimiter/fixed_window_limiter.h"
#include "ratelimiter/locked_limiter.h"
#include "ratelimiter/rate_limiter.h"
#include "ratelimiter/sharded_limiter.h"
#include "ratelimiter/sliding_window_counter_limiter.h"
#include "ratelimiter/sliding_window_log_limiter.h"
#include "ratelimiter/token_bucket_limiter.h"

using Clock = std::chrono::steady_clock;

static const int kClients = 10000;
static const int kOpsPerThread = 1000000;
static const int kSampleEvery = 64;               // time one call in every 64
static const int64_t kHugeLimit = 1000000000000;  // so every request is allowed
static const size_t kShards = 64;

struct Result {
    double opsPerSec;
    int64_t p50Ns;
    int64_t p99Ns;
    int64_t rejected;  // should be 0: every call should take the same path
};

static Result run(rl::RateLimiter& limiter, int threadCount,
                  const std::vector<std::string>& ids) {
    // Warm-up: create every client's entry before timing starts.
    for (const std::string& id : ids) limiter.allow(id, 0);

    std::latch gate(threadCount + 1);  // the workers plus this (main) thread
    std::vector<std::vector<int64_t>> samples(threadCount);
    std::vector<int64_t> rejectedPerThread(threadCount, 0);
    std::vector<std::thread> threads;

    for (int t = 0; t < threadCount; ++t) {
        samples[t].reserve(kOpsPerThread / kSampleEvery + 1);  // no reallocation later
        threads.emplace_back([&, t]() {
            std::mt19937 rng(12345 + t);  // this thread's own generator
            std::uniform_int_distribution<size_t> pick(0, ids.size() - 1);
            int64_t rejected = 0;

            gate.arrive_and_wait();  // wait here until every thread is ready
            for (int i = 0; i < kOpsPerThread; ++i) {
                const std::string& id = ids[pick(rng)];
                if (i % kSampleEvery == 0) {
                    const auto s = Clock::now();
                    const bool ok = limiter.allow(id, i / 100).allowed;
                    const auto e = Clock::now();
                    if (!ok) ++rejected;
                    samples[t].push_back(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(e - s).count());
                } else {
                    if (!limiter.allow(id, i / 100).allowed) ++rejected;
                }
            }
            rejectedPerThread[t] = rejected;
        });
    }

    gate.arrive_and_wait();  // releases everyone, and the clock starts now
    const auto start = Clock::now();
    for (std::thread& th : threads) th.join();
    const auto end = Clock::now();

    const double seconds = std::chrono::duration<double>(end - start).count();

    std::vector<int64_t> all;
    for (const auto& s : samples) all.insert(all.end(), s.begin(), s.end());
    std::sort(all.begin(), all.end());

    Result r;
    r.opsPerSec = static_cast<double>(threadCount) * kOpsPerThread / seconds;
    r.p50Ns = all[all.size() / 2];
    r.p99Ns = all[all.size() * 99 / 100];
    r.rejected = 0;
    for (int64_t x : rejectedPerThread) r.rejected += x;
    return r;
}

static void print(const std::string& name, int threads, const Result& r) {
    std::cout << std::left << std::setw(22) << name << std::right << std::setw(8) << threads
              << std::setw(18) << std::fixed << std::setprecision(0) << r.opsPerSec
              << std::setw(10) << r.p50Ns << std::setw(10) << r.p99Ns;
    if (r.rejected != 0) std::cout << "   WARNING: " << r.rejected << " rejected";
    std::cout << "\n";
}

int main() {
    std::vector<std::string> ids;
    for (int i = 0; i < kClients; ++i) ids.push_back("client-" + std::to_string(i));

    std::cout << "hardware threads: " << std::thread::hardware_concurrency() << "\n\n"
              << std::left << std::setw(22) << "version" << std::right << std::setw(8)
              << "threads" << std::setw(18) << "ops/sec" << std::setw(10) << "p50(ns)"
              << std::setw(10) << "p99(ns)" << "\n";

    using Factory = std::function<std::unique_ptr<rl::RateLimiter>()>;
    struct Algo { std::string name; Factory make; };

    const std::vector<Algo> algos = {
        {"fixed",        []{ return std::make_unique<rl::FixedWindowLimiter>(kHugeLimit, 1000); }},
        {"sliding-log",  []{ return std::make_unique<rl::SlidingWindowLogLimiter>(kHugeLimit, 1000); }},
        {"sliding-ctr",  []{ return std::make_unique<rl::SlidingWindowCounterLimiter>(kHugeLimit, 1000); }},
        {"token-bucket", []{ return std::make_unique<rl::TokenBucketLimiter>(kHugeLimit, 1000.0); }},
    };

    // Throwaway run: warms up the CPU and the VM before any measured row.
    // Its result is discarded and nothing is printed.
    {
        auto warm = algos[0].make();
        run(*warm, 1, ids);
    }

    for (const Algo& a : algos) {
        {
            auto plain = a.make();   // not thread-safe, so one thread only
            print(a.name + " unlocked", 1, run(*plain, 1, ids));
        }
        for (int threads : {1, 2, 4, 8}) {
            rl::LockedLimiter locked(a.make());
            print(a.name + " locked", threads, run(locked, threads, ids));
        }
        for (int threads : {1, 2, 4, 8}) {
            rl::ShardedLimiter sharded(kShards, a.make);
            print(a.name + " sharded", threads, run(sharded, threads, ids));
        }
    }
    return 0;
}