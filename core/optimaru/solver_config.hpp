// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_SOLVER_CONFIG_HPP
#define OPTIMARU_SOLVER_CONFIG_HPP

// What the Solver::Config of every use case shares, and what every use case's solver does with it:
// check it, turn it into the engine's Settings, and run parallel starts.
//
//   struct Config : optimaru::SolverConfigBase<Score>, optimaru::RuinRecreateConfig {
//       double change_weight = 0.75;  // ... the use case's own knobs
//   };
//
//   optimaru::check_config(config);                           // before anything is touched
//   optimaru::Settings settings = optimaru::settings_from(config);
//   settings.moves.change_weight = config.change_weight;  // ... its own knobs
//
// Derive from optimaru::AcceptanceConfig too where the caller chooses the acceptance rule.
// optimaru/python/solver_config.hpp binds the same fields to Python under the same names.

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
#include "optimaru/settings.hpp"
#include "optimaru/utils/worker_threads.hpp"

namespace optimaru {

// The first base of a use case's Solver::Config. ScoreT is the Score the use case reports: the
// engine's Score, HardMediumSoftScore, or its own with a `static ScoreT unreachable()`.
template <typename ScoreT>
struct SolverConfigBase {
    using score_type = ScoreT;

    // Wall-clock budget, counted from started_at. 0 returns the construction (or a complete seed)
    // unchanged.
    std::chrono::milliseconds time_limit{std::chrono::seconds(30)};
    // When time_limit started counting (Limits::started_at); by default the start of the engine's
    // solve(). The Python solve() and solve_request() set the moment they were called.
    std::chrono::steady_clock::time_point started_at{};

    // Stop once the best score reaches this. The default never fires.
    ScoreT target_score = ScoreT::unreachable();
    // Optional early exits; 0 disables each one.
    std::chrono::milliseconds stall_time_limit{0};
    std::int64_t step_limit = 0;
    std::int64_t stall_step_limit = 0;

    // Late-acceptance history length. 0 = the use case's automatic size.
    std::size_t history_length = 0;
    std::uint64_t seed = 0;

    // Independent starts, each on its own copy with seed + i and the full budget; the best score
    // wins, the lowest start on ties. A start that reaches target_score stops the others.
    int parallel_solver_count = 1;

    // ScoreChecks::Full compares the incremental score with a full recompute after every move (for
    // debugging; much slower).
    ScoreChecks score_checks = ScoreChecks::Off;

    // Called on every new best as on_new_best(step, score); with parallel starts, by start 0 only.
    std::function<void(std::int64_t, const ScoreT&)> on_new_best;

    // Internal to solve_parallel_starts, which sets it on each start's Config: raised by the first
    // start that fails or reaches the target, and checked by every engine once a step. A flag set
    // from outside is replaced when there is more than one start.
    std::shared_ptr<std::atomic<bool>> stop_flag;

    // The construction portfolio (construct/construction_extension.hpp). Off by default.
    ConstructionPortfolioMode construction_portfolio = ConstructionPortfolioMode::Off;
    double construction_portfolio_seconds = 0.0;

    // The caller's move libraries and their share of all steps (CustomMoveSettings). None by
    // default.
    std::vector<const MoveLibrary*> move_libraries;
    double move_library_share = 0.1;
    // Internal to solve_parallel_starts (ConstructionSettings::start). 0 in any other solve.
    int start_index = 0;
    // Set by a use case that builds the start itself, before a nested solve, when that start is not
    // a caller's seed (ConstructionSettings::prebuilt).
    bool construction_prebuilt = false;

#ifdef OPTIMARU_EXT_RUN
    // The build's own run settings (extension point in settings.hpp).
    ext::RunExtension extension;
#endif
};

// The second base, for a use case with adaptive ruin & recreate (ALNS) kicks: the knobs of
// PerturbationSettings and RuinRecreateSettings, with their defaults. A use case tuned differently
// sets its own in its Config's constructor.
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

// A further base, for a use case that lets the caller choose the acceptance rule: the rule and its
// parameters, with the engine's defaults. history_length (SolverConfigBase) is late acceptance's.
struct AcceptanceConfig {
    AcceptanceRule rule = AcceptanceRule::LateAcceptance;

