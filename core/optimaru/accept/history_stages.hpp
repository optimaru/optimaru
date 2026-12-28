// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_ACCEPT_HISTORY_STAGES_HPP
#define OPTIMARU_ACCEPT_HISTORY_STAGES_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "optimaru/accept/acceptor.hpp"
#include "optimaru/accept/late_acceptance.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/settings.hpp"

namespace optimaru {

// Late acceptance in stages of growing history (AcceptanceSettings::history_growth). The step loop
// reports convergence and new bests, and asks for the acceptors. Times are fractions of the solve
// (StopCondition::progress()).
class HistoryStages {
public:
    // A history holds one Score per step, so its length is memory. At the cap a stage restarts with
    // the same length.
    static constexpr std::size_t kMaxHistory = std::size_t{1} << 20;
    // How many times the next stage's expected length the search goes without a new best, on kicks
    // alone, before that stage starts. On a small instance the kicks find what a stage does not.
    static constexpr double kKicksFirst = 4.0;

    HistoryStages(const Settings& config, bool custom_acceptor, const Score& start_score,
                  double now)
        : growth_(config.acceptance.history_growth),
          enabled_(growth_ > 1.0 && !custom_acceptor &&
                   config.acceptance.rule == AcceptanceRule::LateAcceptance),
          history_(std::clamp<std::size_t>(config.acceptance.history_length, 1, kMaxHistory)),
          start_score_(start_score),
          stage_start_(now),
          last_best_(now) {}

    bool enabled() const { return enabled_; }
    // Whether late acceptance has started over at least once.
    bool in_later_stage() const { return enabled_ && later_stage_; }
    std::size_t history() const { return history_; }
    // A stage has converged only when two histories have gone by without an improving move. Until
    // the search has beaten its start, only a new best counts as progress, as without stages.
    std::int64_t min_patience() const {
        return found_best_ ? 2 * static_cast<std::int64_t>(history_) : 0;
    }
    // Whether an improving move puts off the stall: inside a stage the search walks below the best.
    bool counts_improving_moves() const { return enabled_ && found_best_; }

    // Reports convergence; returns whether the next stage starts now. Records how long the stage
    // that just ended took.
    //
    // A search that stalls before it has beaten its start began at a local optimum (a solved warm
    // start, say). A stage would loosen nothing there and take the place of a kick, so the stages
    // end for the rest of the solve.
    bool on_converged(double now, bool no_kicks) {
        if (!found_best_) {
            enabled_ = false;
            return false;
        }
        if (stage_cost_ < 0.0 || in_stage_) stage_cost_ = now - stage_start_;
        in_stage_ = false;
        const double next_cost =
                stage_cost_ * static_cast<double>(next_history()) / static_cast<double>(history_);
        const bool stalled = no_kicks || now - last_best_ >= kKicksFirst * next_cost;
        return stalled && now + next_cost <= 1.0;
    }

    std::unique_ptr<Acceptor> start_next(double now) {
        history_ = next_history();
        stage_start_ = now;
        in_stage_ = true;
        later_stage_ = true;
        return acceptor(start_score_);
    }

    std::unique_ptr<Acceptor> acceptor(const Score& initial) const {
        return std::make_unique<LateAcceptance>(history_, initial);
    }

    void on_new_best(double now) {
        last_best_ = now;
        found_best_ = true;
    }

private:
    // Always longer than the current one below the cap, even for a factor close to 1.
    std::size_t next_history() const {
        const double grown = std::ceil(static_cast<double>(history_) * growth_);
        const std::size_t next = grown >= static_cast<double>(kMaxHistory)
                                         ? kMaxHistory
                                         : static_cast<std::size_t>(grown);
        return std::min(kMaxHistory, std::max(history_ + 1, next));
    }

    double growth_;
    bool enabled_;
    std::size_t history_;
    Score start_score_;
    double stage_start_;
    double stage_cost_ = -1.0;
    double last_best_;
    bool in_stage_ = false;
    bool later_stage_ = false;  // a stage has started since the search began
    bool found_best_ = false;   // a solution better than the start's
};

}  // namespace optimaru

#endif  // OPTIMARU_ACCEPT_HISTORY_STAGES_HPP
