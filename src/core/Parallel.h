#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

// Split [begin, end) into contiguous chunks and run body(chunkBegin, chunkEnd) on each, spread over a pool of
// worker threads that lives for the whole run (starting threads on every call cost more than many of the loops
// themselves). The calling thread works on chunks too. Chunks must touch disjoint memory. A call made while the
// pool is already busy (from inside a body, or from a second thread) runs serially in the caller: same result.

namespace par_detail {

class Pool {
public:
    static Pool& get() {
        static Pool* pool = new Pool();   // never destroyed: workers may still be parked at exit
        return *pool;
    }

    int threads() const { return workers_ + 1; }

    // Runs task(ctx, chunk) for every chunk in [0, chunks). False (nothing run) when the pool is busy.
    bool run(int chunks, void (*task)(void*, int), void* ctx) {
        // A call from inside a body: on a worker, or on the thread that already holds busy_ (try_lock on a mutex
        // the thread owns is undefined behaviour), so it is caught here before touching the mutex.
        if (inPool()) {
            return false;
        }
        std::unique_lock<std::mutex> busy(busy_, std::try_to_lock);
        if (!busy.owns_lock()) {
            return false;   // another thread's job is running
        }
        Job job;
        job.task = task;
        job.ctx = ctx;
        job.chunks = chunks;
        {
            std::lock_guard<std::mutex> lk(m_);
            job_ = &job;
            generation_++;
        }
        wake_.notify_all();
        // Cleared on the way out even if a body throws: no worker may be left holding a pointer to this stack job.
        // No new worker may join once job_ is cleared; the ones inside finish their chunks and leave.
        struct Done {
            Pool& p;
            ~Done() {
                std::unique_lock<std::mutex> lk(p.m_);
                p.job_ = nullptr;
                p.left_.wait(lk, [&] { return p.inside_ == 0; });
            }
        } done{*this};
        struct InPool {
            InPool() { inPool() = true; }
            ~InPool() { inPool() = false; }
        } mark;
        work(job);
        return true;
    }

private:
    struct Job {
        void (*task)(void*, int) = nullptr;
        void* ctx = nullptr;
        int chunks = 0;
        std::atomic<int> next{0};
    };

    Pool() {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        workers_ = 0;   // the browser build is single-threaded: every loop runs in the caller
#else
        workers_ = std::max(1, static_cast<int>(std::thread::hardware_concurrency())) - 1;
#endif
        for (int i = 0; i < workers_; i++) {
            std::thread([this] { loop(); }).detach();
        }
    }

    static bool& inPool() {
        static thread_local bool in = false;   // this thread is running chunks of a job (a worker always is)
        return in;
    }

    static void work(Job& job) {
        for (;;) {
            const int c = job.next.fetch_add(1, std::memory_order_relaxed);
            if (c >= job.chunks) {
                return;
            }
            job.task(job.ctx, c);
        }
    }

    void loop() {
        inPool() = true;
        unsigned long seen = 0;
        for (;;) {
            Job* job = nullptr;
            {
                std::unique_lock<std::mutex> lk(m_);
                wake_.wait(lk, [&] { return generation_ != seen; });
                seen = generation_;
                job = job_;
                if (job == nullptr) {
                    continue;
                }
                inside_++;
            }
            work(*job);
            {
                std::lock_guard<std::mutex> lk(m_);
                if (--inside_ == 0) {
                    left_.notify_all();
                }
            }
        }
    }

    int workers_ = 0;
    std::mutex busy_;
    std::mutex m_;
    std::condition_variable wake_;
    std::condition_variable left_;
    unsigned long generation_ = 0;
    Job* job_ = nullptr;
    int inside_ = 0;
};

} // namespace par_detail

template <class Body>
void parallelFor(int begin, int end, Body&& body) {
    const int n = end - begin;
    if (n <= 0) {
        return;
    }
    par_detail::Pool& pool = par_detail::Pool::get();
    // A few chunks per thread, handed out as threads come free: uneven rows (a gun in one corner) still balance.
    const int chunks = std::min(n, pool.threads() <= 1 ? 1 : pool.threads() * 4);
    if (chunks <= 1) {
        body(begin, end);
        return;
    }
    const int size = (n + chunks - 1) / chunks;
    struct Ctx {
        std::remove_reference_t<Body>* body;
        int begin, end, size;
    } ctx{&body, begin, end, size};
    auto task = [](void* p, int c) {
        const Ctx& k = *static_cast<const Ctx*>(p);
        const int b = k.begin + c * k.size;
        const int e = std::min(k.end, b + k.size);
        if (b < e) {
            (*k.body)(b, e);
        }
    };
    if (!pool.run(chunks, task, &ctx)) {
        body(begin, end);
    }
}
