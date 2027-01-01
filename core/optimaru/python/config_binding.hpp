// SPDX-License-Identifier: Apache-2.0
// Part of the optimaru engine; portions derive from Timefold Solver (Apache-2.0). See NOTICE.

#ifndef OPTIMARU_PYTHON_CONFIG_BINDING_HPP
#define OPTIMARU_PYTHON_CONFIG_BINDING_HPP

// What every package's Python SolverConfig binding shares.
//
//   seconds_to_millis(s, "stop.time_limit_seconds")
//       A time limit in seconds: finite, >= 0 and at most kMaxTimeLimitSeconds, else ValueError.
//       0 is valid (construction only).
//
//   bind_config_copy(py::class_<Config>(m, "SolverConfig", ...))
//       __copy__ / __deepcopy__, so that solve(config=cfg, ...) applies its overrides to a copy.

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
#include "optimaru/move/custom/own_moves.hpp"
#include "optimaru/score/score.hpp"
#include "optimaru/solver_config.hpp"

// Extension point: a build may put `optimaru/ext/python_config.hpp` on the include path. Its
// ext::bind_config(cls) binds the build's own settings at the end of bind_solver_config (C++ side
// in optimaru/settings.hpp). This repository has no such header.
#if __has_include("optimaru/ext/python_config.hpp")
#include "optimaru/ext/python_config.hpp"
#define OPTIMARU_EXT_PYTHON_CONFIG 1
#endif

