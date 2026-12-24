#include "fl/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "fl/constraints.hpp"
#include "fl/score/calculation/score_calculator.hpp"
#include "fl/move/custom/facility_plan.hpp"
#include "fl/move/custom/close_facility_move.hpp"
#include "fl/move/custom/swap_facility_move.hpp"
#include "fl/move/custom/open_facility_move.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/move/custom/operators.hpp"
#include "optimaru/utils/random.hpp"

// A build's own moves (docs/extending.md, "A build's own moves"): its header
// registers a MoveExtension for this use case's solution type, which every engine
// below adds before it solves. This repository has none.
#if __has_include("fl/ext/moves.hpp")
#include "fl/ext/moves.hpp"
#endif

namespace fl {

namespace {

// The share of Config::custom_move_probability that the macro moves are
// drawn with once late acceptance has started over (see runEngine).
constexpr double kLaterStageShare = 0.1;

// The use case's own moves (in Python: config.custom_moves), each an entry of the
// step's move table beside the small moves and the built-in strategies
// (core/optimaru/move/move_table.hpp). To add a move:
// write it in move/custom/ and register it here, behind a switch of the Config.
void registerMoves(optimaru::Solver<FacilityLocationProblem>& engine, const Solver::Config& config,
                   const FacilityLocationProblem& problem,
                   const std::shared_ptr<std::vector<int>>& preference, int preferenceKeep) {
    if (preference && config.close_facility_moves) {
        engine.add_move_operator(std::make_unique<CloseFacilityMove>(
                preference, preferenceKeep, config.close_facility_migrate_probability));
    }
    // Enough consumers for a facility to fill itself from (pullReach).
    int reach = 0;
    std::shared_ptr<std::vector<int>> nearest;
    if ((preference && config.swap_facility_moves) || config.open_facility_moves) {
        reach = pullReach(problem);
        nearest = buildNearestConsumers(problem, reach);
    }
    if (preference && config.swap_facility_moves) {
        engine.add_move_operator(
                std::make_unique<SwapFacilityMove>(preference, preferenceKeep, nearest, reach));
    }
    if (config.open_facility_moves) {
        engine.add_move_operator(std::make_unique<OpenFacilityMove>(nearest, reach));
    }
}

// Shared engine wiring for both solve() overloads: construction heuristic +
// late-acceptance local search (+ ALNS kicks), plus the domain's own macro
// move, on the constraint assembly it is given: the default one or the
// caller's.
void runEngine(const Solver::Config& config, FacilityLocationProblem& problem,
               optimaru::Objective<FacilityLocationProblem>& calculator) {
    optimaru::Settings engineConfig = optimaru::settings_from(config);
    // history_length 0 = auto-scale with the instance (see Config).
    engineConfig.acceptance.history_length =
            config.history_length != 0
                    ? config.history_length
                    : std::clamp<std::size_t>(8 * problem.consumers.size(), 400, 3200);
    // A limit that comes before late acceptance has converged ends on a descent
    // (AcceptanceSettings::closing_descent). A length the caller set may be
    // the one that converges at the limit, which a descent would cut short.
    if (config.history_length == 0) engineConfig.acceptance.closing_descent = 0.1;
    engineConfig.moves.change_weight = config.change_weight;
    engineConfig.moves.swap_weight = config.swap_weight;
    engineConfig.strategies.descent_weight = config.descent_weight;
    engineConfig.custom_moves.share = config.custom_move_probability;
    // A solve that the construction starts restarts late acceptance with a
    // doubled history when it stalls (AcceptanceSettings::history_growth).
    // The first stage is the descent in which the macro moves close what the
    // construction opened, at the full share. From the first restart on they
    // are drawn on a tenth of the steps the share allows: a later stage takes
    // a worse solution for a long while, the macro moves cost a pass over
    // every consumer each, and at the full share they take the steps that
    // settle who goes where (Config::swap_facility_moves has the
    // measurements). A solve from a given assignment has no stages, for
    // there is no worse score to start over from, and so the full share
    // throughout.
    if (optimaru::nothing_placed(problem)) {
        engineConfig.acceptance.history_growth = 2.0;
        engineConfig.acceptance.later_stage_custom_move_share = kLaterStageShare;
    }

    // Nearby selection: consumer-to-consumer Euclidean degree distance (the
    // ordering is what matters, so the sqrt/meter scaling is skipped). The
    // problem outlives the engine run, so capturing it by reference is safe.
    if (config.nearby_probability > 0.0 && config.nearby_size > 0) {
        engineConfig.selection.nearby.probability = config.nearby_probability;
        engineConfig.selection.nearby.size = config.nearby_size;
        const FacilityLocationProblem& fixed = problem;
        engineConfig.selection.nearby.distance = [&fixed](int a, int b) {
            const Location& la = fixed.consumers[a].location;
            const Location& lb = fixed.consumers[b].location;
            const double dLat = la.latitude - lb.latitude;
            const double dLon = la.longitude - lb.longitude;
            return dLat * dLat + dLon * dLon;
        };
    }

    // Distance-ordered facility shortlist per consumer: where
    // CloseFacilityMove and SwapFacilityMove look for a new home for each
    // evicted consumer. A shortlist of 0 (close_facility_keep) leaves both
    // moves out.
    const int preferenceKeep = std::min(config.close_facility_keep, problem.facilityCount());
    std::shared_ptr<std::vector<int>> preference;
    if ((config.close_facility_moves || config.swap_facility_moves) && preferenceKeep > 0)
        preference = buildFacilityPreference(problem, preferenceKeep);

    // Guided change-move targets: draw the consumer's new facility from its
    // k nearest ones with the configured probability (-1 falls back to the
    // engine's uniform draw).
    std::shared_ptr<std::vector<int>> valuePreference;
    const int valueKeep = std::min(config.value_recommender_keep, problem.facilityCount());
    if (config.value_recommender_probability > 0.0 && valueKeep > 0) {
        valuePreference = (valueKeep == preferenceKeep && preference)
                                  ? preference
                                  : buildFacilityPreference(problem, valueKeep);
        const double p = config.value_recommender_probability;
        engineConfig.selection.value_hint = [valuePreference, valueKeep, p](
                                                    std::mt19937_64& rng, int entityIndex) -> int {
            if (optimaru::random_unit(rng) >= p) return -1;
            const std::size_t base = static_cast<std::size_t>(entityIndex) * valueKeep;
            return (*valuePreference)[base + rng() % valueKeep];
        };
    }

    optimaru::Solver<FacilityLocationProblem> engine(std::move(engineConfig));
    if (config.stop_flag) engine.share_stop_flag(config.stop_flag);
    registerMoves(engine, config, problem, preference, preferenceKeep);
    engine.solve(problem, calculator);
}

}  // namespace

void Solver::solve(FacilityLocationProblem& problem) {
    ScoreCalculator::prepare(problem);  // distance matrix
    if (problem.consumers.empty() || problem.facilities.empty()) {
        ScoreCalculator::score(problem);
        return;
    }
    optimaru::check_config(config_);

    // Independent parallel starts (the school-timetabling pattern): each start
    // is a single-start Solver of its own. The engine's own multi-start cannot
    // be used, because it runs the built-in move mix only — a registered
    // custom operator like CloseFacilityMove is per-Solver and stateful, so
    // it would silently vanish in the worker threads.
    if (config_.parallel_solver_count > 1) {
        optimaru::solve_parallel_starts(
                config_, problem,
                [](const Config& config, FacilityLocationProblem& candidate, int) {
                    Solver worker(config);
                    worker.solve(candidate);
                });
        return;
    }

    DecomposedCalculator calculator;
    addDefaultConstraints(calculator);
    runEngine(config_, problem, calculator);

    // The authoritative final score: a full recompute on the best solution.
    problem.score = ScoreCalculator::score(problem);
}

void Solver::solve(FacilityLocationProblem& problem,
                   optimaru::DecomposedObjective<FacilityLocationProblem>& calculator) {
    ScoreCalculator::prepare(problem);  // distance matrix
    optimaru::check_config(config_);
    if (!problem.consumers.empty() && !problem.facilities.empty())
        runEngine(config_, problem, calculator);

    // Score the final solution with the caller's constraint assembly (custom
    // weights included) and leave the calculator primed on it, so
    // constraint_totals() explains exactly this score.
    calculator.rebuild(problem);
    problem.score = calculator.score();
}

}  // namespace fl
