#include "ba/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>

#include "ba/constraints.hpp"
#include "ba/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ba/ext/moves.hpp")
#include "ba/ext/moves.hpp"
#endif

namespace ba {

namespace {

// The engine's Settings for a Config. The nearby distance reads `plan`, so the caller keeps it
// alive for the whole solve.
optimaru::Settings buildEngineConfig(const Solver::Config& config, const BedPlan& plan) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    if (config.on_new_best) {
        auto on_new_best = config.on_new_best;
        engineConfig.run.on_new_best = [on_new_best](std::int64_t step,
                                                     const optimaru::Score& score) {
            on_new_best(step, fromEngineScore(score));
        };
    }
    engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);
    optimaru::set_late_acceptance(engineConfig.acceptance, config.history_length,
                                  std::clamp<std::size_t>(8 * plan.stays.size(), 8000, 12000));
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth; tuned
    // on the benchmark at 30 s). Not for a solve that starts from a given solution: a stage would
    // take the place of the kicks.
    if (optimaru::nothing_placed(plan)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    // The descent's share of the steps: weight * number of values = 0.2.
    engineConfig.strategies.descent_weight = 0.2 / static_cast<double>(plan.beds.size() + 1);

    // Two stays are close when they occupy nearly the same nights. Such a pair can trade beds
    // without a new conflict, and the related ruin removes stays that compete for the same nights.
    if (config.nearby_probability > 0.0) {
        const BedPlan* planPtr = &plan;
        engineConfig.selection.nearby.distance = [planPtr](int a, int b) {
            const Stay& x = planPtr->stays[a];
            const Stay& y = planPtr->stays[b];
            return static_cast<double>(std::abs(x.arrivalDay - y.arrivalDay) +
                                       std::abs(x.departureDay - y.departureDay));
        };
        engineConfig.selection.nearby.size = std::max(1, config.nearby_size);
        engineConfig.selection.nearby.probability = config.nearby_probability;
    }
    return engineConfig;
}

// One single-threaded solve on the caller's calculator. The engine announces a new best right after
// the working solution became it, so on_new_best can read the levels from the calculator.
void solveSingle(const Solver::Config& config, BedPlan& plan,
                 optimaru::DecomposedObjective<BedPlan>& calculator) {
    optimaru::Settings engineConfig = buildEngineConfig(config, plan);
    if (config.on_new_best) {
        auto on_new_best = config.on_new_best;
        engineConfig.run.on_new_best = [on_new_best, &calculator](std::int64_t step,
                                                                  const optimaru::Score&) {
            on_new_best(step, ScoreCalculator::levelsOf(calculator));
        };
    }

    optimaru::Solver<BedPlan> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config, MoveContext{config, plan, calculator});
    engine.solve(plan, calculator);
}

// The same on the default constraints.
void solveSingle(const Solver::Config& config, BedPlan& plan) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    solveSingle(config, plan, calculator);
}

}  // namespace

void Solver::solve(BedPlan& plan) {
    ScoreCalculator::prepare(plan);  // intern equipment ids / priorities
    if (plan.stays.empty()) {
        ScoreCalculator::score(plan);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: each has its own copy, calculator and
    // config, so the nearby distance reads the plan its start solves.
    const auto solveOne = [](const Config& config, BedPlan& candidate, int) {
        solveSingle(config, candidate);
        ScoreCalculator::score(candidate);
    };
    optimaru::solve_parallel_starts(config_, plan, solveOne);
}

void Solver::solve(BedPlan& plan, optimaru::DecomposedObjective<BedPlan>& calculator) {
    ScoreCalculator::prepare(plan);  // intern equipment ids / priorities
    optimaru::check_config(config_);
    if (!plan.stays.empty()) solveSingle(config_, plan, calculator);

    // Leaves the calculator on the final solution, so constraint_totals() explains plan.score.
    calculator.rebuild(plan);
    plan.score = ScoreCalculator::levelsOf(calculator);
}

}  // namespace ba
