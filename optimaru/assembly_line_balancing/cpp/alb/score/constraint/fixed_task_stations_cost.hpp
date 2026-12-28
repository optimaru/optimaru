#ifndef ALB_SCORE_CONSTRAINT_FIXED_TASK_STATIONS_COST_HPP
#define ALB_SCORE_CONSTRAINT_FIXED_TASK_STATIONS_COST_HPP

#include <vector>

#include "alb/score/constraint/common.hpp"

namespace alb {

// Tasks on another station than their fixed_station. Per station: the number of such tasks. It is a
// cost, not a pin: a start may break it.
struct FixedTaskStationsCost final : PerTaskConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit FixedTaskStationsCost(double weight = kDefaultWeight)
        : PerTaskConstraint("fixedTaskStationsCost", weight, kDefaultLevel) {}
    double taskCost(const AssemblyLineBalancingProblem& problem, int station,
                    int task) const override {
        const Task& t = problem.tasks[task];
        return t.fixedStation && *t.fixedStation != station ? 1.0 : 0.0;
    }
};

}  // namespace alb

#endif  // ALB_SCORE_CONSTRAINT_FIXED_TASK_STATIONS_COST_HPP
