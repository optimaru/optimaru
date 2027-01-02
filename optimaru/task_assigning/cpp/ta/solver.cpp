#include "ta/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

#include "ta/constraints.hpp"
#include "ta/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ta/ext/moves.hpp")
#include "ta/ext/moves.hpp"
#endif

namespace ta {

namespace {

optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const TaskAssigningSolution& solution) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);
    optimaru::set_late_acceptance(engineConfig.acceptance, config.history_length,
                                  std::clamp<std::size_t>(8 * solution.tasks.size(), 400, 3200));
    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;
    return engineConfig;
}

// One start. Leaves the best solution in `solution`, with the score of `calculator`.
void runEngine(const Solver::Config& config, TaskAssigningSolution& solution,
               optimaru::DecomposedObjective<TaskAssigningSolution>& calculator) {
    optimaru::Settings engineConfig = buildEngineConfig(config, solution);
    if (config.on_new_best) {
        // The engine reports a new best right after the working solution became it, so the
        // calculator has its levels.
        engineConfig.run.on_new_best = [&config, &calculator](std::int64_t step,
                                                              const optimaru::Score&) {
            config.on_new_best(step, levelScoreOf(calculator));
        };
    }
    optimaru::Solver<TaskAssigningSolution> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config);
    solution.score = fromEngineScore(engine.solve(solution, calculator));
}

}  // namespace

void Solver::solve(TaskAssigningSolution& solution) {
    if (solution.tasks.empty() || solution.employees.empty()) {
        // Nothing to plan: score the input.
        ScoreCalculator::score(solution);
        return;
    }
    optimaru::check_config(config_);

    optimaru::solve_parallel_starts(
            config_, solution,
            [](const Solver::Config& config, TaskAssigningSolution& candidate, int /*start*/) {
                DecomposedCalculator calculator;
                addDefaultConstraints(calculator);
                runEngine(config, candidate, calculator);
            });
    // Also sets the derived task fields.
    ScoreCalculator::score(solution);
}

void Solver::solve(TaskAssigningSolution& solution,
                   optimaru::DecomposedObjective<TaskAssigningSolution>& calculator) {
    optimaru::check_config(config_);
    if (!solution.tasks.empty() && !solution.employees.empty()) {
        runEngine(config_, solution, calculator);
    }

    // Leaves the calculator on the final solution, so constraint_totals() explains solution.score.
    ScoreCalculator::updateShadowVariables(solution);
    calculator.rebuild(solution);
    calculator.score();
    solution.score = levelScoreOf(calculator);
}

}  // namespace ta
