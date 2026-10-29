#pragma once

#include <algorithm>
#include <thread>
#include <vector>

// Split [begin, end) into one contiguous chunk per hardware thread and run
// body(chunkBegin, chunkEnd) on each. The calling thread takes the first
// chunk. Chunks must touch disjoint memory.
template <class Body>
void parallelFor(int begin, int end, Body&& body) {
    static const int hw = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    int n = end - begin;
    if (n <= 0) {
        return;
    }
    int workers = std::min(hw, n);
    if (workers <= 1) {
        body(begin, end);
        return;
    }
    int chunk = (n + workers - 1) / workers;
    std::vector<std::thread> threads;
    threads.reserve(workers - 1);
    for (int w = 1; w < workers; w++) {
        int b = begin + w * chunk;
        int e = std::min(end, b + chunk);
        if (b < e) {
            threads.emplace_back([&body, b, e] { body(b, e); });
        }
    }
    body(begin, std::min(end, begin + chunk));
    for (std::thread& t : threads) {
        t.join();
    }
}
