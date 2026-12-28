// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_STOP_STOP_CONDITION_HPP
#define OPTIMARU_STOP_STOP_CONDITION_HPP

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/stop/max_runtime.hpp"
#include "optimaru/stop/max_steps.hpp"
#include "optimaru/stop/no_improvement_steps.hpp"
#include "optimaru/stop/no_improvement_time.hpp"
#include "optimaru/stop/stop_criterion.hpp"
#include "optimaru/stop/stop_requested.hpp"
#include "optimaru/stop/stop_state.hpp"
#include "optimaru/stop/target_score.hpp"

namespace optimaru {

// When a solve ends: at the head of every step, as soon as ANY of these holds, asked in this order
// (one file each in this folder):
//
//   StopRequested       request_stop() was called, or a run-scoped stop flag was raised
//   MaxRuntime          Limits::time_limit since Limits::started_at (always set)
//   NoImprovementTime   Limits::stall_time_limit since the last new best (0 = off)
//   MaxSteps            Limits::step_limit steps were taken (0 = off)
//   NoImprovementSteps  Limits::stall_step_limit steps since the last new best (0 = off)
//   TargetScore         the best score reached Limits::target_score
//
// then the use case's own criteria (Solver::add_stop_criterion). The clock is read in batches
// (should_stop).
class StopCondition {
public:
    explicit StopCondition(const Limits& limits, const std::atomic<bool>* stop_requested = nullptr,
                           const std::atomic<bool>* run_stop = nullptr,
                           std::vector<std::unique_ptr<StopCriterion>> custom = {})
        : requested_(stop_requested, run_stop),
          runtime_(limits.time_limit),
          stall_time_(limits.stall_time_limit),
          steps_(limits.step_limit),
          stall_steps_(limits.stall_step_limit),
          target_(limits.target_score),
          custom_(std::move(custom)) {
        // The time limit counts from the caller's start when it gave one. The stall limits count
        // from here, so the construction's time counts as time without a new best.
        state_.now = StopClock::now();
        state_.start =
                limits.started_at == StopClock::time_point{} ? state_.now : limits.started_at;
        state_.last_improvement = state_.now;
    }

    bool should_stop(std::int64_t step, const Score& best_score, bool force_time_check = false) {
        if (requested_.reached()) return true;
        // Reading the clock after every move cost up to 16% of a solve, so sample it every 64
        // moves. Callers force a sample after a long move. Step limits and request_stop stay exact.
        if (force_time_check || (step & 63) == 0) state_.now = StopClock::now();
        state_.step = step;
        state_.best_score = best_score;
        if (runtime_.reached(state_) || stall_time_.reached(state_) || steps_.reached(state_) ||
            stall_steps_.reached(state_) || target_.reached(state_)) {
            return true;
        }
        for (const auto& criterion : custom_) {
            if (criterion->reached(state_)) return true;
        }
        return false;
    }

    // Whether a search that pauses (a build's step hook, settings.hpp) should stop waiting: a stop
    // request or the time limit. The stall limits do not count the pause (pause()).
    bool interrupted() {
        if (requested_.reached()) return true;
        state_.now = StopClock::now();
        return runtime_.reached(state_);
    }

    void pause(StopClock::duration paused) { state_.last_improvement += paused; }

    // Call whenever the best score improves (feeds the stall limits).
    void on_improvement(std::int64_t step) {
        // Sampled here, so that the stall time counts from the exact improvement.
        state_.last_improvement = StopClock::now();
        state_.last_improvement_step = step;
    }

    // 0 -> 1 over the run, for simulated annealing and the history stages: the larger of the
    // fraction of time_limit used and the fraction of step_limit taken. While the steps lead, it is
    // the same on every run of a seed.
    double progress() const {
        // should_stop() has just sampled the clock; do not read it again.
        double g = std::max(runtime_.progress(state_), steps_.progress(state_));
        for (const auto& criterion : custom_) g = std::max(g, criterion->progress(state_));
        return g < 0.0 ? 0.0 : (g > 1.0 ? 1.0 : g);
    }

private:
    StopRequested requested_;
    MaxRuntime runtime_;
    NoImprovementTime stall_time_;
    MaxSteps steps_;
    NoImprovementSteps stall_steps_;
    TargetScore target_;
    std::vector<std::unique_ptr<StopCriterion>> custom_;
    StopState state_;
};

}  // namespace optimaru

#endif  // OPTIMARU_STOP_STOP_CONDITION_HPP
