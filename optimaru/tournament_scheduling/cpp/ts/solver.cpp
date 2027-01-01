#include "ts/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "ts/constraints.hpp"
#include "ts/score/calculation/score_calculator.hpp"
#include "ts/move/custom/team_count_move.hpp"

// A build's own moves (docs/build-extensions.md, "A build's own moves"). This repository has none.
#if __has_include("ts/ext/moves.hpp")
#include "ts/ext/moves.hpp"
#endif

namespace ts {

namespace {

// TeamCountMove's weight beside 1 for change and swap together: one step in fifty (tuned on the
// benchmark at 30 s). At a higher weight it takes the steps that settle the schedule.
constexpr double kTeamCountWeight = 0.02;

// The engine configuration of every start.
optimaru::Settings buildEngineConfig(const Solver::Config& config,
                                     const TournamentSchedule& schedule) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    optimaru::set_late_acceptance(
            engineConfig.acceptance, config.history_length,
            std::clamp<std::size_t>(8 * schedule.teamAssignments.size(), 400, 3200));
    // A stalled search restarts with twice the history (AcceptanceSettings::history_growth). After
    // TeamCountMove a schedule starts out with uneven confrontations: a converged search rejects
    // it, the start of a stage does not. Not for a solve that starts from a given solution.
    if (optimaru::nothing_placed(schedule)) engineConfig.acceptance.history_growth = 2.0;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    return engineConfig;
}

// Change values for an assembly without TeamDays: the same draws as contextValueHint() below, with
// the day's teams counted from the working solution, which the engine edits in place. O(slots of
// the day + teams) per call. It has a scratch vector, so one hint serves one search thread.
std::function<int(std::mt19937_64&, int)> solutionValueHint(const TournamentSchedule& schedule) {
    struct State {
        const TournamentSchedule* solution;
        int teamCount;
        std::vector<std::vector<int>> assignmentsOfDay;
        std::vector<char> unavailable;  // (day, team) -> any UnavailabilityPenalty fact
        std::vector<char> playing;      // team -> holds a slot on the day asked about
    };
    auto state = std::make_shared<State>();
    state->solution = &schedule;
    state->teamCount = schedule.teamCount();
    state->assignmentsOfDay.resize(static_cast<std::size_t>(schedule.dayCount()));
    for (int i = 0; i < static_cast<int>(schedule.teamAssignments.size()); ++i)
        state->assignmentsOfDay[schedule.teamAssignments[i].day].push_back(i);
    state->unavailable.assign(static_cast<std::size_t>(schedule.dayCount()) * state->teamCount, 0);
    for (const UnavailabilityPenalty& penalty : schedule.unavailabilityPenalties)
        state->unavailable[static_cast<std::size_t>(penalty.day) * state->teamCount +
                           penalty.team] = 1;
    state->playing.assign(static_cast<std::size_t>(state->teamCount), 0);

    return [state](std::mt19937_64& rng, int entityIndex) -> int {
        State& st = *state;
        const std::vector<TeamAssignment>& slots = st.solution->teamAssignments;
        const int day = slots[entityIndex].day;
        const std::vector<int>& ofDay = st.assignmentsOfDay[day];
        for (int a : ofDay) {
            if (slots[a].team >= 0) st.playing[slots[a].team] = 1;
        }
        const char* unavailable = &st.unavailable[static_cast<std::size_t>(day) * st.teamCount];
        int picked = -1;
        std::uint32_t seen = 0;
        for (int u = 0; u < st.teamCount; ++u) {
            if (st.playing[u] != 0 || unavailable[u] != 0) continue;
            if (rng() % ++seen == 0) picked = u;
        }
        for (int a : ofDay) {
            if (slots[a].team >= 0) st.playing[slots[a].team] = 0;
        }
        return picked;
    };
}

// Registers the use case's own moves (config.custom_moves in Python). To add one: write it in
// move/custom/ and register it here, behind a switch of the Config. `counts` are what the team
// count move reads.
template <typename Counts>
void registerMoves(optimaru::Solver<TournamentSchedule>& engine, const Solver::Config& config,
                   const TournamentSchedule& schedule, Counts counts) {
    if (config.team_count_moves) {
        auto teamCount = makeTeamCountMove(schedule, std::move(counts));
        if (teamCount) engine.add_move_operator(std::move(teamCount), kTeamCountWeight);
    }
}

// Change values from TeamDays: uniform among the teams that are available on the assignment's day
// and do not play it (so never the current team). -1 leaves the draw to the engine when there is
// none. Draws exactly as solutionValueHint() above, which ts_plugin_test checks: change both.
std::function<int(std::mt19937_64&, int)> contextValueHint(const TournamentSchedule& schedule,
                                                           const TeamDays* days) {
    const TournamentSchedule* solution = &schedule;
    const int teamCount = schedule.teamCount();
    return [solution, days, teamCount](std::mt19937_64& rng, int entityIndex) -> int {
        const int day = solution->teamAssignments[entityIndex].day;
        int picked = -1;
        std::uint32_t seen = 0;
        for (int u = 0; u < teamCount; ++u) {
            if (days->cellCount(u, day) != 0 || days->penaltyCount(u, day) != 0) continue;
            if (rng() % ++seen == 0) picked = u;
        }
        return picked;
    };
}

// The search of both solve() overloads. The guided moves read the assembly's TeamDays; without it
// (picks without the two hard constraints) they keep the same counts themselves.
void search(const Solver::Config& config, TournamentSchedule& schedule,
            optimaru::DecomposedObjective<TournamentSchedule>& calculator) {
    const TeamDays* days = calculator.shared_context<TeamDays>();
    optimaru::Settings engineConfig = buildEngineConfig(config, schedule);
    if (config.value_hint) {
        engineConfig.selection.value_hint =
                days != nullptr ? contextValueHint(schedule, days) : solutionValueHint(schedule);
    }
    optimaru::Solver<TournamentSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    if (days != nullptr) {
        registerMoves(engine, config, schedule, ContextCounts(days));
    } else {
        registerMoves(engine, config, schedule, OwnedCounts(schedule));
    }
    engine.solve(schedule, calculator);
}

}  // namespace

void Solver::solve(TournamentSchedule& schedule) {
    ScoreCalculator::validate(schedule);
    if (schedule.teamAssignments.empty() || schedule.teamCount() == 0) {
        ScoreCalculator::score(schedule);
        return;
    }
    optimaru::check_config(config_);

    // Each start is a Solver of its own, with its own calculator: the move and the value hint read
    // their start's solution, so the engine's multi-start, which shares one config, does not work
    // here.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(
                config_, schedule, [](const Config& config, TournamentSchedule& candidate, int) {
                    Solver worker(config);
                    worker.solve(candidate);
                });
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    search(config_, schedule, calculator);

    // The final score: a full recompute on the best solution.
    schedule.score = ScoreCalculator::score(schedule);
}

void Solver::solve(TournamentSchedule& schedule,
                   optimaru::DecomposedObjective<TournamentSchedule>& calculator) {
    ScoreCalculator::validate(schedule);
    optimaru::check_config(config_);
    if (!schedule.teamAssignments.empty() && schedule.teamCount() != 0) {
        search(config_, schedule, calculator);
    }

    // Score the best solution with the caller's assembly. The calculator stays on it, so
    // constraint_totals() explains this score.
    calculator.rebuild(schedule);
    schedule.score = calculator.score();
}

}  // namespace ts
