// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLVER_CONFIG_HPP
#define OPTIMARU_SOLVER_CONFIG_HPP

// What the Solver::Config of every use case shares, and the three things every
// use case's solver does with it: check it, turn it into the engine's
// Settings, and run parallel starts (independent or cooperative) of its own
// single-start solve.
//
//   struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
//       double change_weight = 0.75;  // ... the use case's own knobs
//   };
//
// (and optimaru::AcceptanceConfig, where the caller chooses the acceptance rule)
//
//   optimaru::check_config(config);                           // before anything is touched
//   optimaru::Settings settings = optimaru::settings_from(config);
//   settings.moves.change_weight = config.change_weight;  // ... its own knobs
//
// optimaru/python/solver_config.hpp binds the same fields to Python, under the
// same names.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/score/score.hpp"
#include "optimaru/search/cooperation.hpp"
#include "optimaru/settings.hpp"
#include "optimaru/utils/worker_threads.hpp"

namespace optimaru {

// The first base of a use case's Solver::Config. ScoreT is the Score the use
// case reports: the engine's (hard, soft) Score, the three-level
// HardMediumSoftScore, or one of its own that declares
// `static ScoreT unreachable()`.
template <typename ScoreT>
struct SolverConfigBase {
    using score_type = ScoreT;

    // Wall-clock budget. 0 stops before the first step: the solve then returns
    // the construction (or a complete seed) unchanged.
    std::chrono::milliseconds time_limit{std::chrono::seconds(30)};

    // Stop early once the best score reaches this. The default is above every
    // score, so it never fires.
    ScoreT target_score = ScoreT::unreachable();
    // Optional early exits; 0 disables each one (so step_limit = 0 means "no
    // step limit", not "no search").
    std::chrono::milliseconds stall_time_limit{0};
    std::int64_t step_limit = 0;
    std::int64_t stall_step_limit = 0;

    // Late-acceptance history length. 0 = the use case's automatic size.
    std::size_t history_length = 0;
    std::uint64_t seed = 0;

    // Independent parallel starts: start i searches its own copy of the
    // constructed problem with seed + i and the full budget; the best score
    // wins (the lowest start on ties). A start that reaches target_score
    // stops the others, which hand over their best so far.
    int parallel_solver_count = 1;

    // Cooperative parallel starts (RunSettings::cooperation_interval and
    // cooperation_margin): every cooperation_interval steps the starts meet,
    // and a start whose best lags the best of all by more than the margin goes
    // on from it. 0 = independent starts.
    std::int64_t cooperation_interval = 0;
    std::chrono::milliseconds cooperation_period{0};
    double cooperation_margin = 0.0;

    // ScoreChecks::Full re-verifies the incremental score against a full
    // recompute after every move (a debugging aid; much slower).
    ScoreChecks score_checks = ScoreChecks::Off;

    // Called on every new best as on_new_best(step, score). With parallel
    // starts only start 0 reports.
    std::function<void(std::int64_t, const ScoreT&)> on_new_best;

    // Internal to solve_parallel_starts, which sets it on each start's copy of
    // the Config: the first start that fails or reaches the target raises it,
    // and every start's engine checks it once a step. Not for a caller to
    // set: a flag set from outside is replaced when there is more than one
    // start, and a solver on the engine's own multi-start never reads it.
    // Null in any other solve.
    std::shared_ptr<std::atomic<bool>> stop_flag;
    // Internal the same way: the cooperative run's hub and this start's place
    // in it, which settings_from passes on to the engine.
    std::shared_ptr<CooperationHub> cooperation_hub;
    int start_index = 0;
};

// The second base, for a use case that runs the engine's adaptive ruin &
// recreate (ALNS) kicks: the knobs of PerturbationSettings and RuinRecreateSettings, with their
// defaults. A use case tuned differently sets its own in its Config's constructor.
struct RuinRecreateConfig {
    bool ruin_recreate = true;
    std::int64_t ruin_recreate_unimproved_step_trigger = 5000;
    double ruin_recreate_min_ruin_fraction = 0.10;
    double ruin_recreate_max_ruin_fraction = 0.30;
    int ruin_recreate_max_ruin_count = 60;
    double ruin_recreate_operator_decay = 0.8;
    // Four rewards, indexed NEW_BEST / BETTER / ACCEPTED / REJECTED.
    std::vector<double> ruin_recreate_rewards{33.0, 9.0, 3.0, 0.0};
    std::int64_t ruin_recreate_polish_steps = 5000;
};

// A further base, for a use case that lets the caller choose the acceptance
// rule: the rule and the one or two parameters each rule has, with the
// engine's defaults. A use case with another default rule sets it in its
// Config's constructor. history_length (SolverConfigBase) is late acceptance's.
struct AcceptanceConfig {
    AcceptanceRule rule = AcceptanceRule::LateAcceptance;

