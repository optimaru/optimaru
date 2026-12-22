#ifndef PJS_SCORE_CONSTRAINT_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
#define PJS_SCORE_CONSTRAINT_RENEWABLE_RESOURCE_CAPACITY_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Hard, weight 1: renewableResourceCapacityCost — for every (renewable
// resource, day), how far the total requirement of the allocations busy that
// day exceeds its capacity. Raw cost (one global total) = sum over (renewable
// resource, day) of max(0, requirement busy that day - capacity), in
// resource-unit-days, so 0 = no resource is over capacity on any day. A
// capacity that refreshes daily, so this one is entirely about WHEN jobs run:
// it reads the whole date chain. The exponent shapes the total.
struct RenewableResourceCapacityCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit RenewableResourceCapacityCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("renewableResourceCapacityCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().renewableExcess()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_RENEWABLE_RESOURCE_CAPACITY_COST_HPP
