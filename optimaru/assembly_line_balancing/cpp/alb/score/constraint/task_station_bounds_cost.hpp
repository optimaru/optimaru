#ifndef ALB_SCORE_CONSTRAINT_TASK_STATION_BOUNDS_COST_HPP
#define ALB_SCORE_CONSTRAINT_TASK_STATION_BOUNDS_COST_HPP

#include <vector>

#include "alb/score/constraint/common.hpp"

namespace alb {

// Tasks outside [min_station, max_station]. A task on station s costs max(0, min_station - s) +
// max(0, s - max_station), the stations it is off. Per station: the sum over its tasks.
struct TaskStationBoundsCost final : PerTaskConstraint {
    static constexpr double kDefaultWeight = 1.0;
    static constexpr optimaru::Level kDefaultLevel = optimaru::Level::Hard;

    explicit TaskStationBoundsCost(double weight = kDefaultWeight)
        : PerTaskConstraint("taskStationBoundsCost", weight, kDefaultLevel) {}
    double taskCost(const AssemblyLineBalancingProblem& problem, int station,
                    int task) const override {
        const Task& t = problem.tasks[task];
        int outside = t.minStation > station ? t.minStation - station : 0;
        if (t.maxStation && station > *t.maxStation) outside += station - *t.maxStation;
        return static_cast<double>(outside);
    }
};

}  // namespace alb

#endif  // ALB_SCORE_CONSTRAINT_TASK_STATION_BOUNDS_COST_HPP
