// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_STOP_STOP_CRITERION_HPP
#define OPTIMARU_STOP_STOP_CRITERION_HPP

#include "optimaru/stop/stop_state.hpp"

namespace optimaru {

// A stop rule of a use case's own (Solver::add_stop_criterion), asked once a step after the
// built-in limits. One that fires ends its own start of a multi-start run only.
//
// state.now is sampled every 64 steps or after a long move, so a time-based criterion may fire up
// to 63 steps late. progress() may be asked more than once per step: no side effects.
class StopCriterion {
public:
    virtual ~StopCriterion() = default;
    // True once the solve should stop.
    virtual bool reached(const StopState& state) = 0;
    // How far the solve is towards this criterion, 0 -> 1, or 0 if it does not measure that. It
    // should rise steadily: a jump from 0 to 1 cools simulated annealing at once.
    virtual double progress(const StopState& state) const {
        (void)state;
        return 0.0;
    }
};

}  // namespace optimaru

#endif  // OPTIMARU_STOP_STOP_CRITERION_HPP
