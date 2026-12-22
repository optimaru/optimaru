#ifndef ST_SCORE_CONSTRAINT_CLASS_GAP_COST_HPP
#define ST_SCORE_CONSTRAINT_CLASS_GAP_COST_HPP

#include "st/score/constraint/occupancy.hpp"

namespace st::canon {

// classGapCost — soft, weight 10. Raw cost = the idle periods wedged inside
// a class's day (last - first + 1 - count over its busy periods), summed
// over (class, day), on the class-owned busy masks (one occupancy unit per
// lesson, so a merged lesson counts once); 0 = every class day is compact.
struct ClassGapCost final : OccupancyMetricConstraint {
    static constexpr double kDefaultWeight = 10.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Soft;

    explicit ClassGapCost(double weight = kDefaultWeight)
        : OccupancyMetricConstraint("classGapCost", weight, kDefaultLevel, Occupancy::kClassGap) {}
};

}  // namespace st::canon

#endif  // ST_SCORE_CONSTRAINT_CLASS_GAP_COST_HPP
