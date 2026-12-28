#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::optional conversions

#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"
#include "qap/constraints.hpp"
#include "qap/model/domain.hpp"
#include "qap/score/calculation/score_calculator.hpp"
#include "qap/solver.hpp"

namespace py = pybind11;
using namespace qap;
namespace opy = optimaru::python;

namespace {

using Matrix = std::vector<std::vector<std::int64_t>>;

// A fact setter: it drops the prepared caches, so the next score or solve checks the problem again.
template <typename T, T QuadraticAssignmentProblem::* Member>
void setFact(QuadraticAssignmentProblem& problem, T value) {
    problem.*Member = std::move(value);
    problem.prepared = false;
}

// For the totals, which index the matrices unchecked.
QuadraticAssignmentProblem& prepared(QuadraticAssignmentProblem& problem) {
    ScoreCalculator::prepare(problem);
    return problem;
}

void setAssignment(QuadraticAssignmentProblem& problem, const std::vector<int>& assignment) {
    if (assignment.size() != problem.locations.size())
        throw py::value_error("assignment length must equal the location count");
    std::vector<int> locationOf(problem.facilities.size(), -1);
    for (std::size_t l = 0; l < assignment.size(); ++l) {
        const int f = assignment[l];
        if (f == -1) continue;
        if (f < -1 || f >= problem.facilityCount()) {
            throw py::value_error("location '" + problem.locations[l].id + "': facility index " +
                                  std::to_string(f) + " out of range (-1 = empty)");
        }
        if (locationOf[f] >= 0) {
            throw py::value_error("facility '" + problem.facilities[f].id +
                                  "' is assigned to both '" + problem.locations[locationOf[f]].id +
                                  "' and '" + problem.locations[l].id + "'");
        }
        locationOf[f] = static_cast<int>(l);
    }
    for (std::size_t f = 0; f < problem.facilities.size(); ++f)
        problem.facilities[f].location = locationOf[f];
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Quadratic assignment — optimaru engine-backed C++ wrapper exposed to Python";

    // module_local: the server loads several use cases whose classes share names (Score, Settings,
    // Solver).
    opy::bind_score<Score>(m);

    py::class_<Facility>(m, "Facility", py::module_local())
            .def(py::init([](std::string id, std::optional<std::int64_t> demand, int location) {
                     return Facility{std::move(id), demand, location};
                 }),
                 py::arg("id"), py::arg("demand") = py::none(), py::arg("location") = -1)
            .def_readwrite("id", &Facility::id)
            .def_readwrite("demand", &Facility::demand)
            .def_readwrite("location", &Facility::location)
            .def("is_assigned", &Facility::isAssigned);

    py::class_<Location>(m, "Location", py::module_local())
            .def(py::init([](std::string id, std::optional<std::int64_t> capacity) {
                     return Location{std::move(id), capacity};
                 }),
                 py::arg("id"), py::arg("capacity") = py::none())
            .def_readwrite("id", &Location::id)
            .def_readwrite("capacity", &Location::capacity);

    py::class_<FixedAssignment>(m, "FixedAssignment", py::module_local())
            .def(py::init([](int location, int facility) {
                     return FixedAssignment{location, facility};
                 }),
                 py::arg("location"), py::arg("facility"))
            .def_readwrite("location", &FixedAssignment::location)
            .def_readwrite("facility", &FixedAssignment::facility);

    py::class_<ForbiddenAssignment>(m, "ForbiddenAssignment", py::module_local())
            .def(py::init([](int facility, int location) {
                     return ForbiddenAssignment{facility, location};
                 }),
                 py::arg("facility"), py::arg("location"))
            .def_readwrite("facility", &ForbiddenAssignment::facility)
            .def_readwrite("location", &ForbiddenAssignment::location);

    py::class_<QuadraticAssignmentProblem>(m, "QuadraticAssignmentProblem", py::module_local())
            .def(py::init([](std::vector<Facility> facilities, std::vector<Location> locations,
                             Matrix flows, Matrix distances, std::optional<Matrix> assignmentCosts,
                             std::vector<FixedAssignment> fixedAssignments,
                             std::vector<ForbiddenAssignment> forbiddenAssignments,
                             bool warmStart) {
                     QuadraticAssignmentProblem problem;
                     problem.facilities = std::move(facilities);
                     problem.locations = std::move(locations);
                     problem.flows = std::move(flows);
                     problem.distances = std::move(distances);
                     problem.assignmentCosts = std::move(assignmentCosts);
                     problem.fixedAssignments = std::move(fixedAssignments);
                     problem.forbiddenAssignments = std::move(forbiddenAssignments);
                     problem.warmStart = warmStart;
                     return problem;
                 }),
                 py::arg("facilities"), py::arg("locations"), py::arg("flows"),
                 py::arg("distances"), py::arg("assignment_costs") = py::none(),
                 py::arg("fixed_assignments") = std::vector<FixedAssignment>{},
                 py::arg("forbidden_assignments") = std::vector<ForbiddenAssignment>{},
                 py::arg("warm_start") = false)
            .def_property(
                    "facilities", [](const QuadraticAssignmentProblem& p) { return p.facilities; },
                    &setFact<std::vector<Facility>, &QuadraticAssignmentProblem::facilities>)
            .def_property(
                    "locations", [](const QuadraticAssignmentProblem& p) { return p.locations; },
                    &setFact<std::vector<Location>, &QuadraticAssignmentProblem::locations>)
            .def_property(
                    "flows", [](const QuadraticAssignmentProblem& p) { return p.flows; },
                    &setFact<Matrix, &QuadraticAssignmentProblem::flows>)
            .def_property(
                    "distances", [](const QuadraticAssignmentProblem& p) { return p.distances; },
                    &setFact<Matrix, &QuadraticAssignmentProblem::distances>)
            .def_property(
                    "assignment_costs",
                    [](const QuadraticAssignmentProblem& p) { return p.assignmentCosts; },
                    &setFact<std::optional<Matrix>, &QuadraticAssignmentProblem::assignmentCosts>)
            .def_property(
                    "fixed_assignments",
                    [](const QuadraticAssignmentProblem& p) { return p.fixedAssignments; },
                    &setFact<std::vector<FixedAssignment>,
                             &QuadraticAssignmentProblem::fixedAssignments>)
            .def_property(
                    "forbidden_assignments",
                    [](const QuadraticAssignmentProblem& p) { return p.forbiddenAssignments; },
                    &setFact<std::vector<ForbiddenAssignment>,
                             &QuadraticAssignmentProblem::forbiddenAssignments>)
            .def_readwrite("warm_start", &QuadraticAssignmentProblem::warmStart)
            // No weight fields: weights come from the constraint selection (defaults:
            // constraint_info()).
            .def_property_readonly("score",
                                   [](const QuadraticAssignmentProblem& p) { return p.score; })
            .def("size", &QuadraticAssignmentProblem::size)
            .def("facility_count", &QuadraticAssignmentProblem::facilityCount)
            .def("location_count", &QuadraticAssignmentProblem::locationCount)
            .def("is_bijection", &QuadraticAssignmentProblem::isBijection)
            .def("flow_distance_cost",
                 [](QuadraticAssignmentProblem& p) { return prepared(p).flowDistanceCost(); })
            .def("assignment_cost",
                 [](QuadraticAssignmentProblem& p) { return prepared(p).assignmentCost(); })
            .def("total_cost",
                 [](QuadraticAssignmentProblem& p) { return prepared(p).totalCost(); })
            .def("assignment", &QuadraticAssignmentProblem::assignment)
            .def("set_assignment", &setAssignment, py::arg("assignment"));

    m.def(
            "calculate_score",
            [](QuadraticAssignmentProblem& problem) { return ScoreCalculator::score(problem); },
            py::arg("problem"),
            "Full recompute of the score at the default constraints (also "
            "stores problem.score).");

    opy::bind_acceptor_type(m);

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>());

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def("solve", py::overload_cast<QuadraticAssignmentProblem&>(&Solver::solve),
                 py::arg("problem"), py::call_guard<py::gil_scoped_release>())
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, QuadraticAssignmentProblem& problem,
                       const py::object& constraints) {
                        opy::solve_with_constraints(
                                solver, problem, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    opy::bind_constraints<QuadraticAssignmentProblem>(
            m, "problem", [] { return defaultConstraints(); }, &ScoreCalculator::prepare);

    opy::PlacementNames<QuadraticAssignmentProblem> names;
    names.noun = "facility";
    names.element = [](const QuadraticAssignmentProblem& s, int i) {
        return py::cast(s.facilities[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const QuadraticAssignmentProblem& s, int e, int v) -> py::object {
        (void)e;
        return py::cast(s.locations[static_cast<std::size_t>(v)].id);
    };
    opy::bind_placement_analysis<QuadraticAssignmentProblem, Score>(
            m, "problem",
            opy::placement_objective<QuadraticAssignmentProblem>(
                    [] {
                        {
                            return defaultConstraints();
                        }
                    },
                    &ScoreCalculator::prepare),
            names);
}
