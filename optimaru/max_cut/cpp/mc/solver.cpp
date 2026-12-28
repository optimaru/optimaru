#include "mc/solver.hpp"

#include <algorithm>

#include "mc/constraints.hpp"
#include "mc/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("mc/ext/moves.hpp")
#include "mc/ext/moves.hpp"
#endif

namespace mc {

namespace {

// The engine settings of both solve() overloads. The start partition has already placed every
// vertex.
optimaru::Settings engineConfigOf(const Solver::Config& config, const MaxCutProblem& problem,
                                  bool seeded) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.vertexIds.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth). Not
    // for a solve that starts from a given solution: a stage would take the place of the kicks.
    if (!seeded) engineConfig.acceptance.history_growth = 2.0;
    // Built by construct(), so the construction portfolio (construct/construction_extension.hpp)
    // may replace it.
    engineConfig.construction.prebuilt = !seeded;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;

    if (problem.exactSize()) {
        // Swaps only: every other move could change a side size.
        engineConfig.moves.change_weight = 0.0;
        engineConfig.moves.swap_weight = 1.0;
        engineConfig.strategies.descent_weight = 0.0;
        engineConfig.perturbation.enabled = false;
        engineConfig.strategies.ruin_recreate_weight = 0.0;
    }
    return engineConfig;
}

// Checks the problem and builds the start partition. Returns whether it was a warm start.
bool construct(MaxCutProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts and the partition
    const bool seeded = problem.warmStart;
    if (!problem.warmStart) std::fill(problem.side.begin(), problem.side.end(), kUnassigned);
    for (int v = 0; v < problem.vertexCount(); ++v) {
        if (problem.side[v] == kUnassigned)
            problem.side[v] = problem.is_pinned(v) ? problem.fixedSide[v] : v % kSideCount;
    }
    problem.warmStart = false;  // a seed is used once
    return seeded;
}

// False when there is nothing to search: an empty graph, or an exact size with fewer than two free
// vertices. The engine would fall back to a change there, which breaks the size.
bool searchable(const MaxCutProblem& problem) {
    if (problem.vertexCount() == 0) return false;
    return !problem.exactSize() || problem.movableCount() >= 2;
}

// One start on the default assembly. Leaves the engine's best score in problem.score, by which the
// starts are compared.
void searchOneStart(const Solver::Config& config, MaxCutProblem& problem, bool seeded) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    optimaru::Solver<MaxCutProblem> engine(engineConfigOf(config, problem, seeded));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    problem.score = engine.solve(problem, calculator);
}

}  // namespace

void Solver::solve(MaxCutProblem& problem) {
    optimaru::check_config(config_);
    const bool seeded = construct(problem);
    if (searchable(problem)) {
        // Start i searches its own copy with seed + i; the best score wins, the lowest start on a
        // tie. A start that throws stops the others and is rethrown here.
        optimaru::solve_parallel_starts(
                config_, problem, [seeded](const Config& config, MaxCutProblem& candidate, int) {
                    searchOneStart(config, candidate, seeded);
                });
    }
    // The final score: a full recompute on the best solution.
    ScoreCalculator::score(problem);
}

void Solver::solve(MaxCutProblem& problem,
                   optimaru::DecomposedObjective<MaxCutProblem>& calculator) {
    optimaru::check_config(config_);
    const bool seeded = construct(problem);
    if (searchable(problem)) {
        optimaru::Solver<MaxCutProblem> engine(engineConfigOf(config_, problem, seeded));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        engine.solve(problem, calculator);
    }
    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
    problem.scored = true;
}

}  // namespace mc
