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

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("ks/ext/moves.hpp")
#include "ks/ext/moves.hpp"
#endif

namespace ks {

namespace {

// The engine configuration shared by both solve() overloads and every parallel
// start: late-acceptance local search over the built-in assignment moves, plus
// the ALNS kicks. The engine's construction heuristic finds nothing left to
// place: the domain construction decided every item.
optimaru::Settings engineConfigOf(const Solver::Config& config, const KnapsackProblem& problem,
                                  bool seeded) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.items.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // Restart late acceptance with a doubled history when the search stalls
    // (see AcceptanceSettings::history_growth): measured on every instance of
    // benchmarks/knapsack at 30 s on three seeds, before CoreRepackMove: one run of 21
    // worse (by 1 in 17,470). A solve that starts from a selection the caller
    // gave has no stages: the start's score is then no lower than where the
    // search stands, and a stage would take the place of the kicks.
    if (!seeded) engineConfig.acceptance.history_growth = 2.0;
    // The start is the domain construction's, not a caller's seed: the
    // construction portfolio (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = !seeded;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    // CoreRepackMove costs a pass over the items and a table per draw, so a
    // step may draw it only this often: it and the small moves divide this
    // share in equal parts. (With the move off no operator is
    // registered and the share has nothing to go to.)
    engineConfig.custom_moves.share = 0.001;

    // Nearby swap partners: items of similar weight. The meter owns a copy of
    // the weights.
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

// Validates, constructs and consumes the seed. Returns whether there was one.
bool construct(KnapsackProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts and the selection
    const bool seeded = problem.warmStart;
    constructSelection(problem);
    problem.warmStart = false;  // a seed is used once
    return seeded;
}

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<KnapsackProblem>& engine, const Solver::Config& config,
                   const KnapsackProblem& problem) {
    if (config.core_repack_moves && problem.itemCount() >= 2) {
        engine.add_move_operator(std::make_unique<CoreRepackMove>(problem));
    }
}

// One single-start search of a constructed problem, with the domain's macro
// move (ks/move/custom/moves.hpp) registered, driven by whichever calculator the caller
// brought. Returns the engine's best score.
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
        // Independent parallel starts of this solver's own search: start i
        // searches its own copy of the constructed selection with seed + i.
        // The engine's multi-start cannot be used, because a registered
        // operator like CoreRepackMove is per-Solver and would be missing in
        // its worker threads. Each start leaves the engine's best score in
        // its copy, which is what the starts are compared by.
        optimaru::solve_parallel_starts(
                config_, problem, [seeded](const Config& config, KnapsackProblem& candidate, int) {
                    DecomposedCalculator calculator;
                    addDefaultConstraints(calculator);
                    candidate.score = runEngine(config, candidate, calculator, seeded);
                });
    }
    // The final score: the full recompute, which scores the default
    // constraints exactly as the default assembly does.
    ScoreCalculator::score(problem);
}

void Solver::solve(KnapsackProblem& problem,
                   optimaru::DecomposedObjective<KnapsackProblem>& calculator) {
    optimaru::check_config(config_);
    const bool seeded = construct(problem);
    if (!problem.items.empty()) {
        // Single-start: the caller-owned calculator cannot be cloned.
        runEngine(config_, problem, calculator, seeded);
    }
    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace ks
