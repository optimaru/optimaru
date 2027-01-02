#include "ms/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <random>
#include <utility>
#include <vector>

#include "ms/constraints.hpp"
#include "ms/score/calculation/score_calculator.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ms/ext/moves.hpp")
#include "ms/ext/moves.hpp"
#endif

namespace ms {

namespace {

// Per assignment: the start grains with which the whole meeting fits in one existing day, so that
// overtimeCost and dayCrossingCost are 0.
std::vector<std::vector<int>> buildDayFitStarts(const MeetingSchedule& schedule) {
    const int grainCount = schedule.timeGrainCount();
    std::vector<std::vector<int>> starts(schedule.meetingAssignments.size());
    for (std::size_t a = 0; a < schedule.meetingAssignments.size(); ++a) {
        const Meeting& meeting = schedule.meetings[schedule.meetingAssignments[a].meeting];
        const int duration = meeting.durationInGrains;
        for (int pos = 0; pos < grainCount; ++pos) {
            const TimeGrain& grain = schedule.timeGrains[pos];
            const int lastOffset = grain.grainIndex - schedule.grainIndexBase + duration - 1;
            if (lastOffset >= schedule.occupancySpan) continue;
            const int total = schedule.grainCountAtOffset(lastOffset);
            if (total == 0)  // overtimeCost
                continue;
            if (schedule.grainCountAtOffsetOnDay(lastOffset, grain.dayOfYear) !=
                total)  // dayCrossingCost
                continue;
            starts[a].push_back(pos);
        }
    }
    return starts;
}

// One start on a prepared schedule.
void runEngine(const Solver::Config& config, MeetingSchedule& schedule,
               optimaru::Objective<MeetingSchedule>& calculator) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    optimaru::set_late_acceptance(
            engineConfig.acceptance, config.history_length,
            std::clamp<std::size_t>(128 * schedule.meetingAssignments.size(), 3200, 6400));
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    // With day_fit_value_probability a change move draws its start from the day-fit grains, and its
    // room uniformly. -1 = the engine's uniform draw, which keeps other starts reachable.
    std::vector<std::vector<int>> dayFitStarts;
    if (config.day_fit_value_probability > 0.0) {
        dayFitStarts = buildDayFitStarts(schedule);
        const double dayFitProbability = config.day_fit_value_probability;
        const MeetingSchedule* working = &schedule;
        const std::vector<std::vector<int>>* starts = &dayFitStarts;
        engineConfig.selection.value_hint = [working, starts, dayFitProbability](
                                                    std::mt19937_64& rng,
                                                    int assignmentIndex) -> int {
            if (optimaru::random_unit(rng) >= dayFitProbability) return -1;
            const std::vector<int>& fit = (*starts)[assignmentIndex];
            if (fit.empty()) return -1;
            const int roomCount = working->roomCount();
            // Two statements, because the evaluation order of call arguments is unspecified.
            const int grain = fit[rng() % fit.size()];
            return working->grainRoomOf(grain, optimaru::random_index(rng, roomCount));
        };
    }

    optimaru::Solver<MeetingSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    optimaru::add_own_moves(engine, config);
    schedule.score = engine.solve(schedule, calculator);
}

}  // namespace

void Solver::solve(MeetingSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // build the derived tables
    if (schedule.meetingAssignments.empty() || schedule.grainRoomCount() == 0) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    optimaru::solve_parallel_starts(
            config_, schedule,
            [](const Solver::Config& config, MeetingSchedule& candidate, int /*start*/) {
                DecomposedCalculator calculator;
                addDefaultConstraints(calculator);
                runEngine(config, candidate, calculator);
            });
    ScoreCalculator::score(schedule);
}

void Solver::solve(MeetingSchedule& schedule,
                   optimaru::DecomposedObjective<MeetingSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    optimaru::check_config(config_);
    if (!schedule.meetingAssignments.empty() && schedule.grainRoomCount() != 0) {
        runEngine(config_, schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace ms
