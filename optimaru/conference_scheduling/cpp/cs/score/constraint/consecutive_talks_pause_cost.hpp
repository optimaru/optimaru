#ifndef CS_SCORE_CONSTRAINT_CONSECUTIVE_TALKS_PAUSE_COST_HPP
#define CS_SCORE_CONSTRAINT_CONSECUTIVE_TALKS_PAUSE_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Two talks of one speaker without the minimum pause between them. Raw cost = both durations per
// pair of talks.
struct ConsecutiveTalksPauseCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit ConsecutiveTalksPauseCost(double weight = kDefaultWeight)
        : BreakdownConstraint("consecutiveTalksPauseCost", weight, kDefaultLevel,
                              &Breakdown::consecutiveTalksPauseCost) {}
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_CONSECUTIVE_TALKS_PAUSE_COST_HPP
