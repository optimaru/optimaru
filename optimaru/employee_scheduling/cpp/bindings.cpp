// pybind11 bindings of the employee-scheduling solver.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::set / std::string conversions

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "es/constraints.hpp"
#include "es/model/domain.hpp"
#include "es/score/calculation/score_calculator.hpp"
#include "es/solver.hpp"
#include "optimaru/python/config_binding.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// Constraints a build scores beyond the factory below: es::ext::build(name, params, unit, global)
// builds one by its Python name and returns true, or returns false. The header exists only in
// builds that add them.
#if __has_include("es/ext/constraints.hpp")
#include "es/ext/constraints.hpp"
#define ES_CONSTRAINT_EXTENSION 1
#endif

namespace py = pybind11;
using namespace es;

namespace {

namespace opy = optimaru::python;

// The domain parameters of a pick, as a component's from(params) reads them
// (es/score/constraint/common.hpp). A missing key or None gives the fallback.
struct PickParams {
    const py::dict& values;

    template <typename T>
    T get(const char* key, T fallback) const {
        if (!values.contains(key)) return fallback;
        py::object value = values[key];
        return value.is_none() ? fallback : value.cast<T>();
    }
};

// What the factory built: a unit constraint or a global one.
struct Built {
    std::unique_ptr<EsUnitConstraint> unit;
    std::unique_ptr<EsGlobalConstraint> global;
    optimaru::ConstraintMetadata& metadata() {
        if (unit) return *unit;
        return *global;
    }
};

template <typename C, typename = void>
struct TakesParams : std::false_type {};
template <typename C>
struct TakesParams<C, std::void_t<decltype(C::from(std::declval<const PickParams&>()))>>
    : std::true_type {};

template <typename C, typename = void>
struct ReadsScope : std::false_type {};
template <typename C>
struct ReadsScope<C, std::void_t<decltype(C::kReadsScope)>> : std::bool_constant<C::kReadsScope> {};

template <typename C>
Built build(const py::dict& params) {
    std::unique_ptr<C> component;
    if constexpr (TakesParams<C>::value) {
        component = C::from(PickParams{params});
    } else {
        component = std::make_unique<C>();
    }
    Built built;
    if constexpr (std::is_base_of_v<EsUnitConstraint, C>) {
        built.unit = std::move(component);
    } else {
        built.global = std::move(component);
    }
    return built;
}

// The constraint factory: every component of the catalog under its Python name. The names, the
// "available:" list of an error and the lookup all read this table. The knobs are applied
// afterwards, by apply_knobs.
struct FactoryEntry {
    std::string name;
    Built (*build)(const py::dict& params);
    bool readsScope;
};

const std::vector<FactoryEntry>& factory() {
    static const std::vector<FactoryEntry> table = [] {
        std::vector<FactoryEntry> entries;
        CatalogConstraints::for_each([&](auto tag) {
            using C = typename decltype(tag)::type;
            entries.push_back({opy::python_name(C().name), &build<C>, ReadsScope<C>::value});
        });
        return entries;
    }();
    return table;
}

std::vector<std::string> factoryNames() {
    std::vector<std::string> names;
    for (const FactoryEntry& entry : factory()) names.push_back(entry.name);
    return names;
}

// The domain parameters of a pick: `params()`, a plain `params` dict, or none.
py::dict paramsOf(const py::handle& pick) {
    py::object params = py::getattr(pick, "params", py::none());
    if (params.is_none()) return py::dict();
    if (PyCallable_Check(params.ptr())) params = params();
    return params.cast<py::dict>();
}

// Builds one pick and adds it to `calc`: the factory component, in a ScopedUnit when the pick has a
// worker or shift scope, with the pick's knobs set on the outermost component (None keeps the
// default).
//
// Every call adds a new instance, scored on its own. constraint_costs() calls the k-th one of a
// name "<name>#<k>".
void addConstraintByName(DecomposedCalculator& calc, const py::handle& pick,
                         const py::dict& params) {
    const std::string name = pick.attr("name").cast<std::string>();
    if (name == opy::kDisruptionName) {
        // disruption_cost is built from the pick's reference: no factory entry, no scope.
        const py::object none = py::none();
        calc.add(opy::disruption_of<EmployeeSchedule>(
                pick, params.contains("reference") ? py::object(params["reference"]) : none,
                params.contains("predecessor_weight") ? py::object(params["predecessor_weight"])
                                                      : none));
        return;
    }
    const FactoryEntry* entry = nullptr;
    for (const FactoryEntry& candidate : factory())
        if (name == candidate.name) entry = &candidate;
    Built built;
    if (entry != nullptr) {
        built = entry->build(params);
    }
#ifdef ES_CONSTRAINT_EXTENSION
    else {
        es::ext::build(name, params, built.unit, built.global);
    }
#endif
    const bool scored = built.unit || built.global;
    opy::refuse_unscored(pick, scored);
    if (!scored) {
        std::string known;
        for (const FactoryEntry& candidate : factory())
            known += (known.empty() ? "" : ", ") + candidate.name;
        known += ", " + std::string(opy::kDisruptionName);
        throw py::value_error("unknown constraint '" + name + "'; available: " + known);
    }
    // The scope: employee and shift indices, resolved by the caller. Absent or None = no
    // restriction.
    auto hasIdx = [&](const char* key) { return params.contains(key) && !params[key].is_none(); };
    const bool hasWorkerScope = hasIdx("worker_indices");
    const bool hasShiftScope = hasIdx("shift_indices");
    if (built.unit && (hasWorkerScope || hasShiftScope)) {
        std::vector<int> workerIdx = hasWorkerScope
                                             ? params["worker_indices"].cast<std::vector<int>>()
                                             : std::vector<int>{};
        std::vector<int> shiftIdx = hasShiftScope ? params["shift_indices"].cast<std::vector<int>>()
                                                  : std::vector<int>{};
        built.unit =
                std::make_unique<ScopedUnit>(std::move(built.unit), std::move(workerIdx),
                                             std::move(shiftIdx), hasWorkerScope, hasShiftScope);
    } else if (built.global && (hasWorkerScope || hasShiftScope) &&
               !(entry != nullptr && entry->readsScope)) {
        throw py::value_error(
                "rule scope (worker_indices/shift_indices) is "
                "not yet supported for "
                "the global constraint '" +
                name + "'");
    }

    opy::apply_knobs(built.metadata(), pick, name, optimaru::MediumFold::none());
    if (built.unit)
        calc.add(std::move(built.unit));
    else
        calc.add(std::move(built.global));
}

// A calculator with exactly these picks, or the default assembly for None. An empty list is an
// error.
std::unique_ptr<DecomposedCalculator> calculatorFor(const py::object& constraints) {
    auto calc = std::make_unique<DecomposedCalculator>();
    if (constraints.is_none()) {
        addDefaultConstraints(*calc);
        return calc;
    }
    std::size_t picked = 0;
    for (py::handle pick : constraints) {
        addConstraintByName(*calc, pick, paramsOf(pick));
        ++picked;
    }
    if (picked == 0)
        throw py::value_error("constraints must not be empty (pass None for the defaults)");
    return calc;
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Employee shift scheduling: the compiled engine module.";

    m.def(
            "minutes",
            [](int day, int hour, int minute) -> Minutes {
                return static_cast<Minutes>(day) * MINUTES_PER_DAY + hour * 60 + minute;
            },
            py::arg("day"), py::arg("hour") = 0, py::arg("minute") = 0,
            "Minutes from day 0 00:00 (the time unit used by Shift.start/end).");
    m.attr("MINUTES_PER_DAY") = MINUTES_PER_DAY;
    m.attr("MAX_DAY") = MAX_DAY;

    opy::bind_score<Score>(m);

    py::class_<Employee>(m, "Employee", py::module_local())
            .def(py::init([](std::string name, std::set<std::string> skills,
                             std::set<DayIndex> unavailable, std::set<DayIndex> undesired,
                             std::set<DayIndex> desired) {
                     Employee e;
                     e.name = std::move(name);
                     e.skills = std::move(skills);
                     e.unavailableDates = std::move(unavailable);
                     e.undesiredDates = std::move(undesired);
                     e.desiredDates = std::move(desired);
                     return e;
                 }),
                 py::arg("name"), py::arg("skills") = std::set<std::string>{},
                 py::arg("unavailable_dates") = std::set<DayIndex>{},
                 py::arg("undesired_dates") = std::set<DayIndex>{},
                 py::arg("desired_dates") = std::set<DayIndex>{})
            .def_readwrite("name", &Employee::name)
            .def_readwrite("skills", &Employee::skills)
            .def_readwrite("unavailable_dates", &Employee::unavailableDates)
            .def_readwrite("undesired_dates", &Employee::undesiredDates)
            .def_readwrite("desired_dates", &Employee::desiredDates)
            .def_readwrite("desired_shifts", &Employee::desiredShifts);

    py::class_<Shift>(m, "Shift", py::module_local())
            .def(py::init([](std::string id, Minutes start, Minutes end, std::string location,
                             std::string requiredSkill) {
                     Shift s;
                     s.id = std::move(id);
                     s.start = start;
                     s.end = end;
                     s.location = std::move(location);
                     s.requiredSkill = std::move(requiredSkill);
                     return s;
                 }),
                 py::arg("id"), py::arg("start"), py::arg("end"), py::arg("location") = "",
                 py::arg("required_skill") = "")
            .def_readwrite("id", &Shift::id)
            .def_readwrite("start", &Shift::start)
            .def_readwrite("end", &Shift::end)
            .def_readwrite("location", &Shift::location)
            .def_readwrite("required_skill", &Shift::requiredSkill)
            .def_readwrite("employee_index", &Shift::employeeIndex)
            .def_readwrite("pinned", &Shift::pinned);

    py::class_<EmployeeSchedule>(m, "EmployeeSchedule", py::module_local())
            .def(py::init([](std::vector<Employee> employees, std::vector<Shift> shifts) {
                     return EmployeeSchedule{std::move(employees), std::move(shifts), Score{}};
                 }),
                 py::arg("employees"), py::arg("shifts"))
            .def_readwrite("employees", &EmployeeSchedule::employees)
            .def_readwrite("shifts", &EmployeeSchedule::shifts)
            .def_readonly("score", &EmployeeSchedule::score)
            .def("assignment", [](const EmployeeSchedule& s) {
                std::vector<int> a;
                a.reserve(s.shifts.size());
                for (const Shift& sh : s.shifts) a.push_back(sh.employeeIndex);
                return a;
            });

    m.def("calculate_score", &ScoreCalculator::score, py::arg("schedule"),
          "Full recompute of the hard/soft score (also stores "
          "schedule.score).");

    py::class_<DecomposedCalculator>(
            m, "DecomposedCalculator", py::module_local(),
            "Pluggable score calculator. Assemble constraints from a "
            "list of constraint specs (see optimaru.employee_scheduling.constraints) or "
            "one by one via add(name, ...), then pass it to "
            "Solver.solve(schedule, calc). The defaults at their default "
            "weights reproduce calculate_score exactly. A constraint may be "
            "added several times (with other parameters, scope or knobs, or the "
            "same ones): each is its own instance, and the instances add up.")
            .def(py::init<>())
            .def(py::init([](const py::iterable& constraints) {
                     return calculatorFor(constraints);
                 }),
                 py::arg("constraints"),
                 "Assemble from constraint spec objects, e.g.\n"
                 "DecomposedCalculator([RequiredSkillCost(), MinRestCost(weight=0.25, "
                 "level='soft'), MaxConsecutiveDaysCost(value=6)]).")
            .def(
                    "add",
                    [](DecomposedCalculator& calc, const py::object& name, const py::object& weight,
                       const py::object& level, const py::object& exponent,
                       const py::object& offset, const py::object& clip, const py::kwargs& kwargs) {
                        // The factory ignores a parameter it does not know, so hard= is refused
                        // here.
                        opy::refuse_hard_keyword(kwargs);
                        // A namespace with the five knobs takes the same path as a spec, with the
                        // same checks.
                        py::object pick = py::module_::import("types").attr("SimpleNamespace")(
                                py::arg("name") = name, py::arg("weight") = weight,
                                py::arg("level") = level, py::arg("exponent") = exponent,
                                py::arg("offset") = offset, py::arg("clip") = clip);
                        addConstraintByName(calc, pick, kwargs);
                    },
                    py::arg("name"), py::arg("weight") = py::none(), py::arg("level") = py::none(),
                    py::arg("exponent") = 1.0, py::kw_only(), py::arg("offset") = 0.0,
                    py::arg("clip") = true,
                    "Add a built-in constraint by name (see CONSTRAINT_NAMES). A name "
                    "may be added several times: each call adds its own instance.\n"
                    "weight:   None = the component's default weight; otherwise a "
                    "linear multiplier (finite, >= 0) on its cost.\n"
                    "level:    None keeps the constraint's default level, otherwise "
                    "'hard' or 'soft' (a reward refuses 'hard').\n"
                    "exponent: shapes the per-employee cost superlinearly, sign-"
                    "preserving: contribution = weight * sign(c)*|c|^exponent. "
                    "2.0 = squared, 3.0 = cubed; penalizes concentrated violations.\n"
                    "offset:   (keyword) shifts that shaping, any finite number; with "
                    "clip=True (the default) only what lies beyond it counts, "
                    "sign(c) * max(0, |c| - offset)^exponent; with clip=False the "
                    "literal (c - offset)^exponent, which charges every employee the "
                    "rule evaluates (a raw 0 included) and rewards a cost below the "
                    "offset; with an offset it is refused on hard (ValueError), "
                    "because hard 0 must mean no violation.\n"
                    "Extra keyword arguments become constraint-specific parameters "
                    "(e.g. add('max_consecutive_days_cost', value=6)).")
            .def(
                    "score",
                    [](DecomposedCalculator& calc, EmployeeSchedule& schedule) {
                        ScoreCalculator::prepare(schedule);
                        calc.rebuild(schedule);
                        Score s = calc.score();
                        schedule.score = s;
                        return s;
                    },
                    py::arg("schedule"),
                    "Score `schedule` with this assembly (also stores schedule.score) "
                    "and "
                    "prime the calculator so constraint_totals() explains the result.")
            .def(
                    "constraint_totals",
                    [](const DecomposedCalculator& calc) {
                        py::list out;
                        for (const optimaru::ConstraintTotal& t : calc.constraint_totals()) {
                            py::dict d;
                            d["name"] = opy::python_name(t.name);
                            d["label"] = t.label;  // the instance's display text
                            d["cost"] = t.cost;    // weighted; positive = penalizing
                            d["level"] = optimaru::level_name(t.level);
                            d["is_hard"] = t.is_hard;
                            out.append(d);
                        }
                        return out;
                    },
                    "Weighted cost per constraint instance for the last scored/solved "
                    "solution (positive = penalizing, negative = rewarding): "
                    "{name, label, cost, level, is_hard}.")
            .def_property_readonly("delta_group_count", &DecomposedCalculator::delta_group_count,
                                   "Number of structural delta groups compiled by "
                                   "the last reset/solve.");

    m.attr("CONSTRAINT_NAMES") = py::tuple(py::cast(factoryNames()));

    m.def(
            "default_calculator",
            []() {
                auto calc = std::make_unique<DecomposedCalculator>();
                addDefaultConstraints(*calc);
                return calc;
            },
            "A DecomposedCalculator preloaded with the default constraints "
            "at their default weights (equivalent to the built-in score).");

    m.def(
            "constraint_costs",
            [](EmployeeSchedule& schedule, const py::object& constraints) {
                ScoreCalculator::prepare(schedule);
                auto calc = calculatorFor(constraints);
                return opy::constraint_costs(*calc, schedule);
            },
            py::arg("schedule"), py::arg("constraints") = py::none(),
            "Raw per-employee cost of every constraint instance (the "
            "defaults for None), before weight/exponent/offset/level: {key: "
            "{costs, weight, exponent, offset, clip, hard, global, level, reward, "
            "level_flippable, name, label[, units]}}. The k-th instance of a name "
            "picked more than once is keyed '<name>#<k>'; a worker-scoped rule "
            "carries the employees it evaluates as 'units'.");

    // A value is an employee name. recommend_placements() answers for a pinned shift,
    // explain_placements() skips it.
    opy::PlacementNames<EmployeeSchedule> names;
    names.noun = "shift";
    names.element = [](const EmployeeSchedule& schedule, int i) {
        return py::cast(schedule.shifts[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const EmployeeSchedule& schedule, int, int v) {
        return py::cast(schedule.employees[static_cast<std::size_t>(v)].name);
    };
    opy::bind_placement_analysis<EmployeeSchedule, Score>(
            m, "schedule",
            [](EmployeeSchedule& schedule, const py::object& constraints) {
                ScoreCalculator::prepare(schedule);
                return calculatorFor(constraints);
            },
            names);

    opy::bind_constraint_info(
            m, [] { return defaultConstraints(); }, [] { return catalogConstraints(); });

    // No automatic history length: it must be positive.
    opy::bind_own_moves(opy::bind_solver_config(
                                py::class_<Solver::Config>(m, "SolverConfig", py::module_local()),
                                /*late_acceptance_auto=*/false))
            .def(py::init<>())
            .def_readwrite("construction.employee_greedy",
                           &Solver::Config::employee_greedy_construction)
            .def_property(
                    "construction.greedy_repair_budget_fraction",
                    [](const Solver::Config& c) { return c.greedy_repair_budget_fraction; },
                    [](Solver::Config& c, double fraction) {
                        if (fraction < 0.0 || fraction >= 0.9)
                            throw py::value_error(
                                    "construction.greedy_repair_budget_fraction must be in [0, "
                                    "0.9)");
                        c.greedy_repair_budget_fraction = fraction;
                    })
            .def_readwrite("strategies.descent_weight", &Solver::Config::descent_weight)
            .def_readwrite("strategies.descent_max_sweeps", &Solver::Config::descent_max_sweeps)
            .def_property(
                    "custom_moves.share",
                    [](const Solver::Config& c) { return c.custom_move_probability; },
                    [](Solver::Config& c, double probability) {
                        if (probability < 0.0 || probability > 1.0)
                            throw py::value_error("custom_moves.share must be between 0 and 1");
                        c.custom_move_probability = probability;
                    })
            .def_readwrite("custom_moves.employee_day_repair",
                           &Solver::Config::employee_day_repair_moves)
            .def_readwrite("custom_moves.employee_run_repair",
                           &Solver::Config::employee_run_repair_moves)
            .def_property(
                    "custom_moves.employee_run_repair_max_days",
                    [](const Solver::Config& c) { return c.employee_run_repair_max_days; },
                    [](Solver::Config& c, int days) {
                        if (days <= 0)
                            throw py::value_error(
                                    "custom_moves.employee_run_repair_max_days must be positive");
                        c.employee_run_repair_max_days = days;
                    })
            .def_property(
                    "custom_moves.employee_window_max_days",
                    [](const Solver::Config& c) { return c.employee_window_max_days; },
                    [](Solver::Config& c, int days) {
                        if (days <= 0)
                            throw py::value_error(
                                    "custom_moves.employee_window_max_days must be positive");
                        c.employee_window_max_days = days;
                    })
            .def_property(
                    "custom_moves.employee_window_partners",
                    [](const Solver::Config& c) { return c.employee_window_partners; },
                    [](Solver::Config& c, int partners) {
                        if (partners <= 0)
                            throw py::value_error(
                                    "custom_moves.employee_window_partners must be positive");
                        c.employee_window_partners = partners;
                    })
            .def_readwrite("custom_moves.employee_window_eligible_partners",
                           &Solver::Config::employee_window_eligible_partners)
            .def_readwrite("custom_moves.guided", &Solver::Config::guided_moves)
            .def_property(
                    "custom_moves.smart_change_candidate_count",
                    [](const Solver::Config& c) { return c.smart_change_candidate_count; },
                    [](Solver::Config& c, int count) {
                        if (count <= 0)
                            throw py::value_error(
                                    "custom_moves.smart_change_candidate_count must be positive");
                        c.smart_change_candidate_count = count;
                    })
            .def_readwrite("moves.change_weight", &Solver::Config::change_weight)
            .def_readwrite("moves.swap_weight", &Solver::Config::swap_weight)
            .def_readwrite("moves.relocate_weight", &Solver::Config::relocate_weight)
            .def_readwrite("moves.list_swap_weight", &Solver::Config::list_swap_weight)
            .def_readwrite("moves.two_opt_weight", &Solver::Config::two_opt_weight)
            .def_readwrite("moves.or_opt_weight", &Solver::Config::or_opt_weight)
            .def_readwrite("moves.tail_swap_weight", &Solver::Config::tail_swap_weight)
            .def_readwrite("selection.nearby_shifts", &Solver::Config::nearby_shifts)
            .def_property(
                    "selection.nearby_shifts_probability",
                    [](const Solver::Config& c) { return c.nearby_shifts_probability; },
                    [](Solver::Config& c, double probability) {
                        if (probability < 0.0 || probability > 1.0)
                            throw py::value_error(
                                    "selection.nearby_shifts_probability must be between 0 and 1");
                        c.nearby_shifts_probability = probability;
                    })
            .def_readwrite("ruin_recreate.employee_ruin", &Solver::Config::employee_ruin_moves);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def("solve", py::overload_cast<EmployeeSchedule&>(&Solver::solve), py::arg("schedule"),
                 py::call_guard<py::gil_scoped_release>())
            .def("solve",
                 py::overload_cast<EmployeeSchedule&,
                                   optimaru::DecomposedObjective<EmployeeSchedule>&>(
                         &Solver::solve),
                 py::arg("schedule"), py::arg("calculator"),
                 py::call_guard<py::gil_scoped_release>())
            // A calculator of its own for every parallel start.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, EmployeeSchedule& schedule, const py::object& constraints) {
                        opy::solve_starts(
                                solver, schedule,
                                opy::calculators_for(solver.config().parallel_solver_count,
                                                     constraints, calculatorFor));
                    },
                    py::arg("schedule"), py::arg("constraints") = py::none());
}
