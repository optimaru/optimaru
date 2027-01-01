#include "ts/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <utility>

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

// Registers the use case's own moves (config.custom_moves in Python). To add one: write it in
// move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<TournamentSchedule>& engine, const Solver::Config& config,
                   const TournamentSchedule& schedule, const TeamDays* days) {
    if (config.team_count_moves && days != nullptr) {
        auto teamCount = makeTeamCountMove(schedule, days);
        if (teamCount) engine.add_move_operator(std::move(teamCount), kTeamCountWeight);
    }
}

// Change values from TeamDays: uniform among the teams that are available on the assignment's day
// and do not play it (so never the current team). -1 leaves the draw to the engine when there is
// none.
std::function<int(std::mt19937_64&, int)> availableTeamHint(const TournamentSchedule& schedule,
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

// The search of both solve() overloads.
void search(const Solver::Config& config, TournamentSchedule& schedule,
            optimaru::DecomposedObjective<TournamentSchedule>& calculator) {
    optimaru::Settings engineConfig = buildEngineConfig(config, schedule);

    // The value hint and TeamCountMove read the counts of TeamDays. An assembly without both hard
    // constraints has no such context, and is searched without them.
    const TeamDays* days = calculator.shared_context<TeamDays>();
    if (config.value_hint && days != nullptr)
        engineConfig.selection.value_hint = availableTeamHint(schedule, days);

    optimaru::Solver<TournamentSchedule> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config, schedule, days);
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

    // Parallel starts of this solver, not the engine's: the move and the value hint read their
    // start's solution and calculator, and the engine's starts share one config.
    optimaru::solve_parallel_starts(config_, schedule,
                                    [](const Config& config, TournamentSchedule& candidate, int) {
                                        DecomposedCalculator calculator;
                                        addDefaultConstraints(calculator);
                                        search(config, candidate, calculator);
                                        // The final score: a full recompute on the best solution.
                                        candidate.score = ScoreCalculator::score(candidate);
                                    });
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
