// pybind11 bindings of the generic modeling layer: optimaru.modeling._engine.
// The Python package (optimaru/modeling/__init__.py) checks a model and hands
// it over as a dict (ModelSpec below); this file turns that into the engine's
// objects (modeling/solver.hpp) and the answers back into Python values.
//
// The spec holds the references to the Python objects of a call: it is made and
// destroyed here, with the GIL. solve() releases the GIL in between when it can.
#include <pybind11/functional.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "modeling/model.hpp"
#include "modeling/risk.hpp"
#include "modeling/solver.hpp"
#include "optimaru/python/solver_config.hpp"

namespace py = pybind11;
using namespace modeling;

namespace {

optimaru::Level level_of(const std::string& name) {
    if (name == "hard") return optimaru::Level::Hard;
    if (name == "medium") return optimaru::Level::Medium;
    if (name == "soft") return optimaru::Level::Soft;
    throw std::invalid_argument("level must be 'hard', 'medium' or 'soft', not '" + name + "'");
}

Risk risk_of(const std::string& kind, double alpha) {
    Risk risk;
    risk.alpha = alpha;
    if (kind == "expected") {
        risk.kind = Risk::Kind::Expected;
    } else if (kind == "quantile") {
        risk.kind = Risk::Kind::Quantile;
    } else if (kind == "cvar") {
        risk.kind = Risk::Kind::CVaR;
    } else if (kind == "worst") {
        risk.kind = Risk::Kind::Worst;
    } else {
        throw std::invalid_argument("unknown risk measure '" + kind + "'");
    }
    return risk;
}

// A function of the model, and its native copy: a NativeCost
// (optimaru/modeling/_native_cost.py) or None.
CostFunction function_of(const std::string& name, const py::object& fn, const py::object& native) {
    CostFunction function;
    function.name = name;
    function.fn = fn;
    if (!native.is_none()) {
        function.address = native.attr("address").cast<std::uintptr_t>();
        function.data = native.attr("data").cast<std::uintptr_t>();
        function.keep = native;
    }
    return function;
}

ModelSpec spec_of(const py::dict& d) {
    ModelSpec spec;
    spec.lists = d["shape"].cast<std::string>() == "lists";
    spec.units = d["units"].cast<int>();
    spec.items = d["items"].cast<int>();
    spec.allow_unassigned = d["allow_unassigned"].cast<bool>();
    spec.unassigned_weight = d["unassigned_weight"].cast<double>();
    spec.unassigned_level = level_of(d["unassigned_level"].cast<std::string>());
    spec.unassigned_penalties = d["unassigned_penalties"].cast<std::vector<double>>();
    if (!d["distance"].is_none()) {
        spec.distance = function_of("distance", d["distance"], d["native_distance"]);
    }
    const py::tuple scenarios(d["scenarios"]);
    for (const py::handle& item : d["constraints"].cast<py::list>()) {
        const py::dict c = item.cast<py::dict>();
        ConstraintSpec constraint;
        constraint.fn = function_of(c["name"].cast<std::string>(), c["fn"], c["native"]);
        constraint.fn.level = level_of(c["level"].cast<std::string>());
        constraint.fn.scenarios = scenarios;
        constraint.fn.scenario_count = scenarios.size();
        constraint.fn.batch = c["batch"].cast<bool>();
        constraint.weight = c["weight"].cast<double>();
        constraint.global = c["scope"].cast<std::string>() == "global";
        constraint.scenarios = c["scenarios"].cast<bool>();
        constraint.risk = risk_of(c["risk"].cast<std::string>(), c["alpha"].cast<double>());
        spec.constraints.push_back(std::move(constraint));
    }
    return spec;
}

// values: one per entity, -1 = construct it; the "none" value (= the model's
// value count) = unassigned. pinned: entity indices.
AssignmentSolution assignment_of(const ModelSpec& spec, const std::vector<int>& values,
                                 const std::vector<int>& pinned) {
    AssignmentSolution s;
    s.none = spec.allow_unassigned ? spec.units : -1;
    s.value_count = spec.units + (spec.allow_unassigned ? 1 : 0);
    s.values = values;
    s.pinned.assign(values.size(), 0);
    for (int e : pinned) s.pinned[static_cast<std::size_t>(e)] = 1;
    return s;
}

// lists: the model's lists, then the pool when unassigned elements are allowed.
ListSolution lists_of(const ModelSpec& spec, std::vector<std::vector<int>> lists) {
    ListSolution s;
    s.element_count = spec.items;
    s.pool = spec.allow_unassigned ? spec.units : -1;
    s.lists = std::move(lists);
    return s;
}

py::tuple score_tuple(const LevelScore& score) {
    return py::make_tuple(score.hard, score.medium, score.soft);
}

}  // namespace

