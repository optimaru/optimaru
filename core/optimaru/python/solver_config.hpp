// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_SOLVER_CONFIG_HPP
#define OPTIMARU_PYTHON_SOLVER_CONFIG_HPP

// Shared rules for every package's Python SolverConfig binding.
//
//   seconds_to_millis(s, "spent_limit_seconds")
//       A time limit in seconds (spent_limit_seconds,
//       unimproved_spent_limit_seconds, ...) must be finite and >= 0, and at
//       most kMaxTimeLimitSeconds (1e9 s, about 31.7 years), else
//       ValueError. NaN, inf and huge finite limits would take
//       duration_cast or the clock arithmetic out of range (undefined
//       behaviour; inf, 1e16 or sys.maxsize would read back as a negative or
//       zero budget, so the solve would stop after construction). 0 is a
//       valid limit (construction only).
//
//   bind_config_copy(py::class_<Config>(m, "SolverConfig", ...))
//       SolverConfig.__copy__ / __deepcopy__ (the C++ copy, on_new_best
//       included), so a package's solve(config=cfg, ...) can apply its
//       keyword overrides to a copy and leave the caller's config alone.

#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "optimaru/move/custom/move_library.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solver_config.hpp"

// Extension point: a build may put `optimaru/ext/python_config.hpp` on the
// include path. Its ext::bind_config(cls) binds the build's own settings at the
// end of bind_solver_config, for a Config that carries the build's run settings (see
// optimaru/settings.hpp for the C++ side, and
// `_optimaru_fields` in optimaru/_config.py for their groups). This repository
// has no such header.
#if __has_include("optimaru/ext/python_config.hpp")
#include "optimaru/ext/python_config.hpp"
#define OPTIMARU_EXT_PYTHON_CONFIG 1
#endif

