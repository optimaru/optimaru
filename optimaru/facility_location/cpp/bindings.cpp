#include <pybind11/functional.h>  // std::function <-> Python callable (on_new_best)
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>  // std::vector / std::string conversions

#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "fl/constraints.hpp"
#include "fl/model/domain.hpp"
#include "fl/score/calculation/score_calculator.hpp"
#include "fl/solver.hpp"
#include "optimaru/python/config_binding.hpp"
#include "optimaru/python/constraint_binding.hpp"
#include "optimaru/python/placement_binding.hpp"
#include "optimaru/python/score_binding.hpp"

// A build's own constraints (optimaru::python::ConstraintExtension). This repository has none.
#if __has_include("fl/ext/constraints.hpp")
#include "fl/ext/constraints.hpp"
#endif

namespace py = pybind11;
using namespace fl;
namespace opy = optimaru::python;

namespace {

// Builds the prepared matrices again. Python may have changed the inputs since the last score,
// which `prepared` cannot see, so every entry point that scores calls this first. O(consumers x
// facilities).
void fresh(FacilityLocationProblem& problem) {
    problem.prepared = false;
    ScoreCalculator::prepare(problem);
}

}  // namespace

PYBIND11_MODULE(_core, m) {
    m.doc() = "Facility location: the compiled engine module.";

    opy::bind_score<Score>(m);

    py::class_<Location>(m, "Location", py::module_local())
            .def(py::init([](double latitude, double longitude) {
                     Location location;
                     location.latitude = latitude;
                     location.longitude = longitude;
                     return location;
                 }),
                 py::arg("latitude"), py::arg("longitude"))
            .def_readwrite("latitude", &Location::latitude)
            .def_readwrite("longitude", &Location::longitude)
            .def("distance_to", &Location::distanceTo, py::arg("other"));

    py::class_<Facility>(m, "Facility", py::module_local())
            .def(py::init([](std::string id, Location location, std::int64_t setupCost,
                             std::int64_t capacity) {
                     Facility facility;
                     facility.id = std::move(id);
                     facility.location = location;
                     facility.setupCost = setupCost;
                     facility.capacity = capacity;
                     return facility;
                 }),
                 py::arg("id"), py::arg("location"), py::arg("setup_cost"), py::arg("capacity"))
            .def_readwrite("id", &Facility::id)
            .def_readwrite("location", &Facility::location)
            .def_readwrite("setup_cost", &Facility::setupCost)
            .def_readwrite("capacity", &Facility::capacity);

    py::class_<Consumer>(m, "Consumer", py::module_local())
            .def(py::init([](std::string id, Location location, std::int64_t demand,
                             double distanceWeight) {
                     Consumer consumer;
                     consumer.id = std::move(id);
                     consumer.location = location;
                     consumer.demand = demand;
                     consumer.distanceWeight = distanceWeight;
                     return consumer;
                 }),
                 py::arg("id"), py::arg("location"), py::arg("demand"),
                 py::arg("distance_weight") = 1.0)
            .def_readwrite("id", &Consumer::id)
            .def_readwrite("location", &Consumer::location)
            .def_readwrite("demand", &Consumer::demand)
            .def_readwrite("distance_weight", &Consumer::distanceWeight)
            .def_readwrite("facility", &Consumer::facility)
            .def("is_assigned", &Consumer::isAssigned);

    py::class_<FacilityLocationProblem>(m, "FacilityLocationProblem", py::module_local())
            .def(py::init([](std::vector<Facility> facilities, std::vector<Consumer> consumers,
                             Location southWestCorner, Location northEastCorner,
                             std::vector<std::vector<std::int64_t>> distances) {
                     FacilityLocationProblem problem;
                     problem.facilities = std::move(facilities);
                     problem.consumers = std::move(consumers);
                     problem.southWestCorner = southWestCorner;
                     problem.northEastCorner = northEastCorner;
                     problem.distances = std::move(distances);
                     return problem;
                 }),
                 py::arg("facilities"), py::arg("consumers"),
                 py::arg("south_west_corner") = Location{-90.0, -180.0},
                 py::arg("north_east_corner") = Location{90.0, 180.0},
                 py::arg("distances") = std::vector<std::vector<std::int64_t>>{})
            .def_readwrite("facilities", &FacilityLocationProblem::facilities)
            .def_readwrite("consumers", &FacilityLocationProblem::consumers)
            .def_readwrite("south_west_corner", &FacilityLocationProblem::southWestCorner)
            .def_readwrite("north_east_corner", &FacilityLocationProblem::northEastCorner)
            .def_readwrite("distances", &FacilityLocationProblem::distances)
            // No weight fields: weights come from the constraint selection (defaults:
            // constraint_info()).
            .def_readonly("score", &FacilityLocationProblem::score)
            .def("facility_count", &FacilityLocationProblem::facilityCount)
            .def("consumer_count", &FacilityLocationProblem::consumerCount)
            .def("total_cost", &FacilityLocationProblem::totalCost)
            .def("potential_cost", &FacilityLocationProblem::potentialCost)
            .def("total_distance_meters", &FacilityLocationProblem::totalDistanceMeters)
            .def("used_facility_count", &FacilityLocationProblem::usedFacilityCount)
            .def("assignment",
                 [](const FacilityLocationProblem& problem) {
                     std::vector<int> a;
                     a.reserve(problem.consumers.size());
                     for (const Consumer& consumer : problem.consumers)
                         a.push_back(consumer.facility);
                     return a;
                 })
            .def(
                    "set_assignment",
                    [](FacilityLocationProblem& problem, const std::vector<int>& a) {
                        if (a.size() != problem.consumers.size())
                            throw py::value_error(
                                    "assignment length must equal the consumer count");
                        const int count = problem.facilityCount();
                        for (std::size_t i = 0; i < a.size(); ++i) {
                            if (a[i] < -1 || a[i] >= count)
                                throw py::value_error("consumer " + problem.consumers[i].id +
                                                      ": facility " + std::to_string(a[i]) +
                                                      " is out of range -1.." +
                                                      std::to_string(count - 1));
                        }
                        for (std::size_t i = 0; i < a.size(); ++i)
                            problem.consumers[i].facility = a[i];
                    },
                    py::arg("assignment"));

    m.def(
            "calculate_score",
            [](FacilityLocationProblem& problem) {
                fresh(problem);
                return ScoreCalculator::score(problem);
            },
            py::arg("problem"), "Full recompute of the score (also stores problem.score).");

    optimaru::python::bind_solver_config(
            py::class_<Solver::Config>(m, "SolverConfig", py::module_local()))
            .def(py::init<>())
            // Weight of the best-improvement descent. 0 = off.
            .def_readwrite("strategies.descent_weight", &Solver::Config::descent_weight)
            .def_readwrite("custom_moves.share", &Solver::Config::custom_move_probability)
            .def_readwrite("custom_moves.close_facility", &Solver::Config::close_facility_moves)
            .def_readwrite("custom_moves.close_facility_keep", &Solver::Config::close_facility_keep)
            .def_readwrite("custom_moves.close_facility_migrate_probability",
                           &Solver::Config::close_facility_migrate_probability)
            .def_readwrite("custom_moves.open_facility", &Solver::Config::open_facility_moves)
            .def_readwrite("custom_moves.resite_facility", &Solver::Config::resite_facility_moves)
            .def_readwrite("custom_moves.swap_facility", &Solver::Config::swap_facility_moves)
            .def_readwrite("moves.change_weight", &Solver::Config::change_weight)
            .def_readwrite("moves.swap_weight", &Solver::Config::swap_weight)
            .def_readwrite("selection.nearby_size", &Solver::Config::nearby_size)
            .def_readwrite("selection.nearby_probability", &Solver::Config::nearby_probability)
            .def_readwrite("selection.value_recommender_keep",
                           &Solver::Config::value_recommender_keep)
            .def_readwrite("selection.value_recommender_probability",
                           &Solver::Config::value_recommender_probability);

    py::class_<Solver>(m, "Solver", py::module_local())
            .def(py::init<>())
            .def(py::init<Solver::Config>(), py::arg("config"))
            // Without the GIL, so that the workers of a multi-start can call on_new_best.
            .def(
                    "solve",
                    [](Solver& solver, FacilityLocationProblem& problem) {
                        fresh(problem);
                        py::gil_scoped_release release;
                        solver.solve(problem);
                    },
                    py::arg("problem"))
            .def(
                    "solve_with_constraints",
                    [](Solver& solver, FacilityLocationProblem& problem,
                       const py::object& constraints) {
                        fresh(problem);
                        opy::solve_with_constraints(
                                solver, problem, [] { return defaultConstraints(); }, constraints);
                    },
                    py::arg("problem"), py::arg("constraints") = py::none());

    opy::bind_constraints<FacilityLocationProblem>(
            m, "problem", [] { return defaultConstraints(); }, &fresh);

    opy::PlacementNames<FacilityLocationProblem> names;
    names.noun = "consumer";
    names.element = [](const FacilityLocationProblem& s, int i) {
        return py::cast(s.consumers[static_cast<std::size_t>(i)].id);
    };
    names.value = [](const FacilityLocationProblem& s, int, int v) -> py::object {
        return py::cast(s.facilities[static_cast<std::size_t>(v)].id);
    };
    opy::bind_placement_analysis<FacilityLocationProblem, Score>(
            m, "problem",
            opy::placement_objective<FacilityLocationProblem>([] { return defaultConstraints(); },
                                                              &fresh),
            names);
}
