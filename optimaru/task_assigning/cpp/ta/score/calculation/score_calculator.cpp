#include "ta/score/calculation/score_calculator.hpp"

#include <algorithm>
#include <cstdint>

#include "ta/constraints.hpp"

namespace ta {

Score levelScoreOf(const optimaru::DecomposedObjective<TaskAssigningSolution>& calculator) {
    const auto levels = calculator.level_scores();
    const std::int64_t soft = optimaru::round_score_level(levels.soft, "soft");
    double makespan = 0.0;
    for (const optimaru::ConstraintTotal& total : calculator.constraint_totals()) {
        if (total.level == optimaru::Level::Soft && total.name == "squaredMakespanCost")
            makespan += total.cost;
    }
    // Costs are positive, levels negative. The total of a pick that rewards (negative) stays in
    // soft2.
    const std::int64_t units =
            makespan > 0.0 ? optimaru::round_score_level(makespan, "soft") / kMakespanUnit : 0;
    return {static_cast<std::int64_t>(levels.hard),
            optimaru::round_score_level(levels.medium, "medium"), -units,
            soft + units * kMakespanUnit};
}

void ScoreCalculator::updateShadowVariables(TaskAssigningSolution& solution) {
    for (Task& task : solution.tasks) {
        task.employee = -1;
        task.startTime = kNullTime;
    }
    for (std::size_t e = 0; e < solution.employees.size(); ++e) {
        const Employee& employee = solution.employees[e];
        Minutes previousEndTime = 0;
        bool first = true;
        for (int taskIndex : employee.tasks) {
            Task& task = solution.tasks[taskIndex];
            task.employee = static_cast<int>(e);
            task.startTime =
                    first ? task.minStartTime : std::max(previousEndTime, task.minStartTime);
            previousEndTime = task.startTime + solution.taskDuration(task, static_cast<int>(e));
            first = false;
        }
    }
}

Score ScoreCalculator::score(TaskAssigningSolution& solution) {
    updateShadowVariables(solution);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(solution);
    solution.score = levelScoreOf(calculator);
    return solution.score;
}

}  // namespace ta
