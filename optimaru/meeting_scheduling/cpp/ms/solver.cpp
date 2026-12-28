#include "ms/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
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

}  // namespace

namespace {

// Builds the engine settings of both solve() overloads and calls search(engine).
template <typename Search>
void runEngine(const Solver::Config& config, MeetingSchedule& schedule, int parallel_starts,
               const Search& search) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(128 * schedule.meetingAssignments.size(), 3200, 6400);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). Not for a length the caller set: that one may converge
    // at the limit.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    // With day_fit_value_probability a change move draws its start from the day-fit grains, and its
    // room uniformly. -1 = the engine's uniform draw, which keeps other starts reachable. The hook
    // reads only fixed input, so every parallel start may share it.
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

    engineConfig.run.parallel_starts = parallel_starts;
    // Every parallel start copies the Settings, but not a move or ruin registered on this engine.
    optimaru::Solver<MeetingSchedule> engine(std::move(engineConfig));
    search(engine);
}

}  // namespace

void Solver::solve(MeetingSchedule& schedule) {
    ScoreCalculator::prepare(schedule);  // build the derived tables
    if (schedule.meetingAssignments.empty() || schedule.grainRoomCount() == 0) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // A calculator for each start.
    runEngine(config_, schedule, std::max(1, config_.parallel_solver_count),
              [&schedule](optimaru::Solver<MeetingSchedule>& engine) {
                  engine.solve_multistart(schedule, [] {
                      auto calculator = std::make_unique<DecomposedCalculator>();
                      addDefaultConstraints(*calculator);
                      return calculator;
                  });
              });

    // The final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(MeetingSchedule& schedule,
                   optimaru::DecomposedObjective<MeetingSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    optimaru::check_config(config_);
    if (!schedule.meetingAssignments.empty() && schedule.grainRoomCount() != 0) {
        // The caller's calculator cannot be copied, so there is one start.
        runEngine(config_, schedule, 1,
                  [this, &schedule, &calculator](optimaru::Solver<MeetingSchedule>& engine) {
                      if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
                      engine.solve(schedule, calculator);
                  });
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace ms
