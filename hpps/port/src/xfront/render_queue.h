#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace xf {
namespace rq {

struct Queue {
    std::mutex m;
    std::condition_variable work_cv, done_cv;
    std::deque<std::function<void()>> q;
    uint64_t queued = 0;
    std::atomic<uint64_t> queued_a{0};
    std::atomic<uint64_t> done{0};
    bool idle = false;
    std::atomic<uint32_t> waiting{0};
    std::thread::id worker;
    bool started = false;
    uint64_t waits = 0;
    uint64_t wait_n[5] = {}, wait_ns = 0, wait_ns_max = 0, depth_max = 0;
    std::atomic<uint64_t> busy_ns{0};
    std::atomic<uint64_t> call_ns_max{0}, calls_slow{0}, present_ns_max{0};
};
enum WaitKind { kWaitResource, kWaitFence, kWaitIdle, kWaitCallback, kWaitFrame };
inline Queue g_q;

inline bool Enabled() {
    static const bool on = [] {
        const char* e = std::getenv("RECOMP_RENDER_THREAD");
        return !(e && *e == '0');
    }();
    return on;
}

constexpr auto kSpin = std::chrono::microseconds(200);
inline void Loop() {
    Queue& Q = g_q;
    std::deque<std::function<void()>> batch;
    for (;;) {
        {
            const uint64_t seen = Q.done.load(std::memory_order_relaxed);
            const auto until = std::chrono::steady_clock::now() + kSpin;
            for (uint32_t i = 0; Q.queued_a.load(std::memory_order_acquire) == seen; i++) {
                __builtin_ia32_pause();
                if ((i & 255) == 255 && std::chrono::steady_clock::now() > until) break;
            }
            std::unique_lock<std::mutex> l(Q.m);
            while (Q.q.empty()) {
                Q.idle = true;
                Q.work_cv.wait(l);
            }
            Q.idle = false;
            batch.swap(Q.q);
        }
        const auto b0 = std::chrono::steady_clock::now();
#ifdef _WIN32
        auto c0 = b0;
#endif
        while (!batch.empty()) {
            batch.front()();
            batch.pop_front();
#ifdef _WIN32
            const auto c1 = std::chrono::steady_clock::now();
            const uint64_t cns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(c1 - c0).count());
            c0 = c1;
            if (cns > Q.call_ns_max.load(std::memory_order_relaxed)) Q.call_ns_max.store(cns, std::memory_order_relaxed);
            if (cns > 20000000) Q.calls_slow.fetch_add(1, std::memory_order_relaxed);
#endif
            Q.done.fetch_add(1, std::memory_order_release);
            if (Q.waiting) {
                std::lock_guard<std::mutex> l(Q.m);
                if (Q.waiting) Q.done_cv.notify_all();
            }
        }
        Q.busy_ns.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now() - b0).count()),
                            std::memory_order_relaxed);
    }
}

inline void Start() {
    if (!Enabled() || g_q.started) return;
    std::thread t(Loop);
    g_q.worker = t.get_id();
    t.detach();
    g_q.started = true;
    std::fprintf(stderr, "[XF] render thread: xgpu runs on its own thread (RECOMP_RENDER_THREAD=0: on the title's)\n");
}

inline bool OnWorker() { return std::this_thread::get_id() == g_q.worker; }

inline uint64_t Run(std::function<void()> f) {
    Queue& Q = g_q;
    if (!Q.started || OnWorker()) {
        f();
        return 0;
    }
    std::lock_guard<std::mutex> l(Q.m);
    Q.q.push_back(std::move(f));
    const uint64_t t = ++Q.queued;
    Q.queued_a.store(t, std::memory_order_release);
    const uint64_t depth = t - Q.done.load(std::memory_order_relaxed);
    if (depth > Q.depth_max) Q.depth_max = depth;
    if (Q.idle) Q.work_cv.notify_one();
    return t;
}

inline uint64_t Last() {
    std::lock_guard<std::mutex> l(g_q.m);
    return g_q.queued;
}

inline bool Ran(uint64_t ticket) { return g_q.done.load(std::memory_order_acquire) >= ticket; }

inline void Wait(uint64_t ticket, WaitKind kind = kWaitIdle) {
    Queue& Q = g_q;
    if (!Q.started || OnWorker() || !ticket || Q.done.load(std::memory_order_acquire) >= ticket) return;
    const auto w0 = std::chrono::steady_clock::now();
    std::unique_lock<std::mutex> l(Q.m);
    Q.waiting++;
    Q.done_cv.wait(l, [&] { return Q.done.load(std::memory_order_acquire) >= ticket; });
    Q.waiting--;
    const uint64_t ns = uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - w0).count());
    Q.waits++;
    Q.wait_n[kind]++;
    Q.wait_ns += ns;
    if (ns > Q.wait_ns_max) Q.wait_ns_max = ns;
}

inline void Finish(WaitKind kind = kWaitIdle) {
    Queue& Q = g_q;
    if (!Q.started || OnWorker()) return;
    uint64_t t;
    {
        std::lock_guard<std::mutex> l(Q.m);
        t = Q.queued;
    }
    Wait(t, kind);
}

}
}
