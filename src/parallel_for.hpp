#pragma once
/// @file parallel_for.hpp
/// Exception-safe work-stealing thread pool over [0, count) using std::jthread so early throws never std::terminate().

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

namespace sub0squad {

/// Runs `fn(std::size_t index)` for every index in `[0, count)` across at most `workers` std::jthreads.
template <class Fn>
void parallelFor(std::size_t count, std::size_t workers, Fn&& fn)
{
    if (count == 0) return;
    const std::size_t n = std::max<std::size_t>(1, std::min(workers, count));
    if (n == 1) {
        for (std::size_t i = 0; i < count; ++i) fn(i);
        return;
    }
    std::atomic<std::size_t> next{0};
    std::vector<std::jthread> pool;
    pool.reserve(n);
    for (std::size_t w = 0; w < n; ++w) {
        pool.emplace_back([&] {
            for (;;) {
                const std::size_t i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= count) break;
                fn(i);
            }
        });
    }
}

}  // namespace sub0squad
