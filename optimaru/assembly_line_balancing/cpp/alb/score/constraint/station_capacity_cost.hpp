#ifndef ALB_SCORE_CONSTRAINT_STATION_CAPACITY_COST_HPP
#define ALB_SCORE_CONSTRAINT_STATION_CAPACITY_COST_HPP

#include <cstdint>
#include <vector>

#include "alb/score/constraint/common.hpp"

namespace alb {

// Processing time beyond the cycle time. Per station: max(0, summed duration - cycle time). Without
// a delta: the clamp makes a task's share depend on the whole station.
struct StationCapacityCost final : AlbUnitConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit StationCapacityCost(double weight = kDefaultWeight)
        : AlbUnitConstraint("stationCapacityCost", weight, kDefaultLevel) {}
    void on_reset(const AssemblyLineBalancingProblem& problem) override {
        detail::requirePrepared(problem);
    }
    double cost(const AssemblyLineBalancingProblem& problem, int /*unit*/,
                const std::vector<int>& members) const override {
        std::int64_t load = 0;
        for (int task : members) load += problem.tasks[task].duration;
        const std::int64_t over = load - problem.cycleTime;
        return over > 0 ? static_cast<double>(over) : 0.0;
    }
};

}  // namespace alb

#endif  // ALB_SCORE_CONSTRAINT_STATION_CAPACITY_COST_HPP
