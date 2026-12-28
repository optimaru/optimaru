#ifndef CS_SCORE_CONSTRAINT_DIFFERENT_DAY_TALKS_COST_HPP
#define CS_SCORE_CONSTRAINT_DIFFERENT_DAY_TALKS_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two talks sharing content or a theme track on different days. Raw cost = (shared content tags +
// shared themes) x both durations per pair.
struct DifferentDayTalksCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit DifferentDayTalksCost(double weight = kDefaultWeight)
        : BreakdownConstraint("differentDayTalksCost", weight, kDefaultLevel,
                              &Breakdown::differentDayTalksCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_DIFFERENT_DAY_TALKS_COST_HPP
