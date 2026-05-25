#include <atomic>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <thread>
#include <vector>

// ------------------------------------------------------------
// fetch_add vs spin lock (load + exchange loop) microbenchmark
// ------------------------------------------------------------

static constexpr int kThreads = 4;
static constexpr std::uint64_t kIters = 1'000'000;

// --- Variant A: lock-free counter using fetch_add ---
struct FetchAddCounter {
    std::atomic<std::uint64_t> value{0};

    void inc() {
        value.fetch_add(1, std::memory_order_relaxed);
    }
};

// --- Variant B: spin lock with load + exchange in the same loop, plus
//                a small nanosleep backoff after a few failed spins. ---
class Spinlock {
public:
    Spinlock() = default;
    Spinlock(const Spinlock&) = delete;
    Spinlock operator=(const Spinlock&) = delete;
    void lock() {
        static const timespec ns = { 0, 1 };
        for (int i = 0; flag_.load(std::memory_order_relaxed) || flag_.exchange(1, std::memory_order_acquire); ++i) {
            if (i == 8) {
                i = 0;
                nanosleep(&ns, nullptr);
            }
        }
    }
    void unlock() { flag_.store(0, std::memory_order_release); }
private:
    std::atomic<unsigned int> flag_ {};
};

struct SpinLockCounter {
    Spinlock lock;
    std::uint64_t value = 0;

    void inc() {
        lock.lock();
        ++value;
        lock.unlock();
    }
};

template <typename Counter>
double run(Counter& c) {
    using clock = std::chrono::high_resolution_clock;

    std::vector<std::thread> threads;
    threads.reserve(kThreads);

    auto start = clock::now();
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&] {
            for (std::uint64_t i = 0; i < kIters; ++i) {
                c.inc();
            }
        });
    }
    for (auto& th : threads) th.join();
    auto end = clock::now();

    return std::chrono::duration<double, std::milli>(end - start).count();
}

int main() {
    std::cout << "Threads: " << kThreads
              << ", iterations/thread: " << kIters << "\n\n";

    FetchAddCounter fa;
    double t_fa = run(fa);
    std::cout << "[ATOMIC] fetch_add: " << t_fa << " ms"
              << " (final = " << fa.value.load() << ")\n";

    SpinLockCounter sl;
    double t_sl = run(sl);
    std::cout << "[ATOMIC] spinlock:  " << t_sl << " ms"
              << " (final = " << sl.value << ")\n";

    std::cout << "\nratio (spin/fetch_add): " << (t_sl / t_fa) << "x\n";
    return 0;
}
