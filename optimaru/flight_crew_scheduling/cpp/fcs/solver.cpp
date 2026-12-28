#include "fcs/solver.hpp"

#include <algorithm>
#include <memory>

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
                                     const FlightCrewSchedule& schedule, int parallel_starts) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.run.parallel_starts = parallel_starts;
    // 4 per seat, tuned on the benchmark at 10 s: with a longer history the search accepts soft
    // losses it cannot win back.
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(4 * schedule.flightAssignments.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    return engineConfig;
}

}  // namespace

void Solver::solve(FlightCrewSchedule& schedule) {
    ScoreCalculator::prepare(schedule);
    if (schedule.flightAssignments.empty() || schedule.employees.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    optimaru::Solver<FlightCrewSchedule> engine(
            buildEngineConfig(config_, schedule, std::max(1, config_.parallel_solver_count)));
    // One default assembly per start: the engine owns them.
    engine.solve_multistart(schedule, [] {
        auto calculator = std::make_unique<DecomposedCalculator>();
        addDefaultConstraints(*calculator);
        return calculator;
    });

    // The final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(FlightCrewSchedule& schedule,
                   optimaru::DecomposedObjective<FlightCrewSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    optimaru::check_config(config_);
    if (!schedule.flightAssignments.empty() && !schedule.employees.empty()) {
        // One start: the caller's calculator cannot be cloned for more workers.
        auto engine = optimaru::Solver<FlightCrewSchedule>(buildEngineConfig(config_, schedule, 1));
        if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
        engine.solve(schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace fcs
