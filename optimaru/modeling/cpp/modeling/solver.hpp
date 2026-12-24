// Solving and scoring a Python model on the engine. The model arrives as a
// ModelSpec (bindings.cpp reads it off the Python Model), and every entry
// point builds the engine objects of its shape afresh:
//
//   solve()   the engine's Solver on the model's DecomposedObjective: without
//             the GIL, and with as many starts as asked for, when every
//             constraint has a native copy; else single start, holding the GIL
//   score()   one full scoring of a given solution
//   costs()   the per-constraint breakdown of a given solution
#ifndef MODELING_SOLVER_HPP
#define MODELING_SOLVER_HPP

#include <pybind11/pybind11.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "modeling/constraints.hpp"
#include "modeling/cost_function.hpp"
#include "modeling/model.hpp"
#include "modeling/risk.hpp"
#include "optimaru/construct/construction.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solution/neighborhoods.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/solver_config.hpp"

namespace modeling {

namespace py = pybind11;

struct ConstraintSpec {
    CostFunction fn;
    double weight = 1.0;
    bool global = false;     // fn(solution) instead of fn(unit, members)
    bool scenarios = false;  // evaluated per scenario, aggregated by `risk`
    Risk risk;
};

struct ModelSpec {
    bool lists = false;  // the shape: lists, or an assignment
    int units = 0;       // values (assignment) or lists
    int items = 0;       // entities (assignment) or elements (lists)
    bool allow_unassigned = false;
    double unassigned_weight = 1.0;
    optimaru::Level unassigned_level = optimaru::Level::Medium;
    std::vector<double> unassigned_penalties;  // per item
    std::vector<ConstraintSpec> constraints;
    std::optional<CostFunction> distance;  // fn(a, b) between items
};

// The engine settings of a Python model: SolverConfigBase, RuinRecreateConfig
// and AcceptanceConfig as every use case has them, the move mix of both
// shapes, the descent and iterated local search strategies, and nearby
// selection (when the model has a distance).
struct Config : optimaru::SolverConfigBase<optimaru::Score>,
                optimaru::RuinRecreateConfig,
                optimaru::AcceptanceConfig {
    // assignment
    double change_weight = 0.75;
    double swap_weight = 0.25;
    // lists
    double relocate_weight = 0.5;
    double list_swap_weight = 0.3;
    double two_opt_weight = 0.2;
    double or_opt_weight = 0.0;
    double tail_swap_weight = 0.0;
    // strategies
    double descent_weight = 0.0;
    double iterated_local_search_weight = 0.0;
    // A draw of the iterated local search previews up to this many moves; the
    // engine's 5,000,000 would keep one draw busy for a minute on Python costs.
    std::int64_t iterated_local_search_max_evaluations = 20000;
    double ruin_recreate_as_move_weight = 0.0;
    int ruin_recreate_as_move_max_ruin = 12;
    // nearby selection, used when the model has a distance
    int nearby_size = 20;
    double nearby_probability = 0.8;
};

struct LevelScore {
    std::int64_t hard;
    double medium;
    double soft;
};

template <typename Solution>
using Objective = optimaru::DecomposedObjective<Solution>;

template <typename Solution>
std::unique_ptr<Objective<Solution>> make_objective(const ModelSpec& spec,
                                                    const Solution& solution) {
    auto objective = std::make_unique<Objective<Solution>>();
    const int excluded = excluded_unit(solution);
    // With "none" or the pool (the last unit), the functions are kept off it.
    std::vector<int> scope;
    if (excluded >= 0) {
        for (int u = 0; u < spec.units; ++u) scope.push_back(u);
    }
    for (const ConstraintSpec& c : spec.constraints) {
        if (c.scenarios && c.global) {
            objective->add(
                    std::make_unique<ScenarioGlobalConstraint<Solution>>(c.fn, c.weight, c.risk));
        } else if (c.scenarios) {
            objective->add(
                    std::make_unique<ScenarioUnitConstraint<Solution>>(c.fn, c.weight, c.risk));
        } else if (c.global) {
            objective->add(std::make_unique<FunctionGlobalConstraint<Solution>>(c.fn, c.weight));
        } else {
            objective->add(
                    std::make_unique<FunctionUnitConstraint<Solution>>(c.fn, c.weight, scope));
        }
    }
    if (excluded >= 0) {
        objective->add(std::make_unique<UnassignedConstraint<Solution>>(
                spec.unassigned_weight, spec.unassigned_level, excluded,
                spec.unassigned_penalties));
    }
    return objective;
}

template <typename Solution>
LevelScore level_score(const Objective<Solution>& objective) {
    const auto levels = objective.level_scores();
    return {static_cast<std::int64_t>(levels.hard), levels.medium, levels.soft};
}

// Ctrl-C ends a solve: Python runs a signal's handler only on its main thread,
// between bytecodes, and a solve spends its time in C++. So the thread that
// called solve() asks for a pending signal this often, and raises it.
inline constexpr std::chrono::milliseconds kSignalInterval{50};

inline void raise_signal() {
    const py::gil_scoped_acquire gil;
    if (PyErr_CheckSignals() != 0) throw py::error_already_set();
}

// The search of a single start is on the thread that called solve(), so it asks
// for a signal itself: between steps, and between placements of the construction.
class SignalCheck final : public optimaru::StopCriterion {
public:
    bool reached(const optimaru::StopState& state) override {
        look(state.now);
        return false;
    }
    void look(optimaru::StopClock::time_point now) {
        if (now < next_) return;
        next_ = now + kSignalInterval;
        raise_signal();
    }

private:
    optimaru::StopClock::time_point next_{};
};

template <typename Solution>
void check_signals(optimaru::Solver<Solution>& solver) {
    solver.add_stop_criterion([] { return std::make_unique<SignalCheck>(); });
    solver.set_construction([](optimaru::Editor<Solution>& editor,
                               optimaru::ConstructionSettings settings, std::uint64_t /*seed*/) {
        settings.stop_requested = [signals = SignalCheck(),
                                   stop = settings.stop_requested]() mutable {
            signals.look(optimaru::StopClock::now());
            return stop && stop();
        };
        optimaru::Construction<Solution>::run(editor, settings);
    });
}

// The distance from its Python function: asked here, once per pair, since the
// starts may run without the GIL. What they get in its place is where an item
// stands among the `size` nearest of another (behind them when it is none of
// them), from which the engine makes the same nearby lists.
inline std::function<double(int, int)> nearest_ranks(const CostFunction& distance, int items,
                                                     int size) {
    const auto nearest = std::make_shared<optimaru::Neighborhoods>();
    nearest->build(items, size, [&distance](int a, int b) { return distance.between(a, b); });
    return [nearest](int a, int b) {
        const std::vector<int>& near = nearest->of(a);
        return static_cast<double>(std::find(near.begin(), near.end(), b) - near.begin());
    };
}

template <typename Solution>
optimaru::Settings settings_of(const Config& config, const ModelSpec& spec,
                               const Solution& solution) {
    optimaru::Settings settings = optimaru::settings_from(config);
    settings.acceptance.history_length = config.history_length != 0 ? config.history_length : 400;
    settings.moves.change_weight = config.change_weight;
    settings.moves.swap_weight = config.swap_weight;
    settings.moves.relocate_weight = config.relocate_weight;
    settings.moves.list_swap_weight = config.list_swap_weight;
    settings.moves.two_opt_weight = config.two_opt_weight;
    settings.moves.or_opt_weight = config.or_opt_weight;
    settings.moves.tail_swap_weight = config.tail_swap_weight;
    settings.strategies.descent_weight = config.descent_weight;
    settings.strategies.iterated_local_search_weight = config.iterated_local_search_weight;
    settings.strategies.iterated_local_search_max_evaluations =
            config.iterated_local_search_max_evaluations;
    if constexpr (std::is_same_v<Solution, ListSolution>) settings.unassigned_list = solution.pool;
    if (spec.distance && config.nearby_probability > 0.0 && config.nearby_size > 0) {
        // n * (n - 1) calls, of a native distance by every start.
        if (spec.distance->is_native()) {
            settings.selection.nearby.distance = [&distance = *spec.distance](int a, int b) {
                return distance.between(a, b);
            };
        } else {
            settings.selection.nearby.distance =
                    nearest_ranks(*spec.distance, spec.items, config.nearby_size);
        }
        settings.selection.nearby.size = config.nearby_size;
        settings.selection.nearby.probability = config.nearby_probability;
    }
    return settings;
}

template <typename Solution>
LevelScore score(const ModelSpec& spec, Solution& solution) {
    auto objective = make_objective(spec, solution);
    objective->rebuild(solution);
    return level_score(*objective);
}

// The constraints that have only their Python function, by name: "a, b".
inline std::string python_constraints(const ModelSpec& spec) {
    std::string names;
    for (const ConstraintSpec& c : spec.constraints) {
        if (!c.fn.is_native()) names += (names.empty() ? "" : ", ") + c.fn.name;
    }
    return names;
}

template <typename Solution>
LevelScore solve(const ModelSpec& spec, const Config& config, Solution& solution,
                 const py::object& on_new_best) {
    optimaru::check_config(config);
    const std::string python = python_constraints(spec);
    const bool several = config.parallel_solver_count > 1;
    if (several && !python.empty()) {
        throw std::invalid_argument(
                "parallel_solver_count must be 1: these constraints are Python functions, which "
                "run one at a time, so the model is solved single-start: " +
                python);
    }
    optimaru::Settings settings = settings_of(config, spec, solution);
    settings.run.parallel_starts = config.parallel_solver_count;
    const Objective<Solution>* first = nullptr;  // of start 0, the one that reports
    if (!on_new_best.is_none()) {
        // The objective is on the new best when the engine reports it, so
        // its three levels are the new best's.
        settings.run.on_new_best = [&first, &on_new_best](std::int64_t step,
                                                          const optimaru::Score&) {
            const LevelScore score = level_score(*first);
            const py::gil_scoped_acquire gil;
            on_new_best(step, py::make_tuple(score.hard, score.medium, score.soft));
        };
    } else {
        settings.run.on_new_best = nullptr;
    }
    optimaru::Solver<Solution> solver(std::move(settings));
    const auto search = [&] {
        solver.solve_multistart(solution, [&] {
            auto objective = make_objective(spec, solution);
            if (first == nullptr) first = objective.get();
            return objective;
        });
    };
    {
        std::optional<py::gil_scoped_release> released;
        if (python.empty()) released.emplace();
        if (!several) {
            check_signals(solver);
            search();
        } else {
            std::future<void> starts = std::async(std::launch::async, search);
            try {
                while (starts.wait_for(kSignalInterval) != std::future_status::ready) {
                    raise_signal();
                }
            } catch (...) {
                solver.request_stop();  // ~future waits for the starts
                throw;
            }
            starts.get();
        }
    }
    return score(spec, solution);  // one full scoring of the best
}

// Per constraint, in the model's order (the unassigned penalty last): its
// level and weight, its raw costs (one per unit for a unit constraint, one
// for a global or a scenario constraint) and its weighted total
// (positive = penalty, in units of its level).
template <typename Solution>
py::list costs(const ModelSpec& spec, Solution& solution) {
    auto objective = make_objective(spec, solution);
    objective->rebuild(solution);
    const auto totals = objective->constraint_totals();
    const auto raw = objective->constraint_costs();
    py::list out;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        py::dict entry;
        entry["name"] = raw[i].name;
        entry["level"] = optimaru::level_name(raw[i].level);
        entry["weight"] = raw[i].weight;
        // The declared scope: a scenario constraint of unit scope is kept as an
        // engine global (its risk is over the whole solution) but is a unit one.
        bool global = false;
        for (const ConstraintSpec& c : spec.constraints) {
            if (c.fn.name == raw[i].name) global = c.global;
        }
        entry["global"] = global;
        std::vector<double> units = raw[i].unit_costs;
        const int excluded = excluded_unit(solution);
        if (!raw[i].is_global && excluded >= 0) {
            // "none" / the pool is the last unit: only the unassigned penalty costs there.
            const bool unassigned = raw[i].name == "unassigned";
            units = unassigned ? std::vector<double>{units[static_cast<std::size_t>(excluded)]}
                               : std::vector<double>(units.begin(), units.begin() + spec.units);
        }
        entry["costs"] = units;
        entry["total"] = totals[i].cost;
        out.append(entry);
    }
    return out;
}

}  // namespace modeling

#endif  // MODELING_SOLVER_HPP
