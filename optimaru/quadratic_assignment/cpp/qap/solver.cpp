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
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const QuadraticAssignmentProblem& problem, bool seeded) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);

    optimaru::set_late_acceptance(
            engineConfig.acceptance, config.history_length,
            std::clamp<std::size_t>(8 * problem.facilities.size(), 400, 3200));
    // A stalled search starts over with twice the history (AcceptanceSettings::history_growth), but
    // not from a given solution: that would take the place of a kick.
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
        throw std::invalid_argument("run.parallel_solver_count must be positive");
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

// One start, on the default assembly or the caller's. Returns the engine's best score.
Score runEngine(const Solver::Config& config, QuadraticAssignmentProblem& problem,
                optimaru::Objective<QuadraticAssignmentProblem>& calculator, bool seeded) {
    optimaru::Solver<QuadraticAssignmentProblem> engine(buildEngineConfig(config, problem, seeded));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config, MoveContext{config, problem});
    return engine.solve(problem, calculator);
}

}  // namespace

void Solver::solve(QuadraticAssignmentProblem& problem) {
    requireConfig(config_);
    const bool seeded = problem.warmStart;
    if (start(problem)) {
        // Start i searches its own copy with seed + i on its own default assembly.
        optimaru::solve_parallel_starts(
                config_, problem,
                [seeded](const Config& config, QuadraticAssignmentProblem& candidate, int) {
                    DecomposedCalculator calculator;
                    addDefaultConstraints(calculator);
                    candidate.score = runEngine(config, candidate, calculator, seeded);
                });
    }
    requireBijection(problem);
    ScoreCalculator::score(problem);
}

void Solver::solve(QuadraticAssignmentProblem& problem,
                   optimaru::DecomposedObjective<QuadraticAssignmentProblem>& calculator) {
    requireConfig(config_);
    const bool seeded = problem.warmStart;
    if (start(problem)) runEngine(config_, problem, calculator, seeded);
    requireBijection(problem);
    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace qap
