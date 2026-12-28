#ifndef CS_SCORE_CONSTRAINT_AUDIENCE_LEVEL_DIVERSITY_COST_HPP
#define CS_SCORE_CONSTRAINT_AUDIENCE_LEVEL_DIVERSITY_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Reward: talks in one timeslot with different audience levels. Raw cost = -(slot duration) per
// such pair.
struct AudienceLevelDiversityCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AudienceLevelDiversityCost(double weight = kDefaultWeight)
        : BreakdownConstraint("audienceLevelDiversityCost", weight, kDefaultLevel,
                              &Breakdown::audienceLevelDiversityCost, -1) {
        reward = true;  // raw cost <= 0; level='hard' is refused
        level_flippable = false;
    }
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_AUDIENCE_LEVEL_DIVERSITY_COST_HPP
