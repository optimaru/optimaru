#include "ta/solver.hpp"

#include <algorithm>
#include <memory>
#include <utility>

#include "ta/constraints.hpp"
#include "ta/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("ta/ext/moves.hpp")
#include "ta/ext/moves.hpp"
#endif

namespace ta {

namespace {

// Translates a domain Config into the engine's Settings: termination,
// late acceptance, the sequence move mix and the ALNS knobs. Shared by both
// solve() overloads.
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
    // history_length 0 = auto-scale with the instance (see Config).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * solution.tasks.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    auto& moves = engineConfig.moves;
    moves.relocate_weight = config.relocate_weight;
    moves.list_swap_weight = config.list_swap_weight;
    moves.two_opt_weight = config.two_opt_weight;
    moves.or_opt_weight = config.or_opt_weight;
    moves.tail_swap_weight = config.tail_swap_weight;
    return engineConfig;
}

// The domain Score of a plugin calculator, read from its three accumulators
// (level_scores(), before the BelowHard fold) rather than decoded from the
// folded engine hard: the decode would misfile a medium total of 10^9 or more
// as hard units and turns a saturated fold into nonsense. The soft level is
// split into soft1 / soft2 by what makes it up, not by dividing the total:
// soft1 is the whole kMakespanUnit units of the squaredMakespanCost picks on
// the soft level, soft2 everything else on it. At the default weights that is
// exactly (sum of end^2, weighted end times), also when the weighted end
// times reach 10^7, where `soft / 10^7` and `soft % 10^7` carried one unit of
// soft2 into soft1. soft1 * 10^7 + soft2 is always the soft level.
Score levelScoreOf(const optimaru::DecomposedObjective<TaskAssigningSolution>& calculator) {
    const auto levels = calculator.level_scores();
    const std::int64_t soft = optimaru::round_score_level(levels.soft, "soft");
    double makespan = 0.0;
    for (const optimaru::ConstraintTotal& total : calculator.constraint_totals()) {
        if (total.level == optimaru::Level::Soft && total.name == "squaredMakespanCost")
            makespan += total.cost;
    }
    // Costs are positive, levels negative. A reward-shaped pick (a negative
    // total) is left in soft2.
    const std::int64_t units =
            makespan > 0.0 ? optimaru::round_score_level(makespan, "soft") / kMakespanUnit : 0;
    return {static_cast<std::int64_t>(levels.hard),
            optimaru::round_score_level(levels.medium, "medium"), -units,
            soft + units * kMakespanUnit};
}

}  // namespace

void Solver::solve(TaskAssigningSolution& solution) {
    if (solution.tasks.empty() || solution.employees.empty()) {
        // Nothing to plan (or nobody to plan for): just score the input.
        ScoreCalculator::score(solution);
        return;
    }
    optimaru::check_config(config_);

    // Cheapest-insertion construction + late-acceptance local search over
    // the sequence moves (+ ALNS kicks), multi-start parallel when
    // parallel_solver_count > 1. Each start scores on a default constraint
    // assembly of its own (the assemblies are stateful).
    optimaru::Solver<TaskAssigningSolution> engine(
            buildEngineConfig(config_, solution, std::max(1, config_.parallel_solver_count)));
    engine.solve_multistart(solution, [] {
        auto calculator = std::make_unique<DecomposedCalculator>();
        addDefaultConstraints(*calculator);
        return calculator;
    });

    // The final score: the full recompute, which scores the six constraints
    // at their default weights exactly as the default assembly does, and
    // re-derives the task fields (employee, startTime) on the best solution.
    ScoreCalculator::score(solution);
}

void Solver::solve(TaskAssigningSolution& solution,
                   optimaru::DecomposedObjective<TaskAssigningSolution>& calculator) {
    optimaru::check_config(config_);
    if (!solution.tasks.empty() && !solution.employees.empty()) {
        // Single-start: the caller-owned calculator cannot be cloned, so the
        // multi-start factory would have nothing to hand its extra workers.
        optimaru::Settings engineConfig = buildEngineConfig(config_, solution, 1);
        if (config_.on_new_best) {
            // The engine reports a new best right after the working solution
            // became it, so the calculator holds exactly that solution:
            // report its levels like the final solution.score below.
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

    // Recompute the derived task fields (employee, startTime) on the best
    // solution, then score it with the caller's constraint assembly (custom
    // weights included), leaving the calculator primed on it so
    // constraint_totals() explains exactly this score.
    ScoreCalculator::updateShadowVariables(solution);
    calculator.rebuild(solution);
    calculator.score();
    solution.score = levelScoreOf(calculator);
}

}  // namespace ta
