#ifndef CS_SCORE_CONSTRAINT_AUDIENCE_TYPE_DIVERSITY_COST_HPP
#define CS_SCORE_CONSTRAINT_AUDIENCE_TYPE_DIVERSITY_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Reward: talks in one timeslot that share an audience type (despite the name). Raw cost = -(shared
// audience types x slot duration) per pair.
struct AudienceTypeDiversityCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit AudienceTypeDiversityCost(double weight = kDefaultWeight)
        : BreakdownConstraint("audienceTypeDiversityCost", weight, kDefaultLevel,
                              &Breakdown::audienceTypeDiversityCost, -1) {
        reward = true;  // raw cost <= 0; level='hard' is refused
        level_flippable = false;
    }
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_AUDIENCE_TYPE_DIVERSITY_COST_HPP
