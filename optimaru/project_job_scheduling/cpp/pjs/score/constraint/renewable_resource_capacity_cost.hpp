#ifndef PJS_SCORE_CONSTRAINT_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
#define PJS_SCORE_CONSTRAINT_RENEWABLE_RESOURCE_CAPACITY_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Demand on the renewable resources beyond their daily capacity. One total: the sum over (resource,
// day) of max(0, requirement of the allocations busy that day - capacity). The exponent shapes the
// total.
struct RenewableResourceCapacityCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RenewableResourceCapacityCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("renewableResourceCapacityCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().renewableExcess()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
