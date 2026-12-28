#include "ta/solver.hpp"

#include <algorithm>
#include <memory>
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

// The engine's Settings for a Config, for both solve() overloads.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const TaskAssigningSolution& solution, int parallel_starts) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = parallel_starts;
    if (config.on_new_best) {
        auto on_new_best = config.on_new_best;
        engineConfig.run.on_new_best = [on_new_best](std::int64_t step,
                                                     const optimaru::Score& score) {
            on_new_best(step, fromEngineScore(score));
        };
    }
    engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * solution.tasks.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;
    return engineConfig;
}

// The four levels as the calculator keeps them. Decoding the folded engine score would turn a
// medium total of 10^9 or more into hard units. soft1 is the whole kMakespanUnit units of the
// squaredMakespanCost picks on soft, soft2 the rest of the level. A division of the total by 10^7
// would move one unit into soft1 when the end times reach 10^7. soft1 * 10^7 + soft2 is always the
// soft level.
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

}  // namespace

void Solver::solve(TaskAssigningSolution& solution) {
    if (solution.tasks.empty() || solution.employees.empty()) {
        // Nothing to plan: score the input.
        ScoreCalculator::score(solution);
        return;
    }
    optimaru::check_config(config_);

    // Each start has its own default assembly, because an assembly has state.
    optimaru::Solver<TaskAssigningSolution> engine(
            buildEngineConfig(config_, solution, std::max(1, config_.parallel_solver_count)));
    engine.solve_multistart(solution, [] {
        auto calculator = std::make_unique<DecomposedCalculator>();
        addDefaultConstraints(*calculator);
        return calculator;
    });

    // The full recompute also sets the derived task fields of the best solution.
    ScoreCalculator::score(solution);
}

void Solver::solve(TaskAssigningSolution& solution,
                   optimaru::DecomposedObjective<TaskAssigningSolution>& calculator) {
    optimaru::check_config(config_);
    if (!solution.tasks.empty() && !solution.employees.empty()) {
        // One start only: the caller's calculator cannot be cloned.
        optimaru::Settings engineConfig = buildEngineConfig(config_, solution, 1);
        if (config_.on_new_best) {
            // The engine reports a new best right after the working solution became it, so the
            // calculator has its levels.
            auto callback = config_.on_new_best;
            engineConfig.run.on_new_best = [callback, &calculator](std::int64_t step,
                                                                   const optimaru::Score&) {
                callback(step, levelScoreOf(calculator));
            };
        }
        auto engine = optimaru::Solver<TaskAssigningSolution>(std::move(engineConfig));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        engine.solve(solution, calculator);
    }

    // Leaves the calculator on the final solution, so constraint_totals() explains solution.score.
    ScoreCalculator::updateShadowVariables(solution);
    calculator.rebuild(solution);
    calculator.score();
    solution.score = levelScoreOf(calculator);
}

}  // namespace ta
