#ifndef PJS_SCORE_CONSTRAINT_PROJECT_DELAY_COST_HPP
#define PJS_SCORE_CONSTRAINT_PROJECT_DELAY_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Days by which the projects end after their critical path (releaseDate + criticalPathDuration).
// One total: the sum over the projects of max(0, SINK endDate - criticalPathEndDate). The exponent
// shapes the total. The weight is in units of the level in effect: medium days by default, without
// the fold's 10^9.
struct ProjectDelayCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit ProjectDelayCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("projectDelayCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().projectDelay()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_PROJECT_DELAY_COST_HPP
