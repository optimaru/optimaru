#ifndef CL_SCORE_CONSTRAINT_STOP_ZONE_COST_HPP
#define CL_SCORE_CONSTRAINT_STOP_ZONE_COST_HPP

#include "cl/score/constraint/common.hpp"

namespace cl {

// Items outside their stop's zone. Per container: its placed items whose unloadOrder has a zone
// (problem.stopZones) and whose x-range is not inside it.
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
