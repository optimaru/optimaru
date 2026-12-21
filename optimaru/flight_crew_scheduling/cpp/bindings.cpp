// pybind11 bindings for the flight-crew-scheduling C++ domain wrappers.
// The Python extension links the existing fcs::* implementations and imports
// the generic optimaru engine from core/optimaru; the engine itself
// is not modified here.
#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::set / std::string conversions

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "fcs/constraints.hpp"
#include "fcs/model/domain.hpp"
#include "fcs/score/calculation/score_calculator.hpp"
#include "fcs/solver.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

namespace py = pybind11;
using namespace fcs;
namespace opy = optimaru::python;

namespace {

// prepare() runs once per object (its `prepared` flag), and Python may have changed
// the problem since the last score or solve: a list hands out its elements in place,
// and a field can be assigned. Every call from Python that scores or solves therefore
// prepares again, on the problem as it is now. O(problem size), once per call.
void fresh(FlightCrewSchedule& schedule) {
    schedule.prepared = false;
    ScoreCalculator::prepare(schedule);
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() =
            "Flight crew scheduling — optimaru engine-backed C++ wrapper "
            "exposed to Python";

    opy::bind_score<Score>(m);

    py::class_<Airport>(m, "Airport", py::module_local())
            .def(py::init(
                         [](std::string code, std::string name, double latitude, double longitude) {
                             Airport a;
                             a.code = std::move(code);
                             a.name = std::move(name);
                             a.latitude = latitude;
                             a.longitude = longitude;
                             return a;
                         }),
                 py::arg("code"), py::arg("name") = "", py::arg("latitude") = 0.0,
                 py::arg("longitude") = 0.0)
            .def_readwrite("code", &Airport::code)
            .def_readwrite("name", &Airport::name)
            .def_readwrite("latitude", &Airport::latitude)
            .def_readwrite("longitude", &Airport::longitude);

    py::class_<Employee>(m, "Employee", py::module_local())
            .def(py::init([](std::string id, std::string name, int homeAirport,
                             std::vector<std::string> skills, std::set<DayIndex> unavailableDays) {
                     Employee e;
                     e.id = std::move(id);
                     e.name = std::move(name);
                     e.homeAirport = homeAirport;
                     e.skills = std::move(skills);
                     e.unavailableDays = std::move(unavailableDays);
                     return e;
                 }),
                 py::arg("id"), py::arg("name") = "", py::arg("home_airport") = -1,
                 py::arg("skills") = std::vector<std::string>{},
                 py::arg("unavailable_days") = std::set<DayIndex>{})
            .def_readwrite("id", &Employee::id)
            .def_readwrite("name", &Employee::name)
            // Index into FlightCrewSchedule.airports.
            .def_readwrite("home_airport", &Employee::homeAirport)
            .def_readwrite("skills", &Employee::skills)
            // Calendar-day indices (floor(minutes / 1440)).
            .def_readwrite("unavailable_days", &Employee::unavailableDays);

    py::class_<Flight>(m, "Flight", py::module_local())
            .def(py::init([](std::string flightNumber, int departureAirport, Minutes departureUTC,
                             int arrivalAirport, Minutes arrivalUTC) {
                     Flight f;
                     f.flightNumber = std::move(flightNumber);
                     f.departureAirport = departureAirport;
                     f.departureUTC = departureUTC;
                     f.arrivalAirport = arrivalAirport;
                     f.arrivalUTC = arrivalUTC;
                     return f;
                 }),
                 py::arg("flight_number"), py::arg("departure_airport"), py::arg("departure_utc"),
                 py::arg("arrival_airport"), py::arg("arrival_utc"))
            .def_readwrite("flight_number", &Flight::flightNumber)
            .def_readwrite("departure_airport", &Flight::departureAirport)
            // Minutes from the reference epoch (the Python models use Unix).
            .def_readwrite("departure_utc", &Flight::departureUTC)
            .def_readwrite("arrival_airport", &Flight::arrivalAirport)
            .def_readwrite("arrival_utc", &Flight::arrivalUTC);

    py::class_<FlightAssignment>(m, "FlightAssignment", py::module_local())
            .def(py::init([](std::string id, int flight, int indexInFlight,
                             std::string requiredSkill, int employee, bool pinned) {
                     FlightAssignment a;
                     a.id = std::move(id);
                     a.flight = flight;
                     a.indexInFlight = indexInFlight;
                     a.requiredSkill = std::move(requiredSkill);
                     a.employee = employee;
                     a.pinned = pinned;
                     return a;
                 }),
                 py::arg("id"), py::arg("flight"), py::arg("index_in_flight") = 0,
                 py::arg("required_skill") = "", py::arg("employee") = -1,
                 py::arg("pinned") = false)
            .def_readwrite("id", &FlightAssignment::id)
            .def_readwrite("flight", &FlightAssignment::flight)
            .def_readwrite("index_in_flight", &FlightAssignment::indexInFlight)
            .def_readwrite("required_skill", &FlightAssignment::requiredSkill)
            // The decision variable: index into employees; -1 == unassigned.
            .def_readwrite("employee", &FlightAssignment::employee)
            .def_readwrite("pinned", &FlightAssignment::pinned);

    py::class_<FlightCrewSchedule>(m, "FlightCrewSchedule", py::module_local())
            .def(py::init([](std::vector<Airport> airports, std::vector<Employee> employees,
                             std::vector<Flight> flights,
                             std::vector<FlightAssignment> flightAssignments) {
                     FlightCrewSchedule s;
                     s.airports = std::move(airports);
                     s.employees = std::move(employees);
                     s.flights = std::move(flights);
                     s.flightAssignments = std::move(flightAssignments);
                     return s;
                 }),
                 py::arg("airports"), py::arg("employees"), py::arg("flights"),
                 py::arg("flight_assignments"))
            .def_readwrite("airports", &FlightCrewSchedule::airports)
            .def_readwrite("employees", &FlightCrewSchedule::employees)
            .def_readwrite("flights", &FlightCrewSchedule::flights)
            // NOTE: element access returns copies; use set_assignment for bulk
            // employee writes.
            .def_readwrite("flight_assignments", &FlightCrewSchedule::flightAssignments)
            .def_readonly("score", &FlightCrewSchedule::score)
            .def_readonly("prepared", &FlightCrewSchedule::prepared)
            // Convenience: the current employee per assignment (the solution).
            .def("assignment",
                 [](const FlightCrewSchedule& s) {
                     std::vector<int> a;
                     a.reserve(s.flightAssignments.size());
                     for (const FlightAssignment& assignment : s.flightAssignments)
                         a.push_back(assignment.employee);
                     return a;
                 })
            // Bulk write of the decision variable (assignment access via
            // .flight_assignments returns copies, so per-item writes would be
            // lost).
            .def(
                    "set_assignment",
                    [](FlightCrewSchedule& s, const std::vector<int>& a) {
                        if (a.size() != s.flightAssignments.size())
                            throw py::value_error(
                                    "assignment length must equal the flight-assignment "
                                    "count");
                        for (std::size_t i = 0; i < a.size(); ++i)
                            s.flightAssignments[i].employee = a[i];
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](FlightCrewSchedule& schedule) {
                fresh(schedule);
                return ScoreCalculator::score(schedule);
            },
            py::arg("schedule"), "Full recompute of the score (also stores schedule.score).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            .def_readwrite("change_move_weight", &Solver::Config::change_weight)
            .def_readwrite("swap_move_weight", &Solver::Config::swap_weight);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Solves in place: sets flight_assignments[*].employee and
            // schedule.score. The GIL is released so parallel multi-start workers
            // can fire on_new_best.
            .def(
                    "solve",
                    [](Solver& solver, FlightCrewSchedule& schedule) {
                        fresh(schedule);
                        py::gil_scoped_release release;
                        solver.solve(schedule);
                    },
                    py::arg("schedule"))
            // Same solve, scored by a caller-chosen constraint set (see
            // optimaru.flight_crew_scheduling.constraints). The picks replace the defaults; None
            // keeps them. A name may be picked several times: every pick is its own instance (a
            // fresh copy of the default component) with its own knobs.
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, FlightCrewSchedule& schedule,
                       const py::object& constraints) {
                        fresh(schedule);
                        DecomposedCalculator calculator;
                        opy::apply_constraints([] { return defaultConstraints(); }, constraints)
                                .into(calculator);
                        py::gil_scoped_release release;
                        solver.solve(schedule, calculator);
                    },
                    py::arg("schedule"), py::arg("constraints") = py::none());

    // constraint_costs(), list_constraints() and constraint_info(), off the
    // default assembly. The units of constraint_costs() are the employees.
    opy::bind_constraints<FlightCrewSchedule>(
            m, "schedule", [] { return defaultConstraints(); }, &fresh);

    // recommend_placements() and explain_placements() on the objective of
    // constraint_costs().
    opy::PlacementNames<FlightCrewSchedule> names;
    names.noun = "flight assignment";
    names.element = [](const FlightCrewSchedule& s, int i) {
        return py::cast(s.flightAssignments[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const FlightCrewSchedule& s, int e, int v) -> py::object {
        (void)e;
        return py::cast(s.employees[static_cast<std::size_t>(v)].id);
    };
    opy::bind_placement_analysis<FlightCrewSchedule, Score>(
            m, "schedule",
            opy::placement_objective<FlightCrewSchedule>(
                    [] {
                        {
                            return defaultConstraints();
                        }
                    },
                    &fresh),
            names);
}