PYBIND11_MODULE(_engine, m) {
    m.doc() = "The generic modeling layer's bridge to the optimaru engine (see optimaru.modeling)";

    optimaru::python::bind_acceptor_type(m);
    optimaru::python::bind_solver_config(py::class_<Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Config::change_weight)
            .def_readwrite("swap_move_weight", &Config::swap_weight)
            .def_readwrite("relocate_move_weight", &Config::relocate_weight)
            .def_readwrite("list_swap_move_weight", &Config::list_swap_weight)
            .def_readwrite("two_opt_move_weight", &Config::two_opt_weight)
            .def_readwrite("or_opt_move_weight", &Config::or_opt_weight)
            .def_readwrite("tail_swap_move_weight", &Config::tail_swap_weight)
            .def_readwrite("descent_weight", &Config::descent_weight)
            .def_readwrite("iterated_local_search_weight", &Config::iterated_local_search_weight)
            .def_readwrite("iterated_local_search_max_evaluations",
                           &Config::iterated_local_search_max_evaluations)
            .def_readwrite("nearby_size", &Config::nearby_size)
            .def_readwrite("nearby_probability", &Config::nearby_probability);

    m.def(
            "solve_assignment",
            [](const py::dict& model, const Config& config, const std::vector<int>& values,
               const std::vector<int>& pinned, const py::object& on_new_best) {
                const ModelSpec spec = spec_of(model);
                AssignmentSolution s = assignment_of(spec, values, pinned);
                const LevelScore score = modeling::solve(spec, config, s, on_new_best);
                return py::make_tuple(s.values, score_tuple(score));
            },
            py::arg("model"), py::arg("config"), py::arg("values"), py::arg("pinned"),
            py::arg("on_new_best"));
    m.def(
            "solve_lists",
            [](const py::dict& model, const Config& config, std::vector<std::vector<int>> lists,
               const py::object& on_new_best) {
                const ModelSpec spec = spec_of(model);
                ListSolution s = lists_of(spec, std::move(lists));
                const LevelScore score = modeling::solve(spec, config, s, on_new_best);
                return py::make_tuple(s.lists, score_tuple(score));
            },
            py::arg("model"), py::arg("config"), py::arg("lists"), py::arg("on_new_best"));
    m.def(
            "score_assignment",
            [](const py::dict& model, const std::vector<int>& values) {
                const ModelSpec spec = spec_of(model);
                AssignmentSolution s = assignment_of(spec, values, {});
                return score_tuple(modeling::score(spec, s));
            },
            py::arg("model"), py::arg("values"));
    m.def(
            "score_lists",
            [](const py::dict& model, std::vector<std::vector<int>> lists) {
                const ModelSpec spec = spec_of(model);
                ListSolution s = lists_of(spec, std::move(lists));
                return score_tuple(modeling::score(spec, s));
            },
            py::arg("model"), py::arg("lists"));
    m.def(
            "costs_assignment",
            [](const py::dict& model, const std::vector<int>& values) {
                const ModelSpec spec = spec_of(model);
                AssignmentSolution s = assignment_of(spec, values, {});
                return modeling::costs(spec, s);
            },
            py::arg("model"), py::arg("values"));
    m.def(
            "costs_lists",
            [](const py::dict& model, std::vector<std::vector<int>> lists) {
                const ModelSpec spec = spec_of(model);
                ListSolution s = lists_of(spec, std::move(lists));
                return modeling::costs(spec, s);
            },
            py::arg("model"), py::arg("lists"));
    m.def(
            "risk_value",
            [](const std::string& kind, double alpha, std::vector<double> totals) {
                return modeling::risk_value(risk_of(kind, alpha), std::move(totals));
            },
            py::arg("kind"), py::arg("alpha"), py::arg("totals"),
            "The risk measure the engine applies to a scenario constraint's totals.");
    m.attr("MEDIUM_UNIT") = kMediumUnit;
}
