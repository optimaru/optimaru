#ifndef PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
#define PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_CAPACITY_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Hard, weight 1: nonRenewableResourceCapacityCost — for every
// non-renewable resource, how far the total requirement of all assigned
// execution modes exceeds its capacity. Raw cost (one global total) =
// sum over non-renewable resources of max(0, total requirement - capacity),
// in resource units, so 0 = every stock is within its capacity. A stock that
// is consumed once, so WHEN a job runs is irrelevant. The exponent shapes
// the total.
struct NonRenewableResourceCapacityCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit NonRenewableResourceCapacityCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("nonRenewableResourceCapacityCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().nonRenewableExcess()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
