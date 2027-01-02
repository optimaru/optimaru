#include "alb/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <random>
#include <stdexcept>
#include <utility>
#include <vector>

#include "alb/constraints.hpp"
#include "alb/construct/construction.hpp"
#include "alb/move/custom/station_window.hpp"
#include "alb/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("alb/ext/moves.hpp")
#include "alb/ext/moves.hpp"
#endif

namespace alb {

namespace {

// Prepares the problem, runs the construction and fixes the number of stations. Returns every
// task's rank in topological order.
std::shared_ptr<const std::vector<int>> construct(AssemblyLineBalancingProblem& problem) {
    ScoreCalculator::prepare(problem);  // validates the facts and the stations
    // Always computed, so that a cycle is refused even for a complete start.
    const std::vector<int> order = topologicalOrder(problem);
    if (!problem.warmStart) {
        for (Task& task : problem.tasks) task.station = -1;
    }
    constructStations(problem, order);
    ScoreCalculator::prepare(problem);  // V = max(n, 1 + max station), frozen
    auto rank = std::make_shared<std::vector<int>>(problem.tasks.size(), 0);
    for (std::size_t position = 0; position < order.size(); ++position)
        (*rank)[order[position]] = static_cast<int>(position);
    return rank;
}

// The search of both solve() overloads, on the default assembly or the caller's. The construction
// has already placed every task.
void runEngine(const Solver::Config& config, AssemblyLineBalancingProblem& problem,
               const std::shared_ptr<const std::vector<int>>& rank,
               optimaru::Objective<AssemblyLineBalancingProblem>& calculator, bool built) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // Built by the domain construction, not given by the caller, so the construction portfolio
    // (construct/construction_extension.hpp) may replace it.
    engineConfig.construction.prebuilt = built;
    optimaru::set_late_acceptance(engineConfig.acceptance, config.history_length,
                                  std::clamp<std::size_t>(8 * problem.tasks.size(), 400, 3200));
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    engineConfig.strategies.descent_weight = config.descent_weight;

    // A change move draws the task's new station from its window (-1 = the engine's uniform draw).
    // The engine solves in place, so `problem` is the working solution here.
    if (config.value_recommender_probability > 0.0) {
        const AssemblyLineBalancingProblem& live = problem;
        const double p = config.value_recommender_probability;
        engineConfig.selection.value_hint = [&live, p](std::mt19937_64& rng, int task) -> int {
            if (optimaru::random_unit(rng) >= p) return -1;
            const Task& t = live.tasks[task];
            if (t.fixedStation && *t.fixedStation >= 0 && *t.fixedStation < live.stationCount)
                return *t.fixedStation;
            const StationWindow window = windowOf(live, task);
            if (window.lo > window.hi) return -1;
            return window.lo +
                   static_cast<int>(rng() % static_cast<std::uint64_t>(window.hi - window.lo + 1));
        };
    }

    optimaru::Solver<AssemblyLineBalancingProblem> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config, MoveContext{config, problem, rank});
    engine.solve(problem, calculator);
}

// One start on a constructed problem, on the default assembly.
void searchConstructed(const Solver::Config& config, AssemblyLineBalancingProblem& problem,
                       const std::shared_ptr<const std::vector<int>>& rank, bool built) {
    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    runEngine(config, problem, rank, calculator, built);
    // The final score, from nothing.
    problem.score = ScoreCalculator::score(problem);
}

}  // namespace

void Solver::solve(AssemblyLineBalancingProblem& problem) {
    optimaru::check_config(config_);
    const bool built = !problem.warmStart;
    const std::shared_ptr<const std::vector<int>> rank = construct(problem);
    problem.warmStart = false;  // a seed is used once
    if (problem.tasks.empty()) {
        ScoreCalculator::score(problem);
        return;
    }

    // Parallel starts of this solver, not the engine's: a move has state and is registered
    // per engine, so the engine's worker threads would not have it.
    optimaru::solve_parallel_starts(
            config_, problem,
            [&rank, built](const Config& config, AssemblyLineBalancingProblem& candidate, int) {
                searchConstructed(config, candidate, rank, built);
            });
}

void Solver::solve(AssemblyLineBalancingProblem& problem,
                   optimaru::DecomposedObjective<AssemblyLineBalancingProblem>& calculator) {
    optimaru::check_config(config_);
    const bool built = !problem.warmStart;
    const std::shared_ptr<const std::vector<int>> rank = construct(problem);
    problem.warmStart = false;  // a seed is used once
    if (!problem.tasks.empty()) runEngine(config_, problem, rank, calculator, built);

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace alb
