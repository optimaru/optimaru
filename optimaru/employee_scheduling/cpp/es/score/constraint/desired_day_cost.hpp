#ifndef ES_SCORE_CONSTRAINT_DESIRED_DAY_COST_HPP
#define ES_SCORE_CONSTRAINT_DESIRED_DAY_COST_HPP

#include "es/score/constraint/date_overlap_constraint.hpp"

namespace es {

// Reward: minus the minutes of the employee's shifts on their desired days, or minus 1 per such
// shift with `perDay`. Pinned shifts are left out. Never hard.
struct DesiredDayCost final : DateOverlapConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    template <typename Params>
    static std::unique_ptr<DesiredDayCost> from(const Params& params) {
        return std::make_unique<DesiredDayCost>(kDefaultWeight, params.get("per_day", false));
    }

    explicit DesiredDayCost(double weight = kDefaultWeight, bool perDay = false)
        : DateOverlapConstraint("desiredDayCost", weight, kDefaultLevel, &Employee::desiredDates,
                                -1.0, perDay) {
        reward = true;
        level_flippable = false;
    }
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_DESIRED_DAY_COST_HPP
