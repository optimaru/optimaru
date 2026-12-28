#ifndef FL_SCORE_CONSTRAINT_FACILITY_CAPACITY_COST_HPP
#define FL_SCORE_CONSTRAINT_FACILITY_CAPACITY_COST_HPP

#include <algorithm>
#include <cstdint>

#include "fl/score/constraint/common.hpp"

namespace fl {

// Demand beyond the capacity. Per facility: max(0, assigned demand - capacity). A facility without
// consumers costs nothing, even with a capacity below 0. FacilityLoads keeps the demand, so a delta
// evaluates the clamp twice.
struct FacilityCapacityCost final
    : optimaru::LoadConstraint<FacilityCapacityCost, FacilityLocationProblem, FacilityLoads> {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit FacilityCapacityCost(double weight = kDefaultWeight)
        : LoadConstraint("facilityCapacityCost", weight, kDefaultLevel) {}
    std::int64_t load_cost(const FacilityLocationProblem& problem, int unit,
                           std::int64_t load) const {
        return std::max<std::int64_t>(0, load - problem.facilities[unit].capacity);
    }
};

}  // namespace fl

#endif  // FL_SCORE_CONSTRAINT_FACILITY_CAPACITY_COST_HPP
