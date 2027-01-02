#include "op/score/calculation/score_calculator.hpp"

#include <vector>

#include "op/constraints.hpp"

namespace op {

void ScoreCalculator::updateShadowVariables(OrderPickingSolution& solution) {
    for (PickTask& task : solution.pickTasks) {
        task.trolleyIndex = -1;
        task.previousPickTask = -1;
        task.nextPickTask = -1;
    }
    for (int t = 0; t < static_cast<int>(solution.trolleys.size()); ++t) {
        const std::vector<int>& list = solution.trolleys[t].pickTaskIndices;
        for (int p = 0; p < static_cast<int>(list.size()); ++p) {
            PickTask& task = solution.pickTasks[list[p]];
            task.trolleyIndex = t;
            task.previousPickTask = p > 0 ? list[p - 1] : -1;
            task.nextPickTask = p + 1 < static_cast<int>(list.size()) ? list[p + 1] : -1;
        }
    }
}

Score ScoreCalculator::score(OrderPickingSolution& solution) {
    updateShadowVariables(solution);
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    calculator.rebuild(solution);
    solution.score = calculator.score();
    return solution.score;
}

}  // namespace op
