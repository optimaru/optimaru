#ifndef PJS_SCORE_CONSTRAINT_PROJECT_DELAY_COST_HPP
#define PJS_SCORE_CONSTRAINT_PROJECT_DELAY_COST_HPP

#include "pjs/score/constraint/common.hpp"

namespace pjs {

// Medium, weight 1: projectDelayCost — the days each project's SINK
// allocation ends past that project's critical-path end date
// (releaseDate + criticalPathDuration). Raw cost (one global total) = sum
// over projects of max(0, SINK endDate - criticalPathEndDate), in days, so
// 0 = every project ends on or before its critical-path end date. Projects
// finishing early cost nothing; only lateness counts. The exponent shapes
// the total.
//
// The weight is in MEDIUM units (kMediumFold in domain.hpp folds medium into
// the engine's soft level as `medium * 10^9`); hard() makes it 1 hard per
// day, soft() 1 soft per day (outside the fold), and an explicit weight
// is in units of the level in effect (medium by default).
struct ProjectDelayCost final : ScheduleDatesConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Medium;

    explicit ProjectDelayCost(double weight = kDefaultWeight)
        : ContextGlobalConstraint("projectDelayCost", weight, kDefaultLevel) {}
    double cost() const override { return static_cast<double>(context().projectDelay()); }
};

}  // namespace pjs

#endif  // PJS_SCORE_CONSTRAINT_PROJECT_DELAY_COST_HPP