namespace optimaru {
namespace python {

// The largest time limit a SolverConfig accepts, about 31.7 years. A limit in nanoseconds plus the
// clock's own reading must fit an int64; larger values would wrap to a negative budget.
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

// A (hard, soft) amount for an acceptance rule: both finite and >= 0.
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

// `<pkg>._core.AcceptorType`, for a use case whose SolverConfig is built on AcceptanceConfig. Call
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

// The part of SolverConfig that is the same in every use case: __copy__ and __deepcopy__, the
// settings of SharedConfig, target_score where it is the engine's Score, on_new_best, and the
// settings of RuinRecreateConfig and AcceptanceConfig where the Config has them.
//
// A setting is bound under its public path, "<group>.<name>", and an error text names it so.
// optimaru/_config.py makes `config.<group>.<name>` of it (the groups are listed there) and shows a
// group's settings in the order they are bound. A use case binds its own settings the same way on
// the class this returns.
//
// late_acceptance_auto: whether acceptance.late_acceptance_size takes 0, the automatic length.
template <typename Class>
Class& bind_solver_config(Class& cls, bool late_acceptance_auto = true) {
    using Config = typename Class::type;
    bind_config_copy(cls);
    cls.def_property(
            "stop.time_limit_seconds",
            [](const Config& c) { return std::chrono::duration<double>(c.time_limit).count(); },
            [](Config& c, double s) {
                c.time_limit = seconds_to_millis(s, "stop.time_limit_seconds");
            });
    cls.def_property(
            "stop.unimproved_time_limit_seconds",
            [](const Config& c) {
                return std::chrono::duration<double>(c.stall_time_limit).count();
            },
            [](Config& c, double s) {
                c.stall_time_limit = seconds_to_millis(s, "stop.unimproved_time_limit_seconds");
            });
    cls.def_readwrite("stop.step_limit", &Config::step_limit);
    cls.def_readwrite("stop.unimproved_step_limit", &Config::stall_step_limit);
    cls.def_readwrite("run.random_seed", &Config::seed);
    cls.def_property(
            "run.parallel_solver_count", [](const Config& c) { return c.parallel_solver_count; },
            [](Config& c, int count) {
                if (count <= 0) {
                    throw pybind11::value_error("run.parallel_solver_count must be positive");
                }
                c.parallel_solver_count = count;
            });
    cls.def_property(
            "acceptance.late_acceptance_size", [](const Config& c) { return c.history_length; },
            [late_acceptance_auto](Config& c, std::int64_t size) {
                if (late_acceptance_auto ? size < 0 : size <= 0) {
                    throw pybind11::value_error(
                            late_acceptance_auto
                                    ? "acceptance.late_acceptance_size must be >= 0 (0 = auto)"
                                    : "acceptance.late_acceptance_size must be positive");
                }
                c.history_length = static_cast<std::size_t>(size);
            });
    cls.def_property(
            "run.full_assert", [](const Config& c) { return c.score_checks == ScoreChecks::Full; },
            [](Config& c, bool on) { c.score_checks = on ? ScoreChecks::Full : ScoreChecks::Off; });
    // pybind11 takes the GIL around the call, so this is safe from a parallel start's thread. An
    // exception stops the other starts and is rethrown to Python.
    cls.def_readwrite("run.on_new_best", &Config::on_new_best);
    if constexpr (std::is_same_v<decltype(Config::target_score), Score>) {
        // (0, -inf) stops at the first feasible solution.
        cls.def_property(
                "stop.target_score",
                [](const Config& c) {
                    return pybind11::make_tuple(c.target_score.hard, c.target_score.soft);
                },
                [](Config& c, std::pair<std::int64_t, double> limit) {
                    c.target_score = Score{limit.first, limit.second};
                });
    }
    // started_at as nanoseconds on the engine's steady clock (0 = the start of the engine's solve).
    // Internal: set by optimaru/_solve.py stamp_start, so not in the groups.
    cls.def("_started_at_ns", [](const Config& c) -> std::int64_t {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(c.started_at.time_since_epoch())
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
    // The construction portfolio (construct/construction_extension.hpp).
    cls.def_property(
            "construction.portfolio",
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
                            "construction.portfolio must be 'off', 'rotate' or 'best', not " +
                            pybind11::repr(pybind11::str(mode)).cast<std::string>());
                }
            });
    cls.def_property(
            "construction.portfolio_seconds",
            [](const Config& c) { return c.construction_portfolio_seconds; },
            [](Config& c, double s) {
                seconds_to_millis(s, "construction.portfolio_seconds");  // the range check
                c.construction_portfolio_seconds = s;
            });
    cls.def_property(
            "custom_moves.libraries",
            [](const Config& c) {
                std::vector<std::uintptr_t> addresses;
                for (const MoveLibrary* library : c.move_libraries) {
                    addresses.push_back(reinterpret_cast<std::uintptr_t>(library));
                }
                return addresses;
            },
            // Trusts its caller: nothing here can tell whether an address is a library's.
            // optimaru/_config.py shows the libraries instead of their addresses, and passes only
            // what optimaru.moves has loaded.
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
            "custom_moves.library_share", [](const Config& c) { return c.move_library_share; },
            [](Config& c, double share) {
                if (!(share >= 0.0 && share <= 1.0)) {
                    throw pybind11::value_error("custom_moves.library_share must be from 0 to 1");
                }
                c.move_library_share = share;
            });
    cls.def_static("_move_library_build", [] { return OPTIMARU_MOVE_LIBRARY_BUILD; });
    if constexpr (std::is_base_of_v<RuinRecreateConfig, Config>) {
        cls.def_readwrite("perturbation.enabled", &Config::ruin_recreate);
        cls.def_readwrite("perturbation.unimproved_steps",
                          &Config::ruin_recreate_unimproved_step_trigger);
        cls.def_readwrite("perturbation.min_ruin_fraction",
                          &Config::ruin_recreate_min_ruin_fraction);
        cls.def_readwrite("perturbation.max_ruin_fraction",
                          &Config::ruin_recreate_max_ruin_fraction);
        cls.def_readwrite("perturbation.max_ruin_count", &Config::ruin_recreate_max_ruin_count);
        cls.def_readwrite("perturbation.polish_steps", &Config::ruin_recreate_polish_steps);
        cls.def_readwrite("ruin_recreate.operator_decay", &Config::ruin_recreate_operator_decay);
        cls.def_property(
                "ruin_recreate.rewards", [](const Config& c) { return c.ruin_recreate_rewards; },
                [](Config& c, std::vector<double> rewards) {
                    if (rewards.size() != 4) {
                        throw pybind11::value_error(
                                "ruin_recreate.rewards must contain exactly 4 values");
                    }
                    c.ruin_recreate_rewards = std::move(rewards);
                });
        if constexpr (optimaru::detail::HasAsMoveKnobs<Config>::value) {
            cls.def_readwrite("strategies.ruin_recreate_weight",
                              &Config::ruin_recreate_as_move_weight);
            cls.def_readwrite("strategies.ruin_recreate_max_ruin",
                              &Config::ruin_recreate_as_move_max_ruin);
        }
    }
    if constexpr (std::is_base_of_v<AcceptanceConfig, Config>) {
        cls.def_readwrite("acceptance.rule", &Config::rule);
        cls.def_property(
                "acceptance.entity_tabu_size", [](const Config& c) { return c.tabu_tenure; },
                [](Config& c, int size) {
                    if (size < 0)
                        throw pybind11::value_error("acceptance.entity_tabu_size must be >= 0");
                    c.tabu_tenure = size;
                });
        // (0, 0) = automatic: soft = the fraction below x |the start's soft score|.
        cls.def_property(
                "acceptance.simulated_annealing_starting_temperature",
                [](const Config& c) {
                    return pybind11::make_tuple(c.start_temperature.hard, c.start_temperature.soft);
                },
                [](Config& c, std::pair<std::int64_t, double> temperature) {
                    c.start_temperature = detail::non_negative_score(
                            temperature, "acceptance.simulated_annealing_starting_temperature");
                });
        cls.def_property(
                "acceptance.simulated_annealing_temperature_fraction",
                [](const Config& c) { return c.simulated_annealing_temperature_fraction; },
                [](Config& c, double fraction) {
                    if (!(fraction > 0.0) || !std::isfinite(fraction)) {
                        throw pybind11::value_error(
                                "acceptance.simulated_annealing_temperature_fraction must be "
                                "finite and > 0");
                    }
                    c.simulated_annealing_temperature_fraction = fraction;
                });
        // (0, 0) leaves the water level at the start's score.
        cls.def_property(
                "acceptance.great_deluge_water_level_step",
                [](const Config& c) {
                    return pybind11::make_tuple(c.water_level_step.hard, c.water_level_step.soft);
                },
                [](Config& c, std::pair<std::int64_t, double> step) {
                    c.water_level_step = detail::non_negative_score(
                            step, "acceptance.great_deluge_water_level_step");
                });
        cls.def_property(
                "acceptance.step_counting_hill_climbing_size",
                [](const Config& c) { return c.recount_interval; },
                [](Config& c, std::int64_t size) {
                    if (size <= 0) {
                        throw pybind11::value_error(
                                "acceptance.step_counting_hill_climbing_size must be positive");
                    }
                    c.recount_interval = size;
                });
        cls.def_property(
                "acceptance.record_to_record_start_gap",
                [](const Config& c) { return c.record_to_record_start_gap; },
                [](Config& c, double gap) {
                    c.record_to_record_start_gap =
                            detail::non_negative_gap(gap, "acceptance.record_to_record_start_gap");
                });
        cls.def_property(
                "acceptance.record_to_record_end_gap",
                [](const Config& c) { return c.record_to_record_end_gap; },
                [](Config& c, double gap) {
                    c.record_to_record_end_gap =
                            detail::non_negative_gap(gap, "acceptance.record_to_record_end_gap");
                });
    }
#ifdef OPTIMARU_EXT_PYTHON_CONFIG
    ext::bind_config(cls);
#endif
    return cls;
}

template <typename Class>
Class bind_solver_config(Class&& cls, bool late_acceptance_auto = true) {
    bind_solver_config(cls, late_acceptance_auto);
    return std::move(cls);
}

// Binds the switch of each move in Config::own_moves (move/custom/own_moves.hpp) as
// "custom_moves.<kSetting>".
template <typename Class>
Class bind_own_moves(Class&& cls) {
    using Config = typename std::decay_t<Class>::type;
    using Moves = typename decltype(Config::own_moves)::List;
    Moves::for_each([&](auto tag) {
        using Move = typename decltype(tag)::type;
        cls.def_property((std::string("custom_moves.") + Move::kSetting).c_str(),
                         [](const Config& c) { return c.own_moves.template on<Move>(); },
                         [](Config& c, bool on) { c.own_moves.template on<Move>() = on; });
    });
    return std::move(cls);
}

}  // namespace python
}  // namespace optimaru

#endif  // OPTIMARU_PYTHON_CONFIG_BINDING_HPP
