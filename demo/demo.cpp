#include <iostream>
#include <thread>
#include <vector>
#include <memory>

#include "ratelimiter/fixed_window_limiter.h"
#include "ratelimiter/locked_limiter.h"

int main() {
    const int threadCount = 8;
    const int callsPerThread = 250000;
    const int64_t limit = 1000000;

    // One huge window and every request at time 0, so all requests share one window
    // A correct limiter must therefore allow exactly `limit` requests in total.
    rl::LockedLimiter limiter(std::make_unique<rl::FixedWindowLimiter>(limit, 1000000));

    // Create alice's entry before the threads start 
    int64_t totalAllowed = limiter.allow("alice", 0).allowed ? 1 : 0;

    std::vector<int64_t> allowedPerThread(threadCount, 0);
    std::vector<std::thread> threads;

    for (int i = 0; i < threadCount; ++i) {
        threads.emplace_back([&limiter, &allowedPerThread, i, callsPerThread]() {
            int64_t allowed = 0;
            for (int c = 0; c < callsPerThread; ++c) {
                if (limiter.allow("alice", 0).allowed) ++allowed;
            }
            allowedPerThread[i] = allowed;  // each thread writes only its own slot
        });
    }

    for (std::thread& t : threads) t.join();  // wait for every thread to finish
    for (int64_t a : allowedPerThread) totalAllowed += a;

    const int64_t sent = 1 + static_cast<int64_t>(threadCount) * callsPerThread;
    std::cout << "requests sent: " << sent << "\n"
              << "allowed:       " << totalAllowed << "\n"
              << "expected:      " << limit << "\n";
    return totalAllowed == limit ? 0 : 1;
}