    // EntityTabu: for how many steps a moved entity stays tabu.
    int tabu_tenure = 7;

    // SimulatedAnnealing: the starting temperature (hard, soft), cooling to 0
    // over the time limit (or the step limit, when that is further along).
    // (0, 0) is automatic: hard 0 and soft =
    // simulated_annealing_temperature_fraction * |the start's soft level|, at
    // least 1. A medium level folded into the engine's soft does not count.
    Score start_temperature{0, 0.0};
    double simulated_annealing_temperature_fraction = 0.01;

    // GreatDeluge: how much the water level, which starts at the start's
    // score, rises per step. (0, 0) leaves it there: only moves that keep the
    // score at or above the start's are taken.
    Score water_level_step{0, 0.0};

    // StepCountingHillClimbing: the bar is reset to the current score every
    // this many steps.
    std::int64_t recount_interval = 400;

    // RecordToRecordTravel: the acceptable gap below the best score, as a
    // fraction of the start's soft magnitude, shrinking from start to end
    // over the solve.
    double record_to_record_start_gap = 0.02;
    double record_to_record_end_gap = 0.0;
};

namespace detail {

// Whether Config derives from SolverConfigBase<its score type>.
template <typename Config, typename = void>
struct HasSolverConfigBase : std::false_type {};
template <typename Config>
struct HasSolverConfigBase<Config, std::void_t<typename Config::score_type>>
    : std::is_base_of<SolverConfigBase<typename Config::score_type>, Config> {};

// Whether a solved candidate has reached its Config's target. A Config that
// keeps its target outside SolverConfigBase has none the pool can read.
template <typename Config, typename Problem>
bool reached_target(const Config& config, const Problem& candidate) {
    if constexpr (HasSolverConfigBase<Config>::value) {
        return candidate.score >= config.target_score;
    } else {
        (void)config;
        (void)candidate;
        return false;
    }
}

template <typename Config, typename = void>
struct HasAsMoveKnobs : std::false_type {};
template <typename Config>
struct HasAsMoveKnobs<
        Config, std::void_t<decltype(std::declval<const Config&>().ruin_recreate_as_move_weight)>>
    : std::true_type {};

}  // namespace detail

// What cannot be checked field by field. Call it first, so a bad Config is
// refused before the problem is touched.
template <typename Config>
void check_config(const Config& config) {
    (void)config;  // a Config on none of the bases below has nothing to check here
    if constexpr (detail::HasSolverConfigBase<Config>::value) {
        if (config.cooperation_period.count() < 0) {
            throw std::invalid_argument("cooperation_period must be >= 0");
        }
        if (config.cooperation_interval < 0) {
            throw std::invalid_argument("cooperation_interval must be >= 0 (0 = independent)");
        }
        if (!(config.cooperation_margin >= 0.0) || !std::isfinite(config.cooperation_margin)) {
            throw std::invalid_argument("cooperation_margin must be finite and >= 0");
        }
    }
    if constexpr (std::is_base_of_v<RuinRecreateConfig, Config>) {
        if (config.ruin_recreate_rewards.size() != 4) {
            throw std::invalid_argument("ruin_recreate_rewards must contain exactly 4 values");
        }
    }
    if constexpr (std::is_base_of_v<AcceptanceConfig, Config>) {
        const auto finite_from = [](double value, double least, bool inclusive) {
            return std::isfinite(value) && (inclusive ? value >= least : value > least);
        };
        const auto amount = [&finite_from](const Score& value) {
            return value.hard >= 0 && finite_from(value.soft, 0.0, true);
        };
        if (config.tabu_tenure < 0) throw std::invalid_argument("entity_tabu_size must be >= 0");
        if (!amount(config.start_temperature)) {
            throw std::invalid_argument(
                    "simulated_annealing_starting_temperature must be finite and >= 0");
        }
        if (!finite_from(config.simulated_annealing_temperature_fraction, 0.0, false)) {
            throw std::invalid_argument(
                    "simulated_annealing_temperature_fraction must be finite and > 0");
        }
        if (!amount(config.water_level_step)) {
            throw std::invalid_argument("great_deluge_water_level_step must be finite and >= 0");
        }
        if (config.recount_interval <= 0) {
            throw std::invalid_argument("step_counting_hill_climbing_size must be positive");
        }
        if (!finite_from(config.record_to_record_start_gap, 0.0, true)) {
            throw std::invalid_argument("record_to_record_start_gap must be finite and >= 0");
        }
        if (!finite_from(config.record_to_record_end_gap, 0.0, true)) {
            throw std::invalid_argument("record_to_record_end_gap must be finite and >= 0");
        }
    }
}

// The engine Settings a use case starts from: every field of the shared bases
// in its place. The use case then sets what is its own (the acceptance history
// behind history_length = 0, the move mix, nearby selection, ...).
//
// A use case with a Score of its own also sets limits.target_score and
// on_new_best itself: both need its conversion to and from the engine's Score.
template <typename Config>
Settings settings_from(const Config& config) {
    Settings settings;
    settings.run.seed = config.seed;
    settings.run.score_checks = config.score_checks;
    settings.stop.time_limit = config.time_limit;
    settings.stop.stall_time_limit = config.stall_time_limit;
    settings.stop.step_limit = config.step_limit;
    settings.stop.stall_step_limit = config.stall_step_limit;
    if constexpr (detail::HasSolverConfigBase<Config>::value) {
        settings.run.cooperation_interval = config.cooperation_interval;
        settings.run.cooperation_period = config.cooperation_period;
        settings.run.cooperation_margin = config.cooperation_margin;
        settings.run.cooperation_hub = config.cooperation_hub;
        settings.run.start_index = config.start_index;
    }
    if constexpr (std::is_base_of_v<SolverConfigBase<Score>, Config>) {
        settings.stop.target_score = config.target_score;
        settings.run.on_new_best = config.on_new_best;
    }
    if constexpr (std::is_base_of_v<AcceptanceConfig, Config>) {
        AcceptanceSettings& acceptance = settings.acceptance;
        acceptance.rule = config.rule;
        acceptance.tabu_tenure = config.tabu_tenure;
        acceptance.start_temperature = config.start_temperature;
        acceptance.start_temperature_fraction = config.simulated_annealing_temperature_fraction;
        acceptance.water_level_step = config.water_level_step;
        acceptance.recount_interval = config.recount_interval;
        acceptance.rrt_start_gap = config.record_to_record_start_gap;
        acceptance.rrt_end_gap = config.record_to_record_end_gap;
    }
    if constexpr (std::is_base_of_v<RuinRecreateConfig, Config>) {
        settings.perturbation.enabled = config.ruin_recreate;
        settings.perturbation.unimproved_step_trigger =
                config.ruin_recreate_unimproved_step_trigger;
        PerturbationSettings& kicks = settings.perturbation;
        kicks.min_ruin_fraction = config.ruin_recreate_min_ruin_fraction;
        kicks.max_ruin_fraction = config.ruin_recreate_max_ruin_fraction;
        kicks.max_ruin_count = config.ruin_recreate_max_ruin_count;
        kicks.polish_steps = config.ruin_recreate_polish_steps;
        settings.ruin_recreate.operator_decay = config.ruin_recreate_operator_decay;
        settings.ruin_recreate.rewards = config.ruin_recreate_rewards;
        if constexpr (detail::HasAsMoveKnobs<Config>::value) {
            settings.strategies.ruin_recreate_weight = config.ruin_recreate_as_move_weight;
            settings.strategies.ruin_recreate_max_ruin = config.ruin_recreate_as_move_max_ruin;
        }
    }
    return settings;
}

// Parallel starts of a use case's own single-start solve, for a solver the
// engine's Solver::solve_multistart cannot serve: one that registers custom
// operators, or whose Settings capture the problem they search. Independent,
// or cooperative with config.cooperation_interval > 0: each start's Config
// then carries the run's CooperationHub, which settings_from hands to the
// first engine search of that start (a second search of the same start runs
// on its own).
//
// Start i runs solve_one(start_config, candidate, i) on a copy of `problem`,
// where start_config is `config` with seed + i, one start, the run's stop flag
// and (for i > 0) no on_new_best. solve_one leaves candidate.score set, also
// when the stop flag ended its search early. The best score wins, the lowest
// start on ties. With one start, solve_one runs on `problem` itself with
// `config` as it is.
//
// A start whose candidate reaches config.target_score ends the run, as in
// solve_multistart: the other starts stop at their next step and hand over
// their best so far, and the best of all starts wins. Which start gets there
// first depends on the threads, so with a reachable target two runs with the
// same seed can return different solutions.
//
// Exception-safe like solve_multistart: a start that throws stops the others at
// their next step, every thread is joined, and the first failure (in start
// order) is rethrown here with `problem` left as it was.
template <typename Config, typename Problem, typename SolveOne>
void solve_parallel_starts(const Config& config, Problem& problem, const SolveOne& solve_one) {
    const int starts = std::max(1, config.parallel_solver_count);
    if (starts == 1) {
        solve_one(config, problem, 0);
        return;
    }
    std::vector<Problem> candidates(static_cast<std::size_t>(starts), problem);
    std::vector<std::exception_ptr> failures(candidates.size());
    auto stop = std::make_shared<std::atomic<bool>>(false);
    std::shared_ptr<CooperationHub> hub;
    if constexpr (detail::HasSolverConfigBase<Config>::value) {
        if (config.cooperation_interval > 0 || config.cooperation_period.count() > 0) {
            hub = std::make_shared<CooperationHub>(starts);
        }
    }
    run_worker_threads(starts, *stop,
                       [&config, &candidates, &failures, &stop, &hub, &solve_one](int i) {
                           const auto index = static_cast<std::size_t>(i);
                           try {
                               Config start = config;
                               start.parallel_solver_count = 1;
                               start.stop_flag = stop;
                               start.seed += static_cast<std::uint64_t>(i);
                               if constexpr (detail::HasSolverConfigBase<Config>::value) {
                                   start.cooperation_hub = hub;
                                   start.start_index = i;
                               }
                               if (i != 0) start.on_new_best = nullptr;  // only start 0 reports
                               solve_one(start, candidates[index], i);
                               // A start whose solve never reached the engine's search must not
                               // keep the others waiting.
                               if (hub) hub->leave(i);
                               if (detail::reached_target(start, candidates[index]))
                                   stop->store(true);
                           } catch (...) {
                               if (hub) hub->leave(i);
                               failures[index] = std::current_exception();
                               stop->store(true);
                           }
                       });
    for (const std::exception_ptr& failure : failures) {
        if (failure) std::rethrow_exception(failure);
    }
    std::size_t best = 0;
    for (std::size_t i = 1; i < candidates.size(); ++i) {
        if (candidates[i].score > candidates[best].score) best = i;
    }
    problem = std::move(candidates[best]);
}

}  // namespace optimaru

#endif  // OPTIMARU_SOLVER_CONFIG_HPP
