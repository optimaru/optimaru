#include "fcs/solver.hpp"

#include <algorithm>

#include "fcs/constraints.hpp"
#include "fcs/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("fcs/ext/moves.hpp")
#include "fcs/ext/moves.hpp"
#endif

namespace fcs {

namespace {

// The engine's settings for a solve, for both solve() overloads.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const FlightCrewSchedule& schedule) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // 4 per seat, tuned on the benchmark at 10 s: with a longer history the search accepts soft
    // losses it cannot win back.
    optimaru::set_late_acceptance(
            engineConfig.acceptance, config.history_length,
            std::clamp<std::size_t>(4 * schedule.flightAssignments.size(), 400, 3200));
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    return engineConfig;
}

// One start on a prepared schedule.
void runEngine(const Solver::Config& config, FlightCrewSchedule& schedule,
               optimaru::Objective<FlightCrewSchedule>& calculator) {
    optimaru::Solver<FlightCrewSchedule> engine(buildEngineConfig(config, schedule));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config);
    schedule.score = engine.solve(schedule, calculator);
}

}  // namespace

void Solver::solve(FlightCrewSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    if (schedule.flightAssignments.empty() || schedule.employees.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    optimaru::solve_parallel_starts(
            config_, schedule,
            [](const Solver::Config& config, FlightCrewSchedule& candidate, int /*start*/) {
                DecomposedCalculator calculator;
                addDefaultConstraints(calculator);
                runEngine(config, candidate, calculator);
            });
    ScoreCalculator::score(schedule);
}

void Solver::solve(FlightCrewSchedule& schedule,
                   optimaru::DecomposedObjective<FlightCrewSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    optimaru::check_config(config_);
    if (!schedule.flightAssignments.empty() && !schedule.employees.empty()) {
        // One start: the caller's calculator cannot be cloned for more workers.
        runEngine(config_, schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace fcs
