#ifndef CL_SCORE_CONSTRAINT_STOP_ZONE_COST_HPP
#define CL_SCORE_CONSTRAINT_STOP_ZONE_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// Hard, weight 1: stopZoneCost -- an item reaches outside its stop's zone.
// With problem.stopZones every container's length is cut into one band per
// listed stop, door side first (the first ends at the door, each next one
// where the one before it starts, the last reaches back to the closed end).
// Raw cost per container = its placed items
// whose unloadOrder has a zone and whose x-range is not inside that band. 0
// without zones, and for the items of stops without one.
struct StopZoneCost final : detail::PackedConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit StopZoneCost(double weight = kDefaultWeight)
        : PackedConstraint("stopZoneCost", weight, kDefaultLevel) {}

    double cost(const ContainerLoadingProblem& problem, int unit,
                const std::vector<int>& members) const override {
        if (!problem.anyStopZone || members.empty()) return 0.0;
        return static_cast<double>(zoneCrossings(problem, unit, packing(problem, unit, members)));
    }
};

}  // namespace cl

#endif  // CL_SCORE_CONSTRAINT_STOP_ZONE_COST_HPP
