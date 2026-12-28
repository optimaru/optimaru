#ifndef PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
#define PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_CAPACITY_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Demand on the non-renewable resources beyond their capacity, whenever the jobs run. One total:
// the sum over the resources of max(0, requirement of all assigned modes - capacity). The exponent
// shapes the total.
struct NonRenewableResourceCapacityCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit NonRenewableResourceCapacityCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("nonRenewableResourceCapacityCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().nonRenewableExcess()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_NON_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
