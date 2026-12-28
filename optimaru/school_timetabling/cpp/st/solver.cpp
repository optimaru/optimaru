#include "st/solver.hpp"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "st/constraints.hpp"
#include "st/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

namespace st {

void Solver::solve(Timetable& table) {
    ScoreCalculator::prepare(table);  // intern ids / build slot adjacency
    if (table.lessons.empty() || table.slotRoomCount() == 0) {
        ScoreCalculator::score(table);
        return;
    }
    optimaru::check_config(config_);

    optimaru::Settings engineConfig = optimaru::settings_from(config_);
    engineConfig.run.parallel_starts = std::max(1, config_.parallel_solver_count);
    engineConfig.acceptance.history_length =
            config_.history_length != 0
                    ? config_.history_length
                    : std::clamp<std::size_t>(8 * table.lessons.size(), 400, 3200);
    engineConfig.moves.change_weight = config_.change_weight;
    engineConfig.moves.swap_weight = config_.swap_weight;
    // Automatic: a budget share of 0.2 where it pays (see Config), else off. settings_from() has
    // copied a weight >= 0.
    if (config_.ruin_recreate_as_move_weight < 0.0) {
        const int cells = table.slotRoomCount();
        engineConfig.strategies.ruin_recreate_weight =
                (cells >= 900 && cells <= 1300) ? 0.2 / cells : 0.0;
    }
    engineConfig.strategies.descent_weight = config_.descent_weight;
    engineConfig.strategies.descent_max_sweeps = config_.descent_max_sweeps;

    if (config_.same_group_nearby) {
        auto groupOf = std::make_shared<std::vector<int>>();
        groupOf->reserve(table.lessons.size());
        std::vector<std::size_t> groupSize(std::max(1, table.groupCount), 0);
        for (const Lesson& lesson : table.lessons) {
            groupOf->push_back(lesson.groupId);
            ++groupSize[lesson.groupId];
        }
        const std::size_t maxGroupSize = *std::max_element(groupSize.begin(), groupSize.end());
        engineConfig.selection.nearby.distance = [groupOf](int a, int b) {
            return (*groupOf)[a] == (*groupOf)[b] ? 0.0 : 1.0;
        };
        engineConfig.selection.nearby.size = std::max(1, static_cast<int>(maxGroupSize) - 1);
        engineConfig.selection.nearby.probability = config_.same_group_nearby_probability;
    }

    // Every parallel start gets its own assembly, because assemblies have state. The nearby
    // distance only reads classOf, so the starts can share it.
    auto engine = optimaru::Solver<Timetable>(std::move(engineConfig));
    engine.solve_multistart(table, [] {
        auto calculator = std::make_unique<optimaru::DecomposedObjective<Timetable>>();
        addQuickstartConstraints(*calculator);
        return calculator;
    });

    // The final score: a full recompute on the best solution.
    table.score = ScoreCalculator::score(table);
}

}  // namespace st
