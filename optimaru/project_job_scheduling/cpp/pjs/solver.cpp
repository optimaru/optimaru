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

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("pjs/ext/moves.hpp")
#include "pjs/ext/moves.hpp"
#endif

namespace pjs {

namespace {

// The domain Score of a plugin calculator, read from its three accumulators
// (level_scores(), before the medium fold) rather than decoded from the folded
// engine soft, which would file a soft total of 10^9 or more (a demoted or
// heavily re-weighted term) under medium.
Score levelScoreOf(const optimaru::DecomposedObjective<ProjectJobSchedule>& calculator) {
    const auto levels = calculator.level_scores();
    return {static_cast<std::int64_t>(levels.hard),
            optimaru::round_score_level(levels.medium, "medium"),
            optimaru::round_score_level(levels.soft, "soft")};
}

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<ProjectJobSchedule>& engine, const Solver::Config& config) {
    if (config.serial_schedule_moves) {
        engine.add_move_operator(std::make_unique<SerialScheduleMove>());
    }
}

// Shared engine wiring for both solve() overloads: termination, late
// acceptance, the move mix, the ALNS knobs and the delay-guided value
// recommender (which reads only the working solution, so it applies to the
// plugin path too), driven by whichever calculator the caller brought.
// `reportedScore` turns the engine's new-best score into the domain Score
// handed to config.on_new_best, in the same levels as the final
// schedule.score of the calling overload.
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
    // history_length 0 = auto-scale with the instance (see Config).
    // 16x (up from the initial 8x) measured best once the allocation-free
    // calculator doubled moves/s: the longer horizon converts the extra
    // steps into deeper medium/soft improvements (x4 bench +31% at 16n vs
    // 8n; the clamp keeps demo-sized instances at the 400 floor).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(16 * schedule.allocations.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;

    // Guided value selection (see Config::near_current_delay_probability): a
    // recommended change-move value keeps the delay within a small geometric
    // delta of the entity's current delay — the delay-major composite
    // encoding makes uniform draws jump delays wildly, and almost all of
    // those jumps are wasted evaluations. A quarter of the guided draws keep
    // the delay unchanged so pure execution-mode switches stay frequent (at
    // a clamped delay 0 the +-delta draws degenerate to mode switches too,
    // which is where good schedules live). Returning -1 falls back to the
    // engine's uniform draw.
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
                // Geometric magnitude 1..8 (P(k) ~ 2^-k), random sign.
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

    // Construction heuristic + late-acceptance local search (+ ALNS kicks).
    auto engine = optimaru::Solver<ProjectJobSchedule>(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config);
    engine.solve(schedule, calculator);
}

}  // namespace

void Solver::solve(ProjectJobSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // validate + topological order
    // Pinned allocations must be initialized before solving (the engine
    // refuses an unassigned pinned entity): fix stragglers at
    // (first mode, delay 0).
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

    // Parallel starts at the domain level instead of the engine's
    // solve_multistart: the guided value selection below captures the working
    // solution, so every start needs its own schedule copy AND its own
    // recommender wiring. Each start is this whole solve again, on its copy,
    // with one start (so it takes the single-start path below).
    if (config_.parallel_solver_count > 1) {
        const auto solveOne = [](const Config& config, ProjectJobSchedule& candidate, int) {
            Solver(config).solve(candidate);
        };
        optimaru::solve_parallel_starts(config_, schedule, solveOne);
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    // The default weights are whole numbers, so the fold decodes exactly (see
    // domain.hpp) and each new best is reported from the engine score.
    runEngine(config_, schedule, calculator, fromEngineScore);

    // The authoritative final score (and derived dates): a full recompute on
    // the best solution.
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
        // The engine reports a new best right after the working solution
        // became it, so the calculator's accumulators hold exactly that
        // solution: report its levels the same way as the final
        // schedule.score below, not the decoded engine fold.
        runEngine(config_, schedule, calculator,
                  [&calculator](const optimaru::Score&) { return levelScoreOf(calculator); });
    }

    // Refresh the derived dates on the best solution (the plugin components
    // derive their own chain and never write these), then score it with the
    // caller's constraint assembly (custom weights and levels included),
    // leaving the calculator primed on it so constraint_totals() explains
    // exactly this score. The three levels come straight from the
    // calculator's accumulators (level_scores(), before the medium fold)
    // rather than from decoding the folded engine score, so a demoted or
    // re-weighted term lands on the level the assembly gave it.
    ScoreCalculator::updateDates(schedule);
    calculator.rebuild(schedule);
    schedule.score = levelScoreOf(calculator);
}

}  // namespace pjs
