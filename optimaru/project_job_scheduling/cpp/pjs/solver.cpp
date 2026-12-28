#include "pjs/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <utility>

#include "pjs/constraints.hpp"
#include "pjs/move/custom/moves.hpp"
#include "pjs/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("pjs/ext/moves.hpp")
#include "pjs/ext/moves.hpp"
#endif

namespace pjs {

namespace {

// The calculator's three levels before the medium fold. Decoding the folded soft level would put a
// soft total of 10^9 or more under medium.
Score levelScoreOf(const optimaru::DecomposedObjective<ProjectJobSchedule>& calculator) {
    const auto levels = calculator.level_scores();
    return {static_cast<std::int64_t>(levels.hard),
            optimaru::round_score_level(levels.medium, "medium"),
            optimaru::round_score_level(levels.soft, "soft")};
}

// The use case's own moves (in Python: config.custom_moves), entries of the step's move table
// (core/optimaru/move/move_table.hpp). To add one: write it in move/custom/ and register it here,
// behind a switch of the Config.
void registerMoves(optimaru::Solver<ProjectJobSchedule>& engine, const Solver::Config& config) {
    if (config.serial_schedule_moves) {
        engine.add_move_operator(std::make_unique<SerialScheduleMove>());
    }
}

// The search of both solve() overloads, on the calculator of the caller. `reportedScore` turns the
// engine's new best score into the one for config.on_new_best.
void runEngine(const Solver::Config& config, ProjectJobSchedule& schedule,
               optimaru::Objective<ProjectJobSchedule>& calculator,
               std::function<Score(const optimaru::Score&)> reportedScore) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    if (config.on_new_best) {
        auto on_new_best = config.on_new_best;
        engineConfig.run.on_new_best = [on_new_best, reportedScore = std::move(reportedScore)](
                                               std::int64_t step, const optimaru::Score& score) {
            on_new_best(step, reportedScore(score));
        };
    }
    engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);
    // 0 = automatic. Tuned on the benchmark.
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(16 * schedule.allocations.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;

    // Guided change moves (Config::near_current_delay_probability): the new value keeps the delay
    // close to the current one, because most delays of a good schedule are small and a uniform draw
    // jumps anywhere in the range. A quarter of the guided draws keep the delay and change only the
    // mode. -1 = the engine's uniform draw.
    if (config.near_current_delay_probability > 0.0) {
        const double guidedProbability = config.near_current_delay_probability;
        const ProjectJobSchedule* working = &schedule;
        engineConfig.selection.value_hint =
                [working, guidedProbability](std::mt19937_64& rng, int allocationIndex) -> int {
            const int current = working->allocations[allocationIndex].modeDelay;
            if (current < 0) return -1;
            if (optimaru::random_unit(rng) >= guidedProbability) return -1;
            int delay = working->delayOfValue(current);
            if (optimaru::random_unit(rng) >= 0.25) {
                // 1..8, P(k) ~ 2^-k.
                int magnitude = 1;
                while ((rng() & 1u) != 0 && magnitude < 8) ++magnitude;
                delay += ((rng() & 1u) != 0 ? 1 : -1) * magnitude;
                delay = std::clamp(delay, 0, working->delayRangeSize - 1);
            }
            const int slot =
                    static_cast<int>(rng() % static_cast<std::uint64_t>(working->maxModeCount));
            return working->valueOf(delay, slot);
        };
    }

    auto engine = optimaru::Solver<ProjectJobSchedule>(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config);
    engine.solve(schedule, calculator);
}

}  // namespace

void Solver::solve(ProjectJobSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // validate + topological order
    // The engine refuses an unassigned pinned entity: set it to (first mode, delay 0).
    using Descriptor = optimaru::SolutionTraits<ProjectJobSchedule>;
    for (int a = 0; a < schedule.allocationCount(); ++a) {
        if (schedule.allocations[a].modeDelay < 0 && Descriptor::is_pinned(schedule, a)) {
            schedule.allocations[a].modeDelay = schedule.valueOf(0, 0);
        }
    }
    if (schedule.allocations.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: the guided moves read the working solution,
    // so every start needs its own copy of the schedule and its own hint.
    if (config_.parallel_solver_count > 1) {
        const auto solveOne = [](const Config& config, ProjectJobSchedule& candidate, int) {
            Solver(config).solve(candidate);
        };
        optimaru::solve_parallel_starts(config_, schedule, solveOne);
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    // The default weights are whole numbers, so the fold decodes exactly.
    runEngine(config_, schedule, calculator, fromEngineScore);

    // A full recompute of the best solution, with the derived dates.
    ScoreCalculator::score(schedule);
}

void Solver::solve(ProjectJobSchedule& schedule,
                   optimaru::DecomposedObjective<ProjectJobSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);  // validate + topological order
    using Descriptor = optimaru::SolutionTraits<ProjectJobSchedule>;
    for (int a = 0; a < schedule.allocationCount(); ++a) {
        if (schedule.allocations[a].modeDelay < 0 && Descriptor::is_pinned(schedule, a)) {
            schedule.allocations[a].modeDelay = schedule.valueOf(0, 0);
        }
    }
    optimaru::check_config(config_);
    if (!schedule.allocations.empty()) {
        // The engine calls this right after the working solution became the new best, so the
        // calculator holds that solution: read its levels, not the folded score.
        runEngine(config_, schedule, calculator,
                  [&calculator](const optimaru::Score&) { return levelScoreOf(calculator); });
    }

    // The components never write the derived dates. The score comes from the caller's assembly, and
    // the calculator stays on the result, so constraint_totals() explains it.
    ScoreCalculator::updateDates(schedule);
    calculator.rebuild(schedule);
    schedule.score = levelScoreOf(calculator);
}

}  // namespace pjs
