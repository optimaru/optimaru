#include "qap/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>

#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/accept/acceptors.hpp"
#include "qap/constraints.hpp"
#include "qap/score/calculation/score_calculator.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("qap/ext/moves.hpp")
#include "qap/ext/moves.hpp"
#endif

namespace qap {

namespace {

// The engine settings of both solve() overloads: swaps only. The swap weight must stay positive,
// because the engine falls back to a change when both weights are 0. Every strategy that assigns
// values one by one is switched off here, whatever the engine's defaults are.
optimaru::Settings engineConfigOf(const Solver::Config& config,
                                  const QuadraticAssignmentProblem& problem, int starts,
                                  bool seeded) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = starts;

    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.facilities.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth). Not
    // for a solve that starts from a given solution.
    if (!seeded) engineConfig.acceptance.history_growth = 2.0;
    // The identity is no caller's seed, so the construction portfolio
    // (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = !seeded;

    engineConfig.moves.change_weight = 0.0;
    engineConfig.moves.swap_weight = 1.0;
    engineConfig.perturbation.enabled = false;
    engineConfig.strategies.ruin_recreate_weight = 0.0;
    engineConfig.strategies.descent_weight = 0.0;
    engineConfig.strategies.route_elimination_weight = 0.0;
    engineConfig.strategies.ejection_chain_weight = 0.0;
    engineConfig.strategies.iterated_local_search_weight = 0.0;
    engineConfig.selection.value_hint = nullptr;
    engineConfig.selection.entity_hint = nullptr;
    return engineConfig;
}

void requireConfig(const Solver::Config& config) {
    optimaru::check_config(config);
    if (config.parallel_solver_count <= 0)
        throw std::invalid_argument("parallel_solver_count must be positive");
}

// Checks the problem and builds the start. Returns false when there is nothing to search (n <= 1).
bool start(QuadraticAssignmentProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts
    if (problem.warmStart) {
        if (!problem.isBijection()) {
            throw std::invalid_argument(
                    "warm start needs a full bijection: every facility at its own location");
        }
    } else {
        for (int f = 0; f < problem.facilityCount(); ++f) problem.facilities[f].location = f;
    }
    problem.warmStart = false;  // a seed is used once
    return problem.facilityCount() > 1;
}

void requireBijection(const QuadraticAssignmentProblem& problem) {
    if (!problem.isBijection())
        throw std::logic_error("quadratic-assignment solve left a non-bijective assignment");
}

}  // namespace

void Solver::solve(QuadraticAssignmentProblem& problem) {
    requireConfig(config_);
    const bool seeded = problem.warmStart;
    if (start(problem)) {
        // Start i searches with seed + i on its own default assembly.
        const int starts = std::max(1, config_.parallel_solver_count);
        optimaru::Solver<QuadraticAssignmentProblem> engine(
                engineConfigOf(config_, problem, starts, seeded));
        engine.solve_multistart(problem, [] {
            auto calculator = std::make_unique<DecomposedCalculator>();
            addDefaultConstraints(*calculator);
            return calculator;
        });
    }
    requireBijection(problem);
    // The final score: a full recompute on the best solution.
    ScoreCalculator::score(problem);
}

void Solver::solve(QuadraticAssignmentProblem& problem,
                   optimaru::DecomposedObjective<QuadraticAssignmentProblem>& calculator) {
    requireConfig(config_);
    const bool seeded = problem.warmStart;
    if (start(problem)) {
        optimaru::Solver<QuadraticAssignmentProblem> engine(
                engineConfigOf(config_, problem, 1, seeded));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        engine.solve(problem, calculator);
    }
    requireBijection(problem);
    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace qap
