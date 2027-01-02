#ifndef ES_SCORE_CONSTRAINT_UNDESIRED_DAY_COST_HPP
#define ES_SCORE_CONSTRAINT_UNDESIRED_DAY_COST_HPP

#include "es/score/constraint/date_overlap_constraint.hpp"

namespace es {

// The minutes of the employee's shifts on their undesired days, or 1 per such shift with `perDay`.
// Pinned shifts are left out.
struct UndesiredDayCost final : DateOverlapConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    template <typename Params>
    static std::unique_ptr<UndesiredDayCost> from(const Params& params) {
        return std::make_unique<UndesiredDayCost>(kDefaultWeight, params.get("per_day", false));
    }

    explicit UndesiredDayCost(double weight = kDefaultWeight, bool perDay = false)
        : DateOverlapConstraint("undesiredDayCost", weight, kDefaultLevel,
                                &Employee::undesiredDates, +1.0, perDay) {}
};

}  // namespace es

#endif  // ES_SCORE_CONSTRAINT_UNDESIRED_DAY_COST_HPP
