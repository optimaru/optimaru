// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PERTURBATION_STALL_WATCH_HPP
#define OPTIMARU_PERTURBATION_STALL_WATCH_HPP

#include <algorithm>
#include <cstdint>

#include "optimaru/score/score.hpp"

namespace optimaru {

// When the search counts as stalled. A run is what lies between two restarts
// of the acceptor (a kick, a stage of late acceptance), and it is judged by
// itself: it has stalled when it has not beaten its own best for a while,
// however far that is below the best of the solve. Judged by the solve's best,
// a run after a kick would have to beat it in time or count as a failure,
// and a search that is done with a small instance in a second would spend the
// other 29 waiting.
//
// "A while" is the longest of:
//   - the trigger (PerturbationSettings::unimproved_step_trigger), doubled by
//     every kick that brought no new best of the solve, up to kMaxWait times
//     the trigger or kStepsPerItem steps for each entity (element), whichever
//     is more: a large instance needs a longer run to get back to where the
//     kick took it from. A new best sets it back;
//   - kUsualGaps times the steps the runs usually go between two bests: on a
//     large instance late acceptance improves every 10^5 to 10^6 steps, and a
//     fixed trigger would kick it in mid-progress;
//   - what the caller asks for (HistoryStages::min_patience).
class StallWatch {
public:
    static constexpr std::int64_t kMaxWait = 8;
    static constexpr std::int64_t kStepsPerItem = 1000;
    static constexpr std::int64_t kUsualGaps = 8;

    // `size`: the entities, in a sequence problem the elements. A trigger of 0
    // counts as 1: doubled it would stay 0, and every step would be a kick.
    StallWatch(std::int64_t trigger, int size, const Score& start)
        : trigger_(std::max<std::int64_t>(1, trigger)),
          longest_(std::max(kMaxWait * trigger_, kStepsPerItem * size)),
          wait_(trigger_),
          run_best_(start) {}

    bool stalled(std::int64_t min_patience) const {
        return idle_ >= std::max({wait_, kUsualGaps * usual_gap_, min_patience});
    }

    // A run starts from a solution of that score.
    void start_run(const Score& score) {
        run_best_ = score;
        idle_ = 0;
        since_best_ = 0;
    }
    // After every step: the score the search stands at.
    void on_step(const Score& score) {
        ++since_best_;
        if (score > run_best_) {
            run_best_ = score;
            usual_gap_ = usual_gap_ == 0 ? since_best_ : (3 * usual_gap_ + since_best_) / 4;
            idle_ = 0;
            since_best_ = 0;
        } else {
            ++idle_;
        }
    }
    // Asks again after another wait without calling the run over.
    void wait_again() { idle_ = 0; }

    void on_kick() { wait_ = std::min(2 * wait_, longest_); }
    void on_new_best() { wait_ = trigger_; }

private:
    std::int64_t trigger_;
    std::int64_t longest_;
    std::int64_t wait_;
    Score run_best_;
    std::int64_t idle_ = 0;        // steps that count toward the stall
    std::int64_t since_best_ = 0;  // steps since the run's best (or its start)
    std::int64_t usual_gap_ = 0;   // moving average of since_best_ at a new one
};

}  // namespace optimaru

#endif  // OPTIMARU_PERTURBATION_STALL_WATCH_HPP
