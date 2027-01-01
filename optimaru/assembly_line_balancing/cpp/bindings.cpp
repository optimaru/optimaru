// Python bindings of the assembly-line-balancing use case.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string / std::optional conversions

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "alb/constraints.hpp"
#include "alb/model/domain.hpp"
#include "alb/score/calculation/score_calculator.hpp"
#include "alb/solver.hpp"
#include "optimaru/python/config_binding.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"
#include "optimaru/python/names.hpp"

namespace py = pybind11;
using namespace alb;
namespace opy = optimaru::python;

PYBIND11_MODULE(_core, m) {
    m.doc() = "Assembly-line balancing: the compiled engine module.";

    opy::bind_score<Score>(m);

    py::class_<Task>(m, "Task", py::module_local())
            .def(py::init([](std::string id, std::int64_t duration, int minStation,
                             std::optional<int> maxStation, std::optional<int> fixedStation,
                             std::vector<int> forbiddenStations, int station) {
                     Task task;
                     task.id = std::move(id);
                     task.duration = duration;
                     task.minStation = minStation;
                     task.maxStation = maxStation;
                     task.fixedStation = fixedStation;
                     task.forbiddenStations = std::move(forbiddenStations);
                     task.station = station;
                     return task;
                 }),
                 py::arg("id"), py::arg("duration"), py::arg("min_station") = 0,
                 py::arg("max_station") = py::none(), py::arg("fixed_station") = py::none(),
                 py::arg("forbidden_stations") = std::vector<int>{}, py::arg("station") = -1)
            .def_readwrite("id", &Task::id)
            .def_readwrite("duration", &Task::duration)
            .def_readwrite("min_station", &Task::minStation)
            .def_readwrite("max_station", &Task::maxStation)
            .def_readwrite("fixed_station", &Task::fixedStation)
            .def_readwrite("forbidden_stations", &Task::forbiddenStations)
            .def_readwrite("station", &Task::station)
            .def("is_assigned", &Task::isAssigned);

    py::class_<Precedence>(m, "Precedence", py::module_local())
            .def(py::init([](int before, int after) { return Precedence{before, after}; }),
                 py::arg("before"), py::arg("after"))
            .def_readwrite("before", &Precedence::before)
            .def_readwrite("after", &Precedence::after);

    py::class_<TaskGroup>(m, "TaskGroup", py::module_local())
            .def(py::init([](std::string id, std::vector<int> tasks) {
                     return TaskGroup{std::move(id), std::move(tasks)};
                 }),
                 py::arg("id"), py::arg("tasks"))
            .def_readwrite("id", &TaskGroup::id)
            .def_readwrite("tasks", &TaskGroup::tasks);

    py::class_<TaskPair>(m, "TaskPair", py::module_local())
            .def(py::init([](int first, int second) { return TaskPair{first, second}; }),
                 py::arg("first"), py::arg("second"))
            .def_readwrite("first", &TaskPair::first)
            .def_readwrite("second", &TaskPair::second);

    py::class_<AssemblyLineBalancingProblem>(m, "AssemblyLineBalancingProblem", py::module_local())
            .def(py::init([](std::int64_t cycleTime, std::vector<Task> tasks,
                             std::vector<Precedence> precedences, std::optional<int> maxStations,
                             std::vector<TaskGroup> sameStationGroups,
                             std::vector<TaskPair> differentStationPairs, bool warmStart) {
                     AssemblyLineBalancingProblem problem;
                     problem.cycleTime = cycleTime;
                     problem.tasks = std::move(tasks);
                     problem.precedences = std::move(precedences);
                     problem.maxStations = maxStations;
                     problem.sameStationGroups = std::move(sameStationGroups);
                     problem.differentStationPairs = std::move(differentStationPairs);
                     problem.warmStart = warmStart;
                     return problem;
                 }),
                 py::arg("cycle_time"), py::arg("tasks"),
                 py::arg("precedences") = std::vector<Precedence>{},
                 py::arg("max_stations") = py::none(),
                 py::arg("same_station_groups") = std::vector<TaskGroup>{},
                 py::arg("different_station_pairs") = std::vector<TaskPair>{},
                 py::arg("warm_start") = false)
            // Element access returns copies; write many station values with set_assignment.
            .def_readwrite("cycle_time", &AssemblyLineBalancingProblem::cycleTime)
            .def_readwrite("tasks", &AssemblyLineBalancingProblem::tasks)
            .def_readwrite("precedences", &AssemblyLineBalancingProblem::precedences)
            .def_readwrite("max_stations", &AssemblyLineBalancingProblem::maxStations)
            .def_readwrite("same_station_groups", &AssemblyLineBalancingProblem::sameStationGroups)
            .def_readwrite("different_station_pairs",
                           &AssemblyLineBalancingProblem::differentStationPairs)
            .def_readwrite("warm_start", &AssemblyLineBalancingProblem::warmStart)
            // No weight fields: weights come from the constraint selection (defaults:
            // constraint_info()).
            .def_readonly("score", &AssemblyLineBalancingProblem::score)
            .def_readonly("station_count", &AssemblyLineBalancingProblem::stationCount)
            .def("task_count", &AssemblyLineBalancingProblem::taskCount)
            .def("station_loads", &AssemblyLineBalancingProblem::stationLoads)
            .def("stations_used", &AssemblyLineBalancingProblem::stationsUsed)
            .def("assignment", &AssemblyLineBalancingProblem::assignment)
            .def(
                    "set_assignment",
                    [](AssemblyLineBalancingProblem& problem, const std::vector<int>& stations) {
                        if (stations.size() != problem.tasks.size())
                            throw py::value_error("assignment length must equal the task count");
                        for (std::size_t i = 0; i < stations.size(); ++i) {
                            if (stations[i] < -1) {
                                throw py::value_error("task '" + problem.tasks[i].id +
                                                      "': station " + std::to_string(stations[i]) +
                                                      " is below -1");
                            }
                            if (stations[i] >= problem.stationLimit()) {
                                throw py::value_error("task '" + problem.tasks[i].id +
                                                      "': station " + std::to_string(stations[i]) +
                                                      " is outside -1.." +
                                                      std::to_string(problem.stationLimit() - 1));
                            }
                        }
                        for (std::size_t i = 0; i < stations.size(); ++i)
                            problem.tasks[i].station = stations[i];
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](AssemblyLineBalancingProblem& problem) {
                ScoreCalculator::prepare(problem);
                return ScoreCalculator::score(problem);
            },
            py::arg("problem"),
            "Full recompute of the score at the default constraints (also "
            "stores problem.score).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            // Weight of the best-improvement descent. 0 = off.
            .def_readwrite("strategies.descent_weight", &Solver::Config::descent_weight)
            .def_readwrite("custom_moves.share", &Solver::Config::custom_move_probability)
            .def_readwrite("custom_moves.close_station", &Solver::Config::close_station_moves)
            .def_readwrite("moves.change_weight", &Solver::Config::change_weight)
            .def_readwrite("moves.swap_weight", &Solver::Config::swap_weight)
            .def_readwrite("selection.value_recommender_probability",
                           &Solver::Config::value_recommender_probability);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def("solve", py::overload_cast<AssemblyLineBalancingProblem&>(&Solver::solve),
                 py::arg("problem"), py::call_guard<py::gil_scoped_release>())
            // The same solve, scored by the constraints given
            // (optimaru.assembly_line_balancing.constraints); None = the default set. A name may be
            // picked several times, each pick with its own knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, AssemblyLineBalancingProblem& problem,
                       const py::object& constraints) {
                        opy::solve_with_constraints(
                                solver, problem, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    // Raw costs of the default assembly or of the picks, the names in catalog order (an assembly
    // has its unit constraints first).
    m.def(
            "constraint_costs",
            [](AssemblyLineBalancingProblem& problem, const py::object& constraints) {
                ScoreCalculator::prepare(problem);
                DecomposedCalculator calculator;
                opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                        .into(calculator);
                const py::dict costs = opy::constraint_costs(calculator, problem);
                py::dict ordered;
                for (const std::string& name : catalogNames()) {
                    const std::string python_name = opy::python_name(name);
                    for (const auto& item : costs) {
                        if (py::reinterpret_borrow<py::dict>(item.second)["name"]
                                    .cast<std::string>() == python_name)
                            ordered[item.first] = item.second;
                    }
                }
                // Picks outside the catalog order (disruption_cost) come last.
                for (const auto& item : costs) {
                    if (!ordered.contains(item.first)) ordered[item.first] = item.second;
                }
                return ordered;
            },
            py::arg("problem"), py::arg("constraints") = py::none(),
            "Raw per-unit cost of every constraint, before weight/exponent/offset/level.");

    // A value is a station index.
    opy::PlacementNames<AssemblyLineBalancingProblem> names;
    names.noun = "task";
    names.element = [](const AssemblyLineBalancingProblem& problem, int i) {
        return py::cast(problem.tasks[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const AssemblyLineBalancingProblem&, int, int v) { return py::cast(v); };
    opy::bind_placement_analysis<AssemblyLineBalancingProblem, Score>(
            m, "problem",
            opy::placement_objective<AssemblyLineBalancingProblem>(
                    [] { return defaultConstraints(); }, &ScoreCalculator::prepare),
            names);

    m.def(
            "list_constraints",
            [] {
                std::vector<std::string> names;
                for (const std::string& name : catalogNames())
                    names.push_back(opy::python_name(name));
                return names;
            },
            "Constraint names available to optimaru.assembly_line_balancing.constraints.");

    // The catalog's rows are in catalog order; info() of an assembly has the unit constraints
    // first.
    opy::detail::bind_info_rows(m, [] { return catalogRows(); });
}
