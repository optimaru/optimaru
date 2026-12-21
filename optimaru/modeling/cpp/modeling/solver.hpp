// Solving and scoring a Python model on the engine. The model arrives as a
// ModelSpec (bindings.cpp reads it off the Python Model), and every entry
// point builds the engine objects of its shape afresh:
//
//   solve()   the engine's Solver on the model's DecomposedObjective, single
//             start, on the calling thread (the callables need the GIL)
//   score()   one full scoring of a given solution
//   costs()   the per-constraint breakdown of a given solution
#ifndef MODELING_SOLVER_HPP
#define MODELING_SOLVER_HPP

#include <pybind11/pybind11.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "modeling/constraints.hpp"
#include "modeling/model.hpp"
#include "modeling/risk.hpp"
#include "optimaru/score/calculation/decomposed_objective.hpp"
#include "optimaru/solver.hpp"
#include "optimaru/solver_config.hpp"

namespace modeling {

namespace py = pybind11;

struct ConstraintSpec {
    std::string name;
    py::object fn;
    optimaru::Level level = optimaru::Level::Soft;
    double weight = 1.0;
    bool global = false;     // fn(solution) instead of fn(unit, members)
    bool scenarios = false;  // evaluated per scenario, aggregated by `risk`
    bool batch = false;      // one call returns every scenario's cost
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
    py::list scenarios;
    py::object distance;  // fn(a, b) between items, or None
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
    // With "none" or the pool (the last unit), the callables are kept off it.
    std::vector<int> scope;
    if (excluded >= 0) {
        for (int u = 0; u < spec.units; ++u) scope.push_back(u);
    }
    for (const ConstraintSpec& c : spec.constraints) {
        if (c.scenarios && c.global) {
            objective->add(std::make_unique<ScenarioGlobalConstraint<Solution>>(
                    c.name, c.weight, c.level, c.fn, c.batch, c.risk, spec.scenarios));
        } else if (c.scenarios) {
            objective->add(std::make_unique<ScenarioUnitConstraint<Solution>>(
                    c.name, c.weight, c.level, c.fn, c.batch, c.risk, spec.scenarios));
        } else if (c.global) {
            objective->add(std::make_unique<PyGlobalConstraint<Solution>>(c.name, c.weight, c.level,
                                                                          c.fn));
        } else {
            objective->add(std::make_unique<PyUnitConstraint<Solution>>(c.name, c.weight, c.level,
                                                                        c.fn, scope));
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

// Ctrl-C ends a solve: Python's signal handlers run only between bytecodes,
// and a solve spends most of its time in C++, so the search asks every few
// hundred steps whether one is pending, and raises it.
class InterruptCheck final : public optimaru::StopCriterion {
public:
    bool reached(const optimaru::StopState& /*state*/) override {
        if (++steps_ % 256 == 0 && PyErr_CheckSignals() != 0) throw py::error_already_set();
        return false;
    }

private:
    std::int64_t steps_ = 0;
};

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
    if (!spec.distance.is_none() && config.nearby_probability > 0.0 && config.nearby_size > 0) {
        // Built once, on this thread, before the search: n * (n - 1) calls.
        const py::object distance = spec.distance;
        const std::string name = "distance";
        settings.selection.nearby.distance = [distance, name](int a, int b) {
            return checked_cost(distance(a, b), name, optimaru::Level::Soft);
        };
        settings.selection.nearby.size = config.nearby_size;
        settings.selection.nearby.probability = config.nearby_probability;
    }
    return settings;
}

template <typename Solution>
LevelScore solve(const ModelSpec& spec, const Config& config, Solution& solution,
                 const py::object& on_new_best) {
    optimaru::check_config(config);
    if (config.parallel_solver_count != 1) {
        throw std::invalid_argument(
                "a Python model is solved single-start: its constraints are Python callables, "
                "which run one at a time (parallel_solver_count must be 1)");
    }
    optimaru::Settings settings = settings_of(config, spec, solution);
    auto objective = make_objective(spec, solution);
    Objective<Solution>* tracked = objective.get();
    if (!on_new_best.is_none()) {
        // The objective is on the new best when the engine reports it, so
        // its three levels are the new best's.
        settings.run.on_new_best = [tracked, on_new_best](std::int64_t step,
                                                          const optimaru::Score&) {
            const LevelScore score = level_score(*tracked);
            on_new_best(step, py::make_tuple(score.hard, score.medium, score.soft));
        };
    } else {
        settings.run.on_new_best = nullptr;
    }
    optimaru::Solver<Solution> solver(std::move(settings));
    solver.add_stop_criterion([] { return std::make_unique<InterruptCheck>(); });
    solver.solve(solution, *objective);
    objective->rebuild(solution);  // the reported score: one full scoring of the best
    return level_score(*objective);
}

template <typename Solution>
LevelScore score(const ModelSpec& spec, Solution& solution) {
    auto objective = make_objective(spec, solution);
    objective->rebuild(solution);
    return level_score(*objective);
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
            if (c.name == raw[i].name) global = c.global;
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
