#ifndef FL_SCORE_CONSTRAINT_FACILITY_CAPACITY_COST_HPP
#define FL_SCORE_CONSTRAINT_FACILITY_CAPACITY_COST_HPP

#include <algorithm>
#include <cstdint>

#include "fl/score/constraint/common.hpp"

namespace fl {

// Hard, weight 1: facilityCapacityCost — the demand a facility carries beyond
// its capacity. Raw cost per facility = max(0, assigned demand - capacity),
// so 0 = within capacity. A facility nobody uses is never penalized, even with
// a capacity below 0 (LoadConstraint does not ask about it).
//
// max(0, demand - capacity) is no sum of per-member terms, so the marginal
// cost of one consumer depends on what the others bring: FacilityLoads keeps
// that, and the delta is two evaluations of the clamp.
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
