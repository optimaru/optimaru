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

// A build's own moves (docs/build-extensions.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("ms/ext/moves.hpp")
#include "ms/ext/moves.hpp"
#endif

namespace ms {

namespace {

// Per-assignment "day-fit" starting grain positions: the positions at which
// the meeting's whole [start, start + duration) interval still lands on
// existing grains of the start grain's own day — exactly the starts that
// satisfy hard 2 (overtimeCost) and hard 5 (dayCrossingCost). The composite
// value range is (grain x room), so these are the grain halves a guided
// change move should prefer; the room half stays uniform because every room
// is legal (only its capacity is penalized, by hard 4 roomCapacityCost).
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
            if (total == 0)  // overtime (hard 2)
                continue;
            if (schedule.grainCountAtOffsetOnDay(lastOffset, grain.dayOfYear) !=
                total)  // crosses a day border (hard 5)
                continue;
            starts[a].push_back(pos);
        }
    }
    return starts;
}

}  // namespace

namespace {

// Shared engine wiring for both solve() overloads: termination, late
// acceptance, the move mix, the ALNS knobs and the day-fit value recommender
// (which reads only fixed input, so it applies to the plugin path too).
// search(engine) then runs it: the engine's multi-start with a calculator per
// start, or one start on the calculator the caller brought.
template <typename Search>
void runEngine(const Solver::Config& config, MeetingSchedule& schedule, int parallel_starts,
               const Search& search) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // history_length 0 = auto-scale with the instance (see Config).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(128 * schedule.meetingAssignments.size(), 3200, 6400);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;

    // Guided value selection over the composite (grain x room) value range:
    // with probability day_fit_value_probability a change move draws its start
    // from the meeting's day-fit grains, so the search never wanders into the
    // hard 2 (overtime) / hard 5 (day crossing) region; the room half stays
    // uniform because every room is legal. Returning -1 (hook disabled, or the
    // remaining probability mass) falls back to the engine's uniform draw,
    // which is what keeps the day-crossing states available as stepping
    // stones — forcing day-fit on every draw measured worse than 0.8.
    // The hook reads only fixed input (room count, the precomputed start
    // lists), never a decision variable, so the engine's multi-start — which
    // copies this config into every worker thread while the workers mutate
    // their own solution copies — stays safe. A hook reading live variables
    // would have to run its starts through optimaru::solve_parallel_starts
    // (the pattern of school timetabling's canonical solver).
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
            // Two statements: the order a call's arguments are evaluated in is
            // the compiler's, and these two draws must come in one order.
            const int grain = fit[rng() % fit.size()];
            return working->grainRoomOf(grain, optimaru::random_index(rng, roomCount));
        };
    }

    engineConfig.run.parallel_starts = parallel_starts;
    // Everything above travels in the Settings, which every start copies. A
    // custom move or ruin registered on this engine would not:
    // solve_multistart() runs its starts with the built-ins only.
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

    // Multi-start when parallel_solver_count > 1. Each start gets a default
    // constraint assembly of its own (the calculators are stateful).
    runEngine(config_, schedule, std::max(1, config_.parallel_solver_count),
              [&schedule](optimaru::Solver<MeetingSchedule>& engine) {
                  engine.solve_multistart(schedule, [] {
                      auto calculator = std::make_unique<DecomposedCalculator>();
                      addDefaultConstraints(*calculator);
                      return calculator;
                  });
              });

    // The authoritative final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(MeetingSchedule& schedule,
                   optimaru::DecomposedObjective<MeetingSchedule>& calculator) {
    ScoreCalculator::prepare(schedule);
    optimaru::check_config(config_);
    if (!schedule.meetingAssignments.empty() && schedule.grainRoomCount() != 0) {
        // Single-start: the caller-owned calculator cannot be cloned, so the
        // multi-start workers would have nothing to score with.
        runEngine(config_, schedule, 1,
                  [this, &schedule, &calculator](optimaru::Solver<MeetingSchedule>& engine) {
                      if (config_.stop_flag) engine.share_stop_flag(config_.stop_flag);
                      engine.solve(schedule, calculator);
                  });
    }

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace ms
