#include "pjs/solver.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>

#include "pjs/constraints.hpp"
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

// The search of both solve() overloads, on the calculator of the caller.
void runEngine(const Solver::Config& config, ProjectJobSchedule& schedule,
               optimaru::DecomposedObjective<ProjectJobSchedule>& calculator) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    if (config.on_new_best) {
        // The engine calls this right after the working solution became the new best, so the
        // calculator holds that solution: read its levels, not the folded score.
        auto on_new_best = config.on_new_best;
        engineConfig.run.on_new_best = [on_new_best, &calculator](std::int64_t step,
                                                                  const optimaru::Score&) {
            on_new_best(step, ScoreCalculator::levelsOf(calculator));
        };
    }
    engineConfig.stop.target_score = toEngineScoreLimit(config.target_score);
    // Tuned on the benchmark.
    optimaru::set_late_acceptance(
            engineConfig.acceptance, config.history_length,
            std::clamp<std::size_t>(16 * schedule.allocations.size(), 400, 3200));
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
    optimaru::add_own_moves(engine, config, config);
    engine.solve(schedule, calculator);
}

// SOURCE and SINK are always pinned and may come without a value: (first mode, delay 0). The engine
// refuses any other pinned allocation without one.
void assignSourcesAndSinks(ProjectJobSchedule& schedule) {
    for (Allocation& allocation : schedule.allocations) {
        if (allocation.modeDelay < 0 &&
            schedule.jobs[allocation.job].jobType != JobType::STANDARD) {
            allocation.modeDelay = schedule.valueOf(0, 0);
        }
    }
}

}  // namespace

void Solver::solve(ProjectJobSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // validate + topological order
    assignSourcesAndSinks(schedule);
    if (schedule.allocations.empty()) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Parallel starts of this solver, not the engine's: the guided moves read the working solution,
    // so every start needs its own copy of the schedule and its own hint.
    optimaru::solve_parallel_starts(config_, schedule,
                                    [](const Config& config, ProjectJobSchedule& candidate, int) {
                                        DecomposedCalculator calculator;
                                        addDefaultConstraints(calculator);
                                        runEngine(config, candidate, calculator);
                                        ScoreCalculator::score(candidate);  // and the dates
                                    });
}

void Solver::solve(ProjectJobSchedule& schedule,
                   optimaru::DecomposedObjective<ProjectJobSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);  // validate + topological order
    assignSourcesAndSinks(schedule);
    optimaru::check_config(config_);
    if (!schedule.allocations.empty()) runEngine(config_, schedule, calculator);

    // The components never write the derived dates. The score comes from the caller's assembly, and
    // the calculator stays on the result, so constraint_totals() explains it.
    ScoreCalculator::updateDates(schedule);
    calculator.rebuild(schedule);
    schedule.score = ScoreCalculator::levelsOf(calculator);
}

}  // namespace pjs
