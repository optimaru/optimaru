#ifndef TA_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP
#define TA_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP

#include "ta/score/constraint/common.hpp"

namespace ta {

// Skills a task's type requires and its employee lacks. Per employee: the missing skills summed
// over the tasks, so one task can add more than 1.
struct RequiredSkillCost final : detail::ChainTermConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RequiredSkillCost(double weight = kDefaultWeight)
        : ChainTermConstraint("requiredSkillCost", weight, kDefaultLevel,
                              detail::TaskChains::kMissingTerm) {}
};

}  // namespace ta

#endif  // TA_SCORE_CONSTRAINT_REQUIRED_SKILL_COST_HPP
