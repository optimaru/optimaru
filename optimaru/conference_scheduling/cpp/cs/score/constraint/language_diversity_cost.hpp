#ifndef CS_SCORE_CONSTRAINT_LANGUAGE_DIVERSITY_COST_HPP
#define CS_SCORE_CONSTRAINT_LANGUAGE_DIVERSITY_COST_HPP

#include "cs/score/constraint/common.hpp"

namespace cs {

// Reward: talks in one timeslot in different languages. Raw cost = -(slot duration) per such pair.
struct LanguageDiversityCost final : BreakdownConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit LanguageDiversityCost(double weight = kDefaultWeight)
        : BreakdownConstraint("languageDiversityCost", weight, kDefaultLevel,
                              &Breakdown::languageDiversityCost, -1) {
        reward = true;  // raw cost <= 0; level='hard' is refused
        level_flippable = false;
    }
};

}  // namespace cs

#endif  // CS_SCORE_CONSTRAINT_LANGUAGE_DIVERSITY_COST_HPP
