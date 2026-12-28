#include "ks/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "ks/construct/construction.hpp"
#include "ks/constraints.hpp"
#include "ks/move/custom/moves.hpp"
#include "ks/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/solver_config.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ks/ext/moves.hpp")
#include "ks/ext/moves.hpp"
#endif

namespace ks {

namespace {

// The engine settings of both solve() overloads. The construction has already decided every item.
optimaru::Settings engineConfigOf(const Solver::Config& config, const KnapsackProblem& problem,
                                  bool seeded) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.items.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth). Not
    // for a solve that starts from a given solution: a stage would take the place of the kicks.
    if (!seeded) engineConfig.acceptance.history_growth = 2.0;
    // Built by constructSelection, so the construction portfolio
    // (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = !seeded;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    // CoreRepackMove costs a pass over the items and a table, so it and the small moves divide only
    // this share of the steps.
    engineConfig.custom_moves.share = 0.001;

    // Swap partners of similar weight. The meter has its own copy of the weights.
    if (config.nearby_probability > 0.0 && config.nearby_size > 0) {
        auto weights = std::make_shared<std::vector<std::int64_t>>();
        for (const Item& item : problem.items) weights->push_back(item.weight);
        engineConfig.selection.nearby.probability = config.nearby_probability;
        engineConfig.selection.nearby.size = config.nearby_size;
        engineConfig.selection.nearby.distance = [weights](int a, int b) {
            return static_cast<double>(std::llabs((*weights)[a] - (*weights)[b]));
        };
    }

    return engineConfig;
}

// Checks the problem and runs the construction. Returns whether it was a warm start.
bool construct(KnapsackProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts and the selection
    const bool seeded = problem.warmStart;
    constructSelection(problem);
    problem.warmStart = false;  // a seed is used once
    return seeded;
}

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<KnapsackProblem>& engine, const Solver::Config& config,
                   const KnapsackProblem& problem) {
    if (config.core_repack_moves && problem.itemCount() >= 2) {
        engine.add_move_operator(std::make_unique<CoreRepackMove>(problem));
    }
}

// One start on a constructed problem, on the default assembly or the caller's. Returns the engine's
// best score.
Score runEngine(const Solver::Config& config, KnapsackProblem& problem,
                optimaru::Objective<KnapsackProblem>& calculator, bool seeded) {
    optimaru::Solver<KnapsackProblem> engine(engineConfigOf(config, problem, seeded));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config, problem);
    return engine.solve(problem, calculator);
}

}  // namespace

void Solver::solve(KnapsackProblem& problem) {
    optimaru::check_config(config_);
    const bool seeded = construct(problem);
    if (!problem.items.empty()) {
        // Parallel starts of this solver, not the engine's: CoreRepackMove has state and is
        // registered per engine, so the engine's worker threads would not have it. The starts are
        // compared by the score each leaves in its copy.
        optimaru::solve_parallel_starts(
                config_, problem, [seeded](const Config& config, KnapsackProblem& candidate, int) {
                    DecomposedCalculator calculator;
                    addDefaultConstraints(calculator);
                    candidate.score = runEngine(config, candidate, calculator, seeded);
                });
    }
    // The final score: a full recompute, equal to the default assembly's.
    ScoreCalculator::score(problem);
}

void Solver::solve(KnapsackProblem& problem,
                   optimaru::DecomposedObjective<KnapsackProblem>& calculator) {
    optimaru::check_config(config_);
    const bool seeded = construct(problem);
    if (!problem.items.empty()) {
        runEngine(config_, problem, calculator, seeded);
    }
    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace ks
