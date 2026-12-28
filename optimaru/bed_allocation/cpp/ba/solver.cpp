#include "ba/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <utility>

#include "ba/constraints.hpp"
#include "ba/move/custom/kempe_chain.hpp"
#include "ba/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ba/ext/moves.hpp")
#include "ba/ext/moves.hpp"
#endif

namespace ba {

namespace {

// The small moves have weight 1 together, so this is about a tenth of the steps the strategies
// leave.
constexpr double kKempeChainWeight = 0.1;

// The engine's Settings for a Config. The nearby distance reads `plan`, so the caller keeps it
// alive for the whole solve.
optimaru::Settings configureEngine(const Solver::Config& config, const BedPlan& plan) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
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
                    : std::clamp<std::size_t>(8 * plan.stays.size(), 8000, 12000);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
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

// The three levels as the calculator keeps them. Decoding the folded engine score would put a soft
// total of 10^9 or more, or the fraction of a medium total, on the wrong level.
Score levelScoreOf(const optimaru::DecomposedObjective<BedPlan>& calculator) {
    const auto levels = calculator.level_scores();
    return Score{static_cast<std::int64_t>(levels.hard),
                 optimaru::round_score_level(levels.medium, "medium"),
                 optimaru::round_score_level(levels.soft, "soft")};
}

// One single-threaded solve on the caller's calculator. The engine announces a new best right after
// the working solution became it, so on_new_best can read the levels from the calculator.
void solveSingle(const Solver::Config& config, BedPlan& plan,
                 optimaru::DecomposedObjective<BedPlan>& calculator) {
    optimaru::Settings engineConfig = configureEngine(config, plan);
    if (config.on_new_best) {
        auto on_new_best = config.on_new_best;
        engineConfig.run.on_new_best = [on_new_best, &calculator](std::int64_t step,
                                                                  const optimaru::Score&) {
            on_new_best(step, levelScoreOf(calculator));
        };
    }

    optimaru::Solver<BedPlan> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    if (config.kempe_chain_moves) {
        engine.add_move_operator(std::make_unique<KempeChainMove>(SharedNight(calculator)),
                                 kKempeChainWeight);
    }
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
        // The final score: a full recompute on the best solution.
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
    plan.score = levelScoreOf(calculator);
}

}  // namespace ba