namespace optimaru {
namespace python {

// The largest time limit a SolverConfig accepts. The engine compares a limit
// with steady_clock durations (nanoseconds on the usual platforms) and some
// packages add it to steady_clock::now() for a deadline, so the limit in
// nanoseconds plus the clock's own reading (time since boot) must fit an
// int64 (2^63 ns is about 292 years). 1e9 s leaves over 250 years of headroom
// and is still far beyond any real budget.
inline constexpr double kMaxTimeLimitSeconds = 1e9;

inline std::chrono::milliseconds seconds_to_millis(double seconds, const char* name) {
    const auto shown = [seconds] {
        return pybind11::repr(pybind11::float_(seconds)).cast<std::string>();
    };
    if (!std::isfinite(seconds) || seconds < 0.0) {
        throw pybind11::value_error(std::string(name) + " must be finite and >= 0, not " + shown());
    }
    if (seconds > kMaxTimeLimitSeconds) {
        throw pybind11::value_error(std::string(name) +
                                    " must be at most 1e9 seconds (about 31.7 years), not " +
                                    shown());
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::duration<double>(seconds));
}

template <typename Class>
Class& bind_config_copy(Class& cls) {
    using Config = typename Class::type;
    cls.def("__copy__", [](const Config& config) { return Config(config); });
    cls.def(
            "__deepcopy__",
            [](const Config& config, const pybind11::dict&) { return Config(config); },
            pybind11::arg("memo"));
    return cls;
}

template <typename Class>
Class bind_config_copy(Class&& cls) {
    bind_config_copy(cls);
    return std::move(cls);
}

namespace detail {

template <typename Config, typename = void>
struct HasRuinRecreateRewards : std::false_type {};
template <typename Config>
struct HasRuinRecreateRewards<Config,
                              std::void_t<decltype(std::declval<Config&>().ruin_recreate_rewards)>>
    : std::true_type {};

// A (hard, soft) amount an acceptance rule works with (a temperature, a water
// level step): both finite and >= 0.
inline Score non_negative_score(const std::pair<std::int64_t, double>& value, const char* name) {
    if (value.first < 0 || !(value.second >= 0.0) || !std::isfinite(value.second)) {
        throw pybind11::value_error(std::string(name) + " must be finite and >= 0");
    }
    return Score{value.first, value.second};
}

inline double non_negative_gap(double gap, const char* name) {
    if (!(gap >= 0.0) || !std::isfinite(gap)) {
        throw pybind11::value_error(std::string(name) + " must be finite and >= 0");
    }
    return gap;
}

}  // namespace detail

// `<pkg>._core.AcceptorType`: the engine's acceptance rules, for a use case
// whose SolverConfig is built on AcceptanceConfig (its `acceptor_type`). Call
// it before bind_solver_config.
inline void bind_acceptor_type(pybind11::module_& m) {
    pybind11::enum_<AcceptanceRule>(m, "AcceptorType", pybind11::module_local())
            .value("HILL_CLIMBING", AcceptanceRule::HillClimbing)
            .value("LATE_ACCEPTANCE", AcceptanceRule::LateAcceptance)
            .value("ENTITY_TABU", AcceptanceRule::EntityTabu)
            .value("SIMULATED_ANNEALING", AcceptanceRule::SimulatedAnnealing)
            .value("GREAT_DELUGE", AcceptanceRule::GreatDeluge)
            .value("STEP_COUNTING_HILL_CLIMBING", AcceptanceRule::StepCountingHillClimbing)
            .value("RECORD_TO_RECORD_TRAVEL", AcceptanceRule::RecordToRecordTravel);
}

// The part of SolverConfig that is the same in every use case, bound once so
// the names, the range checks and their messages cannot drift apart:
//
//   __copy__ / __deepcopy__          bind_config_copy
//   spent_limit_seconds              Config::time_limit         (seconds_to_millis)
//   unimproved_spent_limit_seconds   Config::stall_time_limit   (seconds_to_millis)
//   step_count_limit                 Config::step_limit         (0 = no limit)
//   unimproved_step_count_limit      Config::stall_step_limit   (0 = no limit)
//   random_seed                      Config::seed
//   parallel_solver_count            > 0
//   late_acceptance_size             Config::history_length, >= 0 with 0 = auto;
//                                    > 0 when `late_acceptance_auto` is false
//                                    (a use case without an automatic size)
//   full_assert                      Config::score_checks == ScoreChecks::Full
//   ruin_recreate_rewards            exactly 4 values (only where the Config has it)
//
// and, for a Config built on the bases of optimaru/solver_config.hpp:
//
//   on_new_best                      SolverConfigBase
//   _started_at_ns, _set_started_at_ns,
//   _clock_ns                        SolverConfigBase::started_at (internal,
//                                    optimaru/_solve.py stamp_start)
//   construction_portfolio           "off", "rotate" or "best"
//   construction_portfolio_seconds   finite and >= 0 (0 = automatic)
//                                    (both on SolverConfigBase, or where the
//                                    Config declares them)
//   move_libraries                   the addresses of the caller's move
//                                    libraries, read without a further look
//                                    (internal: optimaru/_config.py puts the
//                                    objects of optimaru.moves in their place)
//   move_library_share               0 to 1
//   _move_library_build              what a library must be built as
//                                    (internal, optimaru/moves.py)
//                                    (the three on SolverConfigBase, or where
//                                    the Config declares the two settings)
//   best_score_limit                 SolverConfigBase<Score>::target_score as
//                                    (hard, soft); a use case with a Score of
//                                    its own binds it in that Score's shape
//   ruin_recreate, ruin_recreate_*   RuinRecreateConfig, and the two
//                                    ruin_recreate_as_move_* knobs where the
//                                    Config has them
//   acceptor_type and the rules'     AcceptanceConfig (bind_acceptor_type
//   parameters                       binds the enum, see there)
//
// A use case binds its own fields (move weights, nearby settings, ...) on
// the class this returns.
template <typename Class>
Class& bind_solver_config(Class& cls, bool late_acceptance_auto = true) {
    using Config = typename Class::type;
    bind_config_copy(cls);
    cls.def_property(
            "spent_limit_seconds",
            [](const Config& c) { return std::chrono::duration<double>(c.time_limit).count(); },
            [](Config& c, double s) {
                c.time_limit = seconds_to_millis(s, "spent_limit_seconds");
            });
    cls.def_property(
            "unimproved_spent_limit_seconds",
            [](const Config& c) {
                return std::chrono::duration<double>(c.stall_time_limit).count();
            },
            [](Config& c, double s) {
                c.stall_time_limit = seconds_to_millis(s, "unimproved_spent_limit_seconds");
            });
    cls.def_readwrite("step_count_limit", &Config::step_limit);
    cls.def_readwrite("unimproved_step_count_limit", &Config::stall_step_limit);
    cls.def_readwrite("random_seed", &Config::seed);
    cls.def_property(
            "parallel_solver_count", [](const Config& c) { return c.parallel_solver_count; },
            [](Config& c, int count) {
                if (count <= 0) {
                    throw pybind11::value_error("parallel_solver_count must be positive");
                }
                c.parallel_solver_count = count;
            });
    cls.def_property(
            "late_acceptance_size", [](const Config& c) { return c.history_length; },
            [late_acceptance_auto](Config& c, std::int64_t size) {
                if (late_acceptance_auto ? size < 0 : size <= 0) {
                    throw pybind11::value_error(
                            late_acceptance_auto ? "late_acceptance_size must be >= 0 (0 = auto)"
                                                 : "late_acceptance_size must be positive");
                }
                c.history_length = static_cast<std::size_t>(size);
            });
    cls.def_property(
            "full_assert", [](const Config& c) { return c.score_checks == ScoreChecks::Full; },
            [](Config& c, bool on) { c.score_checks = on ? ScoreChecks::Full : ScoreChecks::Off; });
    if constexpr (detail::HasRuinRecreateRewards<Config>::value) {
        cls.def_property(
                "ruin_recreate_rewards", [](const Config& c) { return c.ruin_recreate_rewards; },
                [](Config& c, std::vector<double> rewards) {
                    if (rewards.size() != 4) {
                        throw pybind11::value_error(
                                "ruin_recreate_rewards must contain exactly 4 values");
                    }
                    c.ruin_recreate_rewards = std::move(rewards);
                });
    }
    if constexpr (optimaru::detail::HasSolverConfigBase<Config>::value) {
        // pybind11's std::function caster re-acquires the GIL around the call,
        // so the callback is safe from a parallel start's thread too. An
        // exception it raises there is caught on that thread, stops the other
        // starts and is rethrown to Python by the pool that runs them
        // (solve_parallel_starts or the engine's solve_multistart).
        cls.def_readwrite("on_new_best", &Config::on_new_best);
        if constexpr (std::is_base_of_v<SolverConfigBase<Score>, Config>) {
            // (0, -inf) stops at the first feasible solution.
            cls.def_property(
                    "best_score_limit",
                    [](const Config& c) {
                        return pybind11::make_tuple(c.target_score.hard, c.target_score.soft);
                    },
                    [](Config& c, std::pair<std::int64_t, double> limit) {
                        c.target_score = Score{limit.first, limit.second};
                    });
        }
    }
    if constexpr (optimaru::detail::HasStartedAt<Config>::value) {
        // When the time limit starts counting (SolverConfigBase::started_at),
        // as nanoseconds on the engine's steady clock (0 = the start of the
        // engine's solve). Internal: optimaru/_solve.py sets it to the moment
        // solve() or solve_request() was called (stamp_start), reading the
        // clock with _clock_ns. Not a setting, so not in the groups.
        cls.def("_started_at_ns", [](const Config& c) -> std::int64_t {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(
                           c.started_at.time_since_epoch())
                    .count();
        });
        cls.def("_set_started_at_ns", [](Config& c, std::int64_t ns) {
            c.started_at = std::chrono::steady_clock::time_point(
                    std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                            std::chrono::nanoseconds(ns)));
        });
        cls.def_static("_clock_ns", []() -> std::int64_t {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(
                           std::chrono::steady_clock::now().time_since_epoch())
                    .count();
        });
    }
    if constexpr (optimaru::detail::HasConstructionPortfolio<Config>::value) {
        // The construction portfolio (construct/construction_extension.hpp).
        cls.def_property(
                "construction_portfolio",
                [](const Config& c) {
                    switch (c.construction_portfolio) {
                        case ConstructionPortfolioMode::Rotate:
                            return std::string("rotate");
                        case ConstructionPortfolioMode::Best:
                            return std::string("best");
                        case ConstructionPortfolioMode::Off:
                        default:
                            return std::string("off");
                    }
                },
                [](Config& c, const std::string& mode) {
                    if (mode == "off") {
                        c.construction_portfolio = ConstructionPortfolioMode::Off;
                    } else if (mode == "rotate") {
                        c.construction_portfolio = ConstructionPortfolioMode::Rotate;
                    } else if (mode == "best") {
                        c.construction_portfolio = ConstructionPortfolioMode::Best;
                    } else {
                        throw pybind11::value_error(
                                "construction_portfolio must be 'off', 'rotate' or 'best', not " +
                                pybind11::repr(pybind11::str(mode)).cast<std::string>());
                    }
                });
        cls.def_property(
                "construction_portfolio_seconds",
                [](const Config& c) { return c.construction_portfolio_seconds; },
                [](Config& c, double s) {
                    seconds_to_millis(s, "construction_portfolio_seconds");  // the range check
                    c.construction_portfolio_seconds = s;
                });
    }
    if constexpr (optimaru::detail::HasMoveLibraries<Config>::value) {
        cls.def_property(
                "move_libraries",
                [](const Config& c) {
                    std::vector<std::uintptr_t> addresses;
                    for (const MoveLibrary* library : c.move_libraries) {
                        addresses.push_back(reinterpret_cast<std::uintptr_t>(library));
                    }
                    return addresses;
                },
                // Trusts its caller: nothing tells here whether an address is a library's. So
                // optimaru/_config.py takes this name off the class, and gives it only what
                // optimaru.moves has loaded.
                [](Config& c, const std::vector<std::uintptr_t>& addresses) {
                    std::vector<const MoveLibrary*> libraries;
                    for (std::uintptr_t address : addresses) {
                        const auto* library = reinterpret_cast<const MoveLibrary*>(address);
                        check_move_library_build(library);
                        libraries.push_back(library);
                    }
                    c.move_libraries = std::move(libraries);
                });
        cls.def_property(
                "move_library_share", [](const Config& c) { return c.move_library_share; },
                [](Config& c, double share) {
                    if (!(share >= 0.0 && share <= 1.0)) {
                        throw pybind11::value_error("move_library_share must be from 0 to 1");
                    }
                    c.move_library_share = share;
                });
        cls.def_static("_move_library_build", [] { return OPTIMARU_MOVE_LIBRARY_BUILD; });
    }
    if constexpr (std::is_base_of_v<RuinRecreateConfig, Config>) {
        cls.def_readwrite("ruin_recreate", &Config::ruin_recreate);
        cls.def_readwrite("ruin_recreate_unimproved_step_trigger",
                          &Config::ruin_recreate_unimproved_step_trigger);
        cls.def_readwrite("ruin_recreate_min_ruin_fraction",
                          &Config::ruin_recreate_min_ruin_fraction);
        cls.def_readwrite("ruin_recreate_max_ruin_fraction",
                          &Config::ruin_recreate_max_ruin_fraction);
        cls.def_readwrite("ruin_recreate_max_ruin_count", &Config::ruin_recreate_max_ruin_count);
        cls.def_readwrite("ruin_recreate_operator_decay", &Config::ruin_recreate_operator_decay);
        cls.def_readwrite("ruin_recreate_polish_steps", &Config::ruin_recreate_polish_steps);
        if constexpr (optimaru::detail::HasAsMoveKnobs<Config>::value) {
            cls.def_readwrite("ruin_recreate_as_move_weight",
                              &Config::ruin_recreate_as_move_weight);
            cls.def_readwrite("ruin_recreate_as_move_max_ruin",
                              &Config::ruin_recreate_as_move_max_ruin);
        }
    }
    if constexpr (std::is_base_of_v<AcceptanceConfig, Config>) {
        cls.def_readwrite("acceptor_type", &Config::rule);
        cls.def_property(
                "entity_tabu_size", [](const Config& c) { return c.tabu_tenure; },
                [](Config& c, int size) {
                    if (size < 0) throw pybind11::value_error("entity_tabu_size must be >= 0");
                    c.tabu_tenure = size;
                });
        // (0, 0) = automatic: soft = the fraction below x |the start's soft score|.
        cls.def_property(
                "simulated_annealing_starting_temperature",
                [](const Config& c) {
                    return pybind11::make_tuple(c.start_temperature.hard, c.start_temperature.soft);
                },
                [](Config& c, std::pair<std::int64_t, double> temperature) {
                    c.start_temperature = detail::non_negative_score(
                            temperature, "simulated_annealing_starting_temperature");
                });
        cls.def_property(
                "simulated_annealing_temperature_fraction",
                [](const Config& c) { return c.simulated_annealing_temperature_fraction; },
                [](Config& c, double fraction) {
                    if (!(fraction > 0.0) || !std::isfinite(fraction)) {
                        throw pybind11::value_error(
                                "simulated_annealing_temperature_fraction must be finite and > 0");
                    }
                    c.simulated_annealing_temperature_fraction = fraction;
                });
        // (0, 0) leaves the water level at the start's score.
        cls.def_property(
                "great_deluge_water_level_step",
                [](const Config& c) {
                    return pybind11::make_tuple(c.water_level_step.hard, c.water_level_step.soft);
                },
                [](Config& c, std::pair<std::int64_t, double> step) {
                    c.water_level_step =
                            detail::non_negative_score(step, "great_deluge_water_level_step");
                });
        cls.def_property(
                "step_counting_hill_climbing_size",
                [](const Config& c) { return c.recount_interval; },
                [](Config& c, std::int64_t size) {
                    if (size <= 0) {
                        throw pybind11::value_error(
                                "step_counting_hill_climbing_size must be positive");
                    }
                    c.recount_interval = size;
                });
        cls.def_property(
                "record_to_record_start_gap",
                [](const Config& c) { return c.record_to_record_start_gap; },
                [](Config& c, double gap) {
                    c.record_to_record_start_gap =
                            detail::non_negative_gap(gap, "record_to_record_start_gap");
                });
        cls.def_property(
                "record_to_record_end_gap",
                [](const Config& c) { return c.record_to_record_end_gap; },
                [](Config& c, double gap) {
                    c.record_to_record_end_gap =
                            detail::non_negative_gap(gap, "record_to_record_end_gap");
                });
    }
#ifdef OPTIMARU_EXT_PYTHON_CONFIG
    if constexpr (optimaru::detail::HasRunExtension<Config>::value) {
        ext::bind_config(cls);  // only a Config that carries a RunExtension
    }
#endif
    return cls;
}

template <typename Class>
Class bind_solver_config(Class&& cls, bool late_acceptance_auto = true) {
    bind_solver_config(cls, late_acceptance_auto);
    return std::move(cls);
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_SOLVER_CONFIG_HPP
