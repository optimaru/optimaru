// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SEARCH_COOPERATION_HPP
#define OPTIMARU_SEARCH_COOPERATION_HPP

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "optimaru/score/score.hpp"

namespace optimaru {

// ---------------------------------------------------------------------------
// CooperationHub
// ---------------------------------------------------------------------------
// Where the starts of a cooperative multi-start run (RunSettings::cooperation_interval) meet.
// The design is the synchronous island model of parallel metaheuristics
// (Crainic and Toulouse; Ropke's parallel ALNS shares the best solution the
// same way): every start searches on its own, and at fixed epochs (every
// CooperationSettings::interval steps of its own search) it publishes its best
// solution and waits until every start still searching has published too. The
// epoch's best (highest score, the lowest start on ties) is then handed to
// every start, and a start whose best lags it by more than the margin goes on
// from it with its own random stream, so the copies diverge again.
//
// Synchronous on purpose: a start meets the others after the same number of
// steps whatever the threads do, so a run with a seed and a step limit is
// reproducible. The price is that a start waits at each epoch for the slowest
// one; the interval keeps that small. The time-based variant
// (RunSettings::cooperation_period) is asynchronous instead: at its own epochs a
// start publishes and reads the best published so far without waiting
// (share()), which is cheaper and not reproducible.
//
// A start leaves the hub when its search ends (leave()): the others stop
// waiting for it, and its last solution stays among the candidates of later
// epochs. A start that is told to stop while it waits (the time limit, a stop
// request, a failed start) leaves the same way. The solution is type-erased:
// every start of one run searches the same Solution type, and the solver casts
// it back.
class CooperationHub {
public:
    // The best solution of an epoch, as one start published it.
    struct Best {
        Score score;
        std::shared_ptr<const void> solution;  // the start's SolutionSnapshot
        int start = -1;                        // -1: nothing published yet
        // Which publication this is (one count for the whole hub), so a start
        // can tell a best it has already taken from a new one.
        std::uint64_t id = 0;
    };

    explicit CooperationHub(int starts)
        : published_(static_cast<std::size_t>(starts)),
          left_(static_cast<std::size_t>(starts), false),
          active_(starts) {}

    CooperationHub(const CooperationHub&) = delete;
    CooperationHub& operator=(const CooperationHub&) = delete;

    // One epoch for `start`: publishes (score, solution) as its best (a null
    // solution keeps what it published before), waits for the starts still
    // searching and returns true with the epoch's best in `out`. Returns false,
    // having left the hub, when `start` has already left or when `abort` turns
    // true while it waits; it is polled every millisecond.
    bool exchange(int start, const Score& score, std::shared_ptr<const void> solution, Best& out,
                  const std::function<bool()>& abort) {
        std::unique_lock<std::mutex> lock(mutex_);
        const auto index = static_cast<std::size_t>(start);
        if (left_[index]) return false;
        publish(start, score, std::move(solution));
        ++arrived_;
        const std::size_t generation = generation_;
        if (arrived_ == active_) {
            complete();
        } else {
            while (generation_ == generation) {
                changed_.wait_for(lock, std::chrono::milliseconds(1));
                if (generation_ != generation) break;
                lock.unlock();
                const bool stop = abort();
                lock.lock();
                if (stop && generation_ == generation) {
                    --arrived_;
                    drop(index);
                    return false;
                }
            }
        }
        out = result_;
        return true;
    }

    // The time-based variant: publishes like exchange() but waits for no one,
    // and returns the best of every start's latest publication in `out`.
    // False, as exchange(), once `start` has left.
    bool share(int start, const Score& score, std::shared_ptr<const void> solution, Best& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (left_[static_cast<std::size_t>(start)]) return false;
        publish(start, score, std::move(solution));
        out = best_published();
        return true;
    }

    // `start` stops searching: the others no longer wait for it. With a
    // solution, that is its last published best (a start that publishes at
    // its end is a candidate of every later epoch). Idempotent.
    void leave(int start, const Score& score = Score{},
               std::shared_ptr<const void> solution = nullptr) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto index = static_cast<std::size_t>(start);
        if (left_[index]) return;
        if (solution) publish(start, score, std::move(solution));
        drop(index);
    }

    bool has_left(int start) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return left_[static_cast<std::size_t>(start)];
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<Best> published_;
    std::vector<bool> left_;
    int active_;
    int arrived_ = 0;
    std::size_t generation_ = 0;
    std::uint64_t publications_ = 0;
    Best result_;

    void publish(int start, const Score& score, std::shared_ptr<const void> solution) {
        // Without a solution the start's best is the one it published last
        // (a start that took another's best keeps its own old publication,
        // score and solution together).
        if (!solution) return;
        Best& slot = published_[static_cast<std::size_t>(start)];
        slot.score = score;
        slot.start = start;
        slot.solution = std::move(solution);
        slot.id = ++publications_;
    }

    void drop(std::size_t index) {
        left_[index] = true;
        --active_;
        if (arrived_ > 0 && arrived_ == active_) complete();
    }

    Best best_published() const {
        Best best;
        for (const Best& slot : published_) {
            if (!slot.solution) continue;
            if (best.start < 0 || slot.score > best.score) best = slot;
        }
        return best;
    }

    // Every start still searching has arrived: the epoch's best is the best of
    // every start's latest publication, the lowest start on ties.
    void complete() {
        result_ = best_published();
        arrived_ = 0;
        ++generation_;
        changed_.notify_all();
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_SEARCH_COOPERATION_HPP