    // EntityTabu: for how many steps a moved entity stays tabu.
    int tabu_tenure = 7;

    // SimulatedAnnealing: the starting temperature (hard, soft), cooling to 0 over the time limit
    // (or the step limit, when that is further along). (0, 0) is automatic: hard 0 and soft =
    // simulated_annealing_temperature_fraction * |the start's soft level|, at least 1. A medium
    // level folded into the engine's soft does not count.
    Score start_temperature{0, 0.0};
    double simulated_annealing_temperature_fraction = 0.01;

    // GreatDeluge: how much the water level, which starts at the start's score, rises per step. (0,
    // 0) leaves it there.
    Score water_level_step{0, 0.0};

    // StepCountingHillClimbing: the bar is reset to the current score every this many steps.
    std::int64_t recount_interval = 400;

    // RecordToRecordTravel: the acceptable gap below the best score, as a fraction of the start's
    // soft magnitude, shrinking from start to end over the solve.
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

// Whether a Config carries the build's own run settings (extension point in settings.hpp).
template <typename Config, typename = void>
struct HasRunExtension : std::false_type {};
template <typename Config>
struct HasRunExtension<Config, std::void_t<decltype(std::declval<const Config&>().extension)>>
    : std::true_type {};

#ifdef OPTIMARU_EXT_RUN
// A Config's run extension; one of the defaults for a Config that carries none.
template <typename Config>
ext::RunExtension run_extension_of(const Config& config) {
    if constexpr (HasRunExtension<Config>::value) {
        return config.extension;
    } else {
        (void)config;
        return {};
    }
}
#endif

// Whether a solved candidate has reached its Config's target. False for a Config that keeps its
// target outside SolverConfigBase.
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

// Whether a Config carries the construction portfolio's two settings.
template <typename Config, typename = void>
struct HasConstructionPortfolio : std::false_type {};
template <typename Config>
struct HasConstructionPortfolio<
        Config, std::void_t<decltype(std::declval<const Config&>().construction_portfolio),
                            decltype(std::declval<const Config&>().construction_portfolio_seconds)>>
    : std::true_type {};

// Whether a Config carries the move libraries and their share.
template <typename Config, typename = void>
struct HasMoveLibraries : std::false_type {};
template <typename Config>
struct HasMoveLibraries<Config,
                        std::void_t<decltype(std::declval<const Config&>().move_libraries),
                                    decltype(std::declval<const Config&>().move_library_share)>>
    : std::true_type {};

// Whether a Config carries started_at.
template <typename Config, typename = void>
struct HasStartedAt : std::false_type {};
template <typename Config>
struct HasStartedAt<Config, std::void_t<decltype(std::declval<const Config&>().started_at)>>
    : std::true_type {};

template <typename Config, typename = void>
struct HasAsMoveKnobs : std::false_type {};
template <typename Config>
struct HasAsMoveKnobs<
        Config, std::void_t<decltype(std::declval<const Config&>().ruin_recreate_as_move_weight)>>
    : std::true_type {};

}  // namespace detail

// Checks across fields. Call it first, so that a bad Config is refused before the problem is
// touched.
template <typename Config>
void check_config(const Config& config) {
    (void)config;  // a Config on neither base below has nothing to check here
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

// When this Config's time limit started counting: the caller's started_at, or now. A use case with
// a deadline of its own takes it from here: deadline = solve_started_at(config) + time_limit.
template <typename Config>
std::chrono::steady_clock::time_point solve_started_at(const Config& config) {
    return config.started_at == std::chrono::steady_clock::time_point{}
                   ? std::chrono::steady_clock::now()
                   : config.started_at;
}

// The engine Settings of a Config: every field of the shared bases. The use case then sets its own
// (history_length = 0, the move mix, nearby selection, ...). With a Score of its own it also sets
// limits.target_score and on_new_best, which need a conversion.
template <typename Config>
Settings settings_from(const Config& config) {
    Settings settings;
    settings.run.seed = config.seed;
    settings.run.score_checks = config.score_checks;
    settings.stop.time_limit = config.time_limit;
    settings.stop.stall_time_limit = config.stall_time_limit;
    settings.stop.step_limit = config.step_limit;
    settings.stop.stall_step_limit = config.stall_step_limit;
    if constexpr (std::is_base_of_v<SolverConfigBase<Score>, Config>) {
        settings.stop.target_score = config.target_score;
        settings.run.on_new_best = config.on_new_best;
    }
#ifdef OPTIMARU_EXT_RUN
    if constexpr (detail::HasRunExtension<Config>::value) {
        settings.run.extension = config.extension;
    }
#endif
    if constexpr (detail::HasConstructionPortfolio<Config>::value) {
        settings.construction.portfolio = config.construction_portfolio;
        settings.construction.portfolio_seconds = config.construction_portfolio_seconds;
    }
    if constexpr (detail::HasStartedAt<Config>::value) {
        settings.stop.started_at = config.started_at;
    }
    if constexpr (detail::HasMoveLibraries<Config>::value) {
        settings.custom_moves.libraries = config.move_libraries;
        settings.custom_moves.library_share = config.move_library_share;
    }
    if constexpr (detail::HasSolverConfigBase<Config>::value) {
        settings.construction.start = config.start_index;
        settings.construction.prebuilt = config.construction_prebuilt;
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

// Late acceptance's history length: the caller's (`given`), or `automatic` when that is 0. The
// automatic one may be too long to converge before the limit, so the solve ends on a descent
// (AcceptanceSettings::closing_descent). The caller's may converge at the limit, so it gets none.
inline void set_late_acceptance(AcceptanceSettings& acceptance, std::size_t given,
                                std::size_t automatic) {
    acceptance.history_length = given != 0 ? given : automatic;
    if (given == 0) acceptance.closing_descent = 0.1;
}

// Independent parallel starts of a use case's own single-start solve, for solvers that
// Solver::solve_multistart cannot serve: those that register custom operators, or whose Settings
// capture the problem.
//
// Start i runs solve_one(start_config, candidate, i) on a copy of `problem`, where start_config is
// `config` with seed + i, one start, the run's stop flag and (for i > 0) no on_new_best. solve_one
// always leaves candidate.score set. The best score wins, the lowest start on ties. A single start
// runs on `problem` itself.
//
// Target score and exceptions work as in solve_multistart: a start that reaches config.target_score
// stops the others, and after a failure every thread is joined and the first exception (in start
// order) is rethrown with `problem` left as it was.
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
#ifdef OPTIMARU_EXT_RUN
    // The extension's view of this run (settings.hpp, extension point).
    const ext::RunExtension run_extension = detail::run_extension_of(config);
    ext::StartGroup ext_starts(run_extension, starts);
#endif
    run_worker_threads(starts, *stop, [&](int i) {
        const auto index = static_cast<std::size_t>(i);
        try {
            Config start = config;
            start.parallel_solver_count = 1;
            start.stop_flag = stop;
            start.seed += static_cast<std::uint64_t>(i);
            if constexpr (detail::HasSolverConfigBase<Config>::value) start.start_index = i;
            if (i != 0) start.on_new_best = nullptr;  // only start 0 reports
#ifdef OPTIMARU_EXT_RUN
            ext::RunExtension unread;
            ext::RunExtension* start_extension = &unread;
            if constexpr (detail::HasRunExtension<Config>::value) {
                start_extension = &start.extension;
            }
            ext_starts.enter(*start_extension, i);
#endif
            solve_one(start, candidates[index], i);
#ifdef OPTIMARU_EXT_RUN
            ext_starts.leave(i);
#endif
            if (detail::reached_target(start, candidates[index])) stop->store(true);
        } catch (...) {
#ifdef OPTIMARU_EXT_RUN
            ext_starts.leave(i);
#endif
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
    // Copied, not moved: a caller's reference into the problem's elements (a Python object) must
    // see the solution, as after a single start.
    problem = candidates[best];
}

}  // namespace optimaru

#endif  // OPTIMARU_SOLVER_CONFIG_HPP
