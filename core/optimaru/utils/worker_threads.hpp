// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_UTILS_WORKER_THREADS_HPP
#define OPTIMARU_UTILS_WORKER_THREADS_HPP

#include <atomic>
#include <cstddef>
#include <thread>
#include <utility>
#include <vector>

namespace optimaru {

// Runs work(i) for every i in [0, count) on a thread of its own and joins them all, for both
// parallel pools (Solver::solve_multistart and solve_parallel_starts).
//
// Creating a thread can fail (std::system_error, std::bad_alloc), and destroying a joinable
// std::thread ends the process. So on a failure this calls stop_started(), which makes the running
// workers end at their next step, joins them, and rethrows the error on the calling thread.
//
// `work` is copied into each thread. Neither it nor stop_started may throw: the pools catch inside
// `work` and keep the exception_ptr.
//
// worker_thread_start_hook is a test seam, nullptr outside tests: called on the calling thread just
// before thread `index` is created, it may throw as std::thread would. Set it only while no pool is
// starting.
inline void (*worker_thread_start_hook)(int index) = nullptr;

template <typename Work, typename StopStarted>
void run_worker_threads(int count, const Work& work, const StopStarted& stop_started) {
    std::vector<std::thread> threads;
    threads.reserve(count > 0 ? static_cast<std::size_t>(count) : 0);
    try {
        for (int i = 0; i < count; ++i) {
            if (worker_thread_start_hook) worker_thread_start_hook(i);
            threads.emplace_back(work, i);
        }
    } catch (...) {
        stop_started();
        for (std::thread& thread : threads) thread.join();
        throw;
    }
    for (std::thread& thread : threads) thread.join();
}

// The common case: the workers share one run-scoped stop flag.
template <typename Work>
void run_worker_threads(int count, std::atomic<bool>& stop, const Work& work) {
    run_worker_threads(count, work, [&stop] { stop.store(true); });
}

}  // namespace optimaru

#endif  // OPTIMARU_UTILS_WORKER_THREADS_HPP